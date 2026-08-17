#include "stm32f10x.h"                  // Device header
#include "Motor4.h"

/**
 * 传感器编号（从左到右）:
 *   PB12 — L2（最左侧）
 *   PB13 — L1（中间偏左）
 *   PB14 — R1（中间偏右）
 *   PB15 — R2（最右侧）
 *
 * 物理布局（俯视，车头朝前）:
 *        ┌─────────────────────────┐
 *        │  L2      L1  R1      R2 │
 *        │  ↑        ↑  ↑        ↑ │
 *        │  |        |  |        | │
 *        │  |   gap  |  |  gap   | │
 *        │  ← 黑线在 L1/R1 之间 →   │
 *        │   (居中时线在 gap 中)    │
 *        └─────────────────────────┘
 *
 * 传感器物理输出:
 *   白色地面（反射强）→ GPIO 读到 0
 *   黑色轨迹（吸收）  → GPIO 读到 1
 *
 * 软件编码（直接用 GPIO 值的 Tracker_State）:
 *   见黑 = 1，见白 = 0
 *   4-bit: [L2] [L1] [R1] [R2]  （L2=MSB, R2=LSB）
 *
 * 4 路传感器共用一个 EXTI15_10 中断线，
 * 任意一个引脚电平跳变（上升沿或下降沿）都会触发中断，
 * ISR 直接读取 4 路状态 → 查表 → 立即控制电机转向。
 */

uint8_t Tracker_State;  // 4-bit，bit=1 表示该路见黑

/* ========================== 传感器初始化（EXTI 中断） ========================== */
void Tracker_Init(void)
{
	/* ---------- GPIOB 时钟 ---------- */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	/* ---------- AFIO 时钟（EXTI 需要） ---------- */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO, ENABLE);

	/* ---------- GPIO 配置：PB12~PB15 浮空输入 ---------- */
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 | GPIO_Pin_15;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	/* ---------- 把 PB12~PB15 映射到 EXTI 线 ---------- */
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOB, GPIO_PinSource12);
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOB, GPIO_PinSource13);
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOB, GPIO_PinSource14);
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOB, GPIO_PinSource15);

	/* ---------- EXTI 初始化 ---------- */
	EXTI_InitTypeDef EXTI_InitStructure;
	EXTI_InitStructure.EXTI_Line = EXTI_Line12 | EXTI_Line13 | EXTI_Line14 | EXTI_Line15;
	EXTI_InitStructure.EXTI_LineCmd = ENABLE;
	EXTI_InitStructure.EXTI_Mode = EXTI_Mode_Interrupt;
	EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising_Falling;  // 双沿触发：进黑/出黑都立即响应
	EXTI_Init(&EXTI_InitStructure);

	/* ---------- NVIC 中断优先级 ---------- */
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
	NVIC_InitTypeDef NVIC_InitStructure;
	NVIC_InitStructure.NVIC_IRQChannel = EXTI15_10_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;
	NVIC_Init(&NVIC_InitStructure);
}

/* ========================== 读取当前传感器状态（4-bit） ========================== */
uint8_t Tracker_GetState(void)
{
	return Tracker_State;
}

/* ========================== EXTI15_10 中断服务函数 ========================== */
/**
 * @brief  任意一个红外传感器引脚电平跳变时进入此中断
 * @note   在 ISR 中直接读取传感器 -> 决策 -> 控制电机，
 *         实现"中断触发式转向"，响应速度远快于轮询。
 *
 * 传感器排列:     [PB12] [PB13] [PB14] [PB15]
 *                  L2     L1     R1     R2
 *                (最左)                 (最右)
 *
 * 黑线宽度 < L1/R1 间距，居中时黑线落在 L1 和 R1 之间（gap 中），
 * 此时 4 路均见白（0000），小车直行。
 *
 * 决策表 (黑=1, 白=0, bit顺序 L2 L1 R1 R2):
 *
 *   L2L1R1R2 | 场景                      动作
 *  ----------|-----------------------------------
 *   0 0 0 0  | 居中 (线在 L1/R1 之间)      直行
 *   0 1 0 0  | 偏右 (仅 L1 见黑)        小左转
 *   0 0 1 0  | 偏左 (仅 R1 见黑)        小右转
 *   1 1 0 0  | 很偏右 (L2,L1 见黑)      大左转
 *   1 0 0 0  | 极偏右 (仅 L2 见黑)      大左转
 *   0 0 1 1  | 很偏左 (R1,R2 见黑)      大右转
 *   0 0 0 1  | 极偏左 (仅 R2 见黑)      大右转
 *   0 1 1 0  | 宽线/两 sensor 同时压线     直行
 *   1 1 1 1  | 十字路口 / 全黑            直行
 *   其他     | 按左右黑点数比较决定方向
 */
void EXTI15_10_IRQHandler(void)
{
	uint8_t L2, L1, R1, R2;
	uint8_t new_state;
	uint8_t left_black, right_black;
	static uint8_t last_state = 0xFF;  // 初始化为无效值，确保首次进入必定更新

	/* --- 确认是哪根 EXTI 线触发了中断（4 条线共享此 ISR） --- */
	if (EXTI_GetITStatus(EXTI_Line12) == SET ||
	    EXTI_GetITStatus(EXTI_Line13) == SET ||
	    EXTI_GetITStatus(EXTI_Line14) == SET ||
	    EXTI_GetITStatus(EXTI_Line15) == SET)
	{
		/* --- 读取全部 4 路原始电平: 白=1, 黑=0 --- */
		L2 = GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_12);  // 最左
		L1 = GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_13);  // 中左
		R1 = GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_14);  // 中右
		R2 = GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_15);  // 最右

		/*
		 * 直接用 GPIO 值拼成 4-bit:
		 *   物理 白=0,黑=1  →  逻辑 黑=1,白=0
		 *   bit3=L2, bit2=L1, bit1=R1, bit0=R2
		 */
		new_state = (L2 << 3) | (L1 << 2) | (R1 << 1) | (R2 << 0);

		/* --- 状态未变则跳过，避免传感器边界抖动反复刷 PWM --- */
		if (new_state == last_state)
		{
			EXTI_ClearITPendingBit(EXTI_Line12);
			EXTI_ClearITPendingBit(EXTI_Line13);
			EXTI_ClearITPendingBit(EXTI_Line14);
			EXTI_ClearITPendingBit(EXTI_Line15);
			return;
		}
		last_state = new_state;
		Tracker_State = new_state;

		/* --- 查表控制电机 --- */
		switch (Tracker_State)
		{
			/* ======== 居中（线在 L1/R1 之间，均白）→ 直行 ======== */
			case 0x00:   // 0000  居中
				Motor4_Forward();
				break;

			/* ======== 小幅纠偏 ======== */
			case 0x04:   // 0100  仅 L1 见黑 → 偏右，需左转
				Motor4_TurnLeftSmall();
				break;
			case 0x02:   // 0010  仅 R1 见黑 → 偏左，需右转
				Motor4_TurnRightSmall();
				break;

			/* ======== 大幅纠偏（偏右很多，需大左转） ======== */
			case 0x0C:   // 1100  L2,L1 见黑
			case 0x08:   // 1000  仅 L2 见黑（极偏右）
				Motor4_TurnLeftBig();
				break;

			/* ======== 大幅纠偏（偏左很多，需大右转） ======== */
			case 0x03:   // 0011  R1,R2 见黑
			case 0x01:   // 0001  仅 R2 见黑（极偏左）
				Motor4_TurnRightBig();
				break;

			/* ======== 宽线同时压 L1/R1 → 直行 ======== */
			case 0x06:   // 0110
				Motor4_Forward();
				break;

			/* ======== 全黑（十字路口）→ 直行 ======== */
			case 0x0F:   // 1111
				Motor4_Forward();
				break;

			/* ======== 异常组合 → 比左右黑点数 ======== */
			default:
				left_black  = ((Tracker_State >> 3) & 1) + ((Tracker_State >> 2) & 1);
				right_black = ((Tracker_State >> 1) & 1) + ((Tracker_State >> 0) & 1);
				if (left_black > right_black)
					Motor4_TurnLeftBig();
				else if (right_black > left_black)
					Motor4_TurnRightBig();
				else
					Motor4_Forward();
				break;
		}

		/* --- 清除全部 4 条 EXTI 线的中断挂起位 --- */
		EXTI_ClearITPendingBit(EXTI_Line12);
		EXTI_ClearITPendingBit(EXTI_Line13);
		EXTI_ClearITPendingBit(EXTI_Line14);
		EXTI_ClearITPendingBit(EXTI_Line15);
	}
}
