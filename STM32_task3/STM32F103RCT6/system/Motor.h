#ifndef __MOTOR_H
#define __MOTOR_H

#include "stm32f10x.h"

#define MOTOR_PWM_MAX   1000        // PWM占空比范围：-1000~1000

void Motor_Init(void);                                  // 初始化TB6612与PWM
void Motor_SetPWM(int16_t left, int16_t right);         // 左右轮PWM，正数前进

#endif
