#ifndef __KEY_H
#define __KEY_H

#include "stm32f10x.h"

void Key_Init(void);        // 初始化PA0(WK-UP)按键
uint8_t Key_Scan(void);
uint8_t Key_GetRaw(void);     // 每10ms调用一次，检测到按下返回1（高电平有效）

#endif
