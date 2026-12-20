#include "stm32f10x.h"
#include "Key.h"

/*
 * 单个按键：使用板载底部 WK-UP 按键，接 PA0
 * 电路：PA0 经电阻下拉到 GND，按下时接 3.3V
 *       所以不按为 0，按下为 1（高电平有效）
 * 消抖：连续3次采样(每次10ms)都相同才认为状态改变
 */
#define KEY_PORT    GPIOA
#define KEY_PIN     GPIO_Pin_0

static uint8_t LastRaw = 0;     // 上一次原始电平
static uint8_t Stable  = 0;     // 消抖后的稳定状态
static uint8_t Count   = 0;     // 连续相同次数

void Key_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPD;       // 下拉输入，松开为0
	GPIO_InitStructure.GPIO_Pin = KEY_PIN;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(KEY_PORT, &GPIO_InitStructure);

	LastRaw = 0;
	Stable = 0;
	Count = 0;
}

/* 返回1表示"刚刚按下"（只在按下的那一瞬间返回一次） */
uint8_t Key_Scan(void)
{
	uint8_t Raw = GPIO_ReadInputDataBit(KEY_PORT, KEY_PIN);

	if (Raw != LastRaw)             // 电平变了，重新计数
	{
		LastRaw = Raw;
		Count = 0;
	}
	else if (Count < 3)             // 电平没变，累计次数
	{
		Count++;
	}

	if (Count >= 3 && Stable != LastRaw)    // 连续3次(30ms)稳定，确认
	{
		Stable = LastRaw;
		if (Stable == 1)            // 上升沿 = 按下
		{
			return 1;
		}
	}
	return 0;
}
/* 调试用：返回按键原始电平 1=按下 0=松开 */
uint8_t Key_GetRaw(void)
{
	return GPIO_ReadInputDataBit(KEY_PORT, KEY_PIN);
}
