#ifndef __TIMER_H
#define __TIMER_H

#include "stm32f10x.h"

void Timer_Init(void);          // 用TIM6产生1ms节拍
uint32_t Timer_GetTick(void);   // 读取开机以来的毫秒数

#endif
