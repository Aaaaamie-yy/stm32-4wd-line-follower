#include "stm32f10x.h"                  // Device header
#include "PWM.h"

/**
  * @brief  四驱电机控制（差速转向架构）
  * @note   硬件接线:
  *         左侧两个电机并联  →  L298N #1
  *           IN1 → PA4
  *           IN2 → PA5
  *           ENA → PA2 (TIM2_CH3 PWM)
  *         右侧两个电机并联  →  L298N #2
  *           IN3 → PA6
  *           IN4 → PA7
  *           ENB → PA3 (TIM2_CH4 PWM)
  *
  *         电机控制真值表（单侧 L298N）:
  *         ┌──────┬──────┬──────────┐
  *         │ IN1  │ IN2  │ 电机状态  │
  *         ├──────┼──────┼──────────┤
  *         │  1   │  0   │ 正转前进  │
  *         │  0   │  1   │ 反转后退  │
  *         │  0   │  0   │ 惰行停止  │
  *         │  1   │  1   │ 紧急制动  │
  *         └──────┴──────┴──────────┘
  *
  *  转向策略（差值驱动）:
  *    - 小转: 一侧减速（差速），另一侧保持原速
  *    - 大转: 一侧反转（差动），实现原地旋转
  *    - PWM 频率 20kHz，ARR=99，CCR 范围 0~99
  */

/* ========================== 电机 GPIO + PWM 初始化 ========================== */
void Motor4_Init(void)
{
	/* ---------- GPIOA 时钟 ---------- */
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

	/* ---------- PA4~PA7 推挽输出（方向控制） ---------- */
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_6 | GPIO_Pin_7;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* ---------- 初始状态：全部低电平（停止） ---------- */
	GPIO_ResetBits(GPIOA, GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_6 | GPIO_Pin_7);

	/* ---------- PWM 初始化（PA2-CH3 左 / PA3-CH4 右） ---------- */
	PWM_Init();
}

/* ===================== 速度挡位宏定义 ===================== */
#define TURN_SMALL_SPEED  55    // 小转时慢侧占空比（需 ≥55 才能克服静摩擦）
#define TURN_SMALL_FAST   77    // 小转时快侧占空比（差速 20）
#define TURN_NORMAL_SPEED 63    // 直行/正常侧占空比
#define TURN_FAST_SPEED   80    // 大转时快侧占空比
#define TURN_BIG_REVERSE  60    // 大转时反转侧占空比（低速反转，避免振荡）

/* ===================== 基本运动控制 ===================== */

/** 前进：两侧同时正转，速度一致 */
void Motor4_Forward(void)
{
	/* 左电机正转 */
	GPIO_SetBits(GPIOA, GPIO_Pin_4);
	GPIO_ResetBits(GPIOA, GPIO_Pin_5);
	/* 右电机正转 */
	GPIO_SetBits(GPIOA, GPIO_Pin_6);
	GPIO_ResetBits(GPIOA, GPIO_Pin_7);
	/* 恢复两侧等速 */
	PWM_SetCompare3(TURN_NORMAL_SPEED);
	PWM_SetCompare4(TURN_NORMAL_SPEED);
}

/** 后退：两侧同时反转 */
void Motor4_Backward(void)
{
	/* 左电机反转 */
	GPIO_ResetBits(GPIOA, GPIO_Pin_4);
	GPIO_SetBits(GPIOA, GPIO_Pin_5);
	/* 右电机反转 */
	GPIO_ResetBits(GPIOA, GPIO_Pin_6);
	GPIO_SetBits(GPIOA, GPIO_Pin_7);
}

/** 停止：全部 IN 拉低（惰行） */
void Motor4_Stop(void)
{
	GPIO_ResetBits(GPIOA, GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_6 | GPIO_Pin_7);
}

/* ===================== 差速转向（中断级调用） ===================== */

/**
  * @brief  小幅度左转：左轮慢转，右轮保持满速
  */
void Motor4_TurnLeftSmall(void)
{
	/* 左轮停止，右轮正转 */
	GPIO_ResetBits(GPIOA, GPIO_Pin_4);
	GPIO_ResetBits(GPIOA, GPIO_Pin_5);     // 左轮停转
	GPIO_SetBits(GPIOA, GPIO_Pin_6);
	GPIO_ResetBits(GPIOA, GPIO_Pin_7);     // 右轮正转
	/* 左停右转 */
	PWM_SetCompare3(0);                    // 左停
	PWM_SetCompare4(TURN_SMALL_FAST);      // 右转 77
}

/** 小幅度右转：右轮慢转，左轮保持满速 */
void Motor4_TurnRightSmall(void)
{
	/* 左轮正转，右轮停止 */
	GPIO_SetBits(GPIOA, GPIO_Pin_4);
	GPIO_ResetBits(GPIOA, GPIO_Pin_5);     // 左轮正转
	GPIO_ResetBits(GPIOA, GPIO_Pin_6);
	GPIO_ResetBits(GPIOA, GPIO_Pin_7);     // 右轮停转
	/* 左转右停 */
	PWM_SetCompare3(TURN_SMALL_FAST);      // 左转 77
	PWM_SetCompare4(0);                    // 右停
}

/**
  * @brief  大幅度左转：左轮反转，右轮正转（原地左旋）
  * @note   差动转向 —— 左右轮反向旋转，绕车体中心 Z 轴旋转
  */
void Motor4_TurnLeftBig(void)
{
	/* 左轮反转（低速，避免过冲振荡） */
	GPIO_ResetBits(GPIOA, GPIO_Pin_4);
	GPIO_SetBits(GPIOA, GPIO_Pin_5);       // 左倒退
	/* 右轮正转 */
	GPIO_SetBits(GPIOA, GPIO_Pin_6);
	GPIO_ResetBits(GPIOA, GPIO_Pin_7);     // 右前进
	/* 反转侧低速，前进侧快速 */
	PWM_SetCompare3(TURN_BIG_REVERSE);     // 左倒退慢
	PWM_SetCompare4(TURN_FAST_SPEED);      // 右前进快
}

/** 大幅度右转：右轮反转，左轮正转（原地右旋） */
void Motor4_TurnRightBig(void)
{
	/* 左轮正转 */
	GPIO_SetBits(GPIOA, GPIO_Pin_4);
	GPIO_ResetBits(GPIOA, GPIO_Pin_5);     // 左前进
	/* 右轮反转（低速，避免过冲振荡） */
	GPIO_ResetBits(GPIOA, GPIO_Pin_6);
	GPIO_SetBits(GPIOA, GPIO_Pin_7);       // 右倒退
	/* 反转侧低速，前进侧快速 */
	PWM_SetCompare3(TURN_FAST_SPEED);      // 左前进快
	PWM_SetCompare4(TURN_BIG_REVERSE);     // 右倒退慢
}

/* ===================== 独立速度控制（备用接口） ===================== */

/**
  * @brief  设置左电机速度
  * @param  Speed  -99 ~ 99，正=前进，负=后退
  */
void Motor4_SetLeftSpeed(int8_t Speed)
{
	if (Speed >= 0)
	{
		GPIO_SetBits(GPIOA, GPIO_Pin_4);
		GPIO_ResetBits(GPIOA, GPIO_Pin_5);
		PWM_SetCompare3(Speed);
	}
	else
	{
		GPIO_ResetBits(GPIOA, GPIO_Pin_4);
		GPIO_SetBits(GPIOA, GPIO_Pin_5);
		PWM_SetCompare3(-Speed);
	}
}

/**
  * @brief  设置右电机速度
  * @param  Speed  -99 ~ 99，正=前进，负=后退
  */
void Motor4_SetRightSpeed(int8_t Speed)
{
	if (Speed >= 0)
	{
		GPIO_SetBits(GPIOA, GPIO_Pin_6);
		GPIO_ResetBits(GPIOA, GPIO_Pin_7);
		PWM_SetCompare4(Speed);
	}
	else
	{
		GPIO_ResetBits(GPIOA, GPIO_Pin_6);
		GPIO_SetBits(GPIOA, GPIO_Pin_7);
		PWM_SetCompare4(-Speed);
	}
}
