#include "stm32f10x.h"
#include "OLED.h"
#include "delay.h"
#include <stdio.h>
#include "Display.h"

/*
 * OLED显示（4行，每行16个字符）
 *  第1行：运行状态 + 模式
 *  第2行：当前速度(cm/s)
 *  第3行：当前位置 X/Y (cm)
 *  第4行：航向角 + 舵机角度
 */

void Display_Init(void)
{
	OLED_Init();
	OLED_Clear();

	OLED_ShowString(1, 1, "CAR  FW v6.2");
	OLED_ShowString(2, 1, "                ");
	OLED_ShowString(3, 1, "                ");
	OLED_ShowString(4, 1, "                ");
	OLED_Update();
	delay_ms(800);          // 开机停一下，保证能看到版本号
}

void Display_Update(uint8_t mode, uint8_t running,
                    float speed, float x, float y,
                    float yaw, float servo)
{
	static const char *modeStr[5] = { "STOP  ", "REMOTE", "GOTO  ", "TEST  ", "STEER " };
	char row1[17];

	/* 第1行：模式 + 运行状态，整行一次写完，避免残留字符 */
	snprintf(row1, sizeof(row1), "%-6s%s", modeStr[(mode < 5) ? mode : 0], running ? "RUN" : "OFF");
	OLED_ShowString(1, 1, "                ");
	OLED_ShowString(1, 1, row1);

	/* 第2行：速度 */
	OLED_ShowString(2, 1, "V=");
	OLED_ShowFloat(2, 3, speed, 3, 1);
	OLED_ShowString(2, 9, "cm/s");

	/* 第3行：位置 */
	OLED_ShowString(3, 1, "X=");
	OLED_ShowFloat(3, 3, x, 3, 1);
	OLED_ShowString(3, 9, "Y=");
	OLED_ShowFloat(3, 11, y, 3, 1);

	/* 第4行：航向角 + 舵机角 */
	OLED_ShowString(4, 1, "A=");
	OLED_ShowFloat(4, 3, yaw, 3, 1);
	OLED_ShowString(4, 10, "S=");
	OLED_ShowNum(4, 12, (uint32_t)servo, 3);

	OLED_Update();
}
