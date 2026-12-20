#ifndef __DISPLAY_H
#define __DISPLAY_H

#include "stm32f10x.h"

void Display_Init(void);
void Display_Update(uint8_t mode, uint8_t running,
                    float speed, float x, float y,
                    float yaw, float servo);

#endif
