#ifndef __CAR_H
#define __CAR_H

#include "stm32f10x.h"

/* 小车运行模式 */
#define CAR_MODE_STOP       0       // 停止
#define CAR_MODE_REMOTE     1       // 遥控（手机/键盘/地面站手动）
#define CAR_MODE_GOTO       2       // 定点导航

void    Car_Init(void);
void    Car_Task(void);                     // 主循环调用，内部做调度
void    Car_ToggleRun(void);                // 启动/停止切换（按键用）
uint8_t Car_IsRunning(void);
uint8_t Car_GetMode(void);

#endif
