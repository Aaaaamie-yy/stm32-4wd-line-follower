#include "stm32f10x.h"                  // Device header

/**
  * @brief  PWM 初始化
  * @note   TIM2 通道3 → PA2（左电机 PWM）
  *         TIM2 通道4 → PA3（右电机 PWM）
  *         时钟 72MHz / 36 = 2MHz, ARR=99 → PWM 频率 = 20kHz
  *         CCR 范围 0~99，对应占空比 0%~100%
  */
void PWM_Init(void)
{
	/* ---------- 定时器和 GPIO 时钟 ---------- */
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

	/* ---------- PA2、PA3 配置为复用推挽输出 ---------- */
	GPIO_InitTypeDef GPIO_InitStruct;
	GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStruct.GPIO_Pin = GPIO_Pin_2 | GPIO_Pin_3;
	GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStruct);

	/* ---------- 时基单元 ---------- */
	TIM_InternalClockConfig(TIM2);
	TIM_TimeBaseInitTypeDef TIM_TimeBaseInitStructure;
	TIM_TimeBaseInitStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInitStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInitStructure.TIM_Period = 100 - 1;      // ARR
	TIM_TimeBaseInitStructure.TIM_Prescaler = 36 - 1;    // PSC
	TIM_TimeBaseInitStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM2, &TIM_TimeBaseInitStructure);

	/* ---------- 通道3（PA2）左电机 ---------- */
	TIM_OCInitTypeDef TIM_OCInitStructure;
	TIM_OCStructInit(&TIM_OCInitStructure);
	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = 0;                   // CCR 初值
	TIM_OC3Init(TIM2, &TIM_OCInitStructure);

	/* ---------- 通道4（PA3）右电机 ---------- */
	TIM_OCStructInit(&TIM_OCInitStructure);
	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = 0;                   // CCR 初值
	TIM_OC4Init(TIM2, &TIM_OCInitStructure);

	/* ---------- 启动定时器 ---------- */
	TIM_Cmd(TIM2, ENABLE);
}

/* ========================== 设置通道3占空比（左电机） ========================== */
void PWM_SetCompare3(uint16_t Compare)
{
	TIM_SetCompare3(TIM2, Compare);
}

/* ========================== 设置通道4占空比（右电机） ========================== */
void PWM_SetCompare4(uint16_t Compare)
{
	TIM_SetCompare4(TIM2, Compare);
}
