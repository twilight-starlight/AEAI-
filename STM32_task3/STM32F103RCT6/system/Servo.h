#ifndef __SERVO_H
#define __SERVO_H

#include "stm32f10x.h"

/*
 * 舵机：前轮转向
 * 信号线接 PA8 (TIM1_CH1)，50Hz PWM，脉宽0.5ms~2.5ms 对应 0°~180°
 */
#define SERVO_CENTER_ANGLE  90.0f       // 舵机中位角度（前轮打正）
#define SERVO_MIN_ANGLE     50.0f       // 安全下限（实测区间）
#define SERVO_MAX_ANGLE     150.0f      // 安全上限（实测区间）

void  Servo_Init(void);
void  Servo_SetAngle(float angle);      // 0~180度，超出范围自动限制
float Servo_GetAngle(void);

#endif
