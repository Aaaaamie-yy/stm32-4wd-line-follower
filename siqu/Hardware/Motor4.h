#ifndef __MOTOR4_H
#define __MOTOR4_H

void Motor4_Init(void);

/* 基本运动 */
void Motor4_Forward(void);
void Motor4_Backward(void);
void Motor4_Stop(void);

/* 差速转向（中断中用，带 PWM 调速） */
void Motor4_TurnLeftSmall(void);   // 小左转（左轮减速）
void Motor4_TurnLeftBig(void);     // 大左转（左轮反转）
void Motor4_TurnRightSmall(void);  // 小右转（右轮减速）
void Motor4_TurnRightBig(void);    // 大右转（右轮反转）

/* 独立速度设置（-99 ~ 99，负值倒退） */
void Motor4_SetLeftSpeed(int8_t Speed);
void Motor4_SetRightSpeed(int8_t Speed);

#endif
