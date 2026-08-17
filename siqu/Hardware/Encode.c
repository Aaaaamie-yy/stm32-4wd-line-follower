#include "stm32f10x.h"                  // Device header

volatile int16_t Encoder_Count = 0;
volatile int16_t Target_Speed = 0;

/* ========================== 编码器初始化（仅 GPIO，不用中断） ========================== */
void Encoder_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);
}

/* ========================== 编码器读数 ========================== */
int16_t Encoder_Get(void)
{
	return Encoder_Count;
}

/**
  * @brief  编码器轮询（每 1ms 调用一次）
  * @note   正交状态机：只接受合法的格雷码跳变，天然消抖
  *
  *   顺时针（CW）格雷码序列:  00→01→11→10→00→...
  *   逆时针（CCW）格雷码序列: 00→10→11→01→00→...
  *
  *   AB 两相拼成 2-bit 值: A=bit1, B=bit0
  *   仅在完整走完一个正交周期、回到状态 00 时计 1 个数（扭一格 = ±1）
  *   如需高灵敏度（一格 4 个数），删掉下面 // 注释掉的 6 行即可
  */
void Encoder_Poll(void)
{
	static uint8_t prev = 0;  // 上一次的 AB 状态 (2-bit)
	static uint8_t init = 0;  // 首次初始化标志

	uint8_t curr = (GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_0) ? 2 : 0)
	             | (GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_1) ? 1 : 0);

	if (!init)
	{
		prev = curr;
		init = 1;
		return;
	}

	if (curr == prev) return;  // 无变化，跳过

	switch (prev)
	{
		case 0:  // 00
			// if (curr == 1) { Target_Speed++; Encoder_Count++; }  // 00→01
			// if (curr == 2) { Target_Speed--; Encoder_Count--; }  // 00→10
			break;
		case 1:  // 01
			// if (curr == 3) { Target_Speed++; Encoder_Count++; }  // 01→11
			if (curr == 0) { Target_Speed--; Encoder_Count--; }     // 01→00 (CCW)
			break;
		case 2:  // 10
			if (curr == 0) { Target_Speed++; Encoder_Count++; }     // 10→00 (CW)
			// if (curr == 3) { Target_Speed--; Encoder_Count--; }  // 10→11
			break;
		case 3:  // 11
			// if (curr == 2) { Target_Speed++; Encoder_Count++; }  // 11→10
			// if (curr == 1) { Target_Speed--; Encoder_Count--; }  // 11→01
			break;
	}

	prev = curr;  // 更新状态

	// 限幅
	if (Target_Speed >  99) Target_Speed =  99;
	if (Target_Speed < -99) Target_Speed = -99;
}
