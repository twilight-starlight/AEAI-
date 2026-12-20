#include "stm32f10x.h"
#include "Timer.h"

/*
 * 1ms系统节拍
 * TIM6是基本定时器，不占用任何引脚，正好用来做纯计时
 * 72MHz / 7200 = 10kHz，再计10个数就是1ms
 */
static volatile uint32_t TickMs = 0;    // 毫秒计数

void Timer_Init(void)
{
	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
	NVIC_InitTypeDef NVIC_InitStructure;

	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM6, ENABLE);     // 开TIM6时钟

	TIM_TimeBaseStructure.TIM_Prescaler = 7200 - 1;          // 1个数 = 0.1ms
	TIM_TimeBaseStructure.TIM_Period = 10 - 1;               // 10个数 = 1ms
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM6, &TIM_TimeBaseStructure);

	TIM_ITConfig(TIM6, TIM_IT_Update, ENABLE);               // 开更新中断

	NVIC_InitStructure.NVIC_IRQChannel = TIM6_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);

	TIM_Cmd(TIM6, ENABLE);
}

/* 读取毫秒数（32位，约49天溢出一次） */
uint32_t Timer_GetTick(void)
{
	return TickMs;
}

/* 1ms中断：每进一次加1 */
void TIM6_IRQHandler(void)
{
	if (TIM_GetITStatus(TIM6, TIM_IT_Update) == SET)
	{
		TickMs++;
		TIM_ClearITPendingBit(TIM6, TIM_IT_Update);
	}
}
