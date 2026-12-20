#include "stm32f10x.h"
#include "Servo.h"

/*
 * 舵机PWM：TIM1_CH1 → PA8
 * 72MHz / 72 = 1MHz 计数，20ms周期(50Hz)，计数值就是微秒数
 * 0.5ms → 500，2.5ms → 2500
 */
#define SERVO_MIN_PULSE  500
#define SERVO_MAX_PULSE  2500

static float CurrentAngle = SERVO_CENTER_ANGLE;

void Servo_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
	TIM_OCInitTypeDef TIM_OCInitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_TIM1, ENABLE);

	/* PA8 复用推挽 */
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_8;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* 1MHz计数，周期20ms */
	TIM_TimeBaseStructure.TIM_Prescaler = 72 - 1;
	TIM_TimeBaseStructure.TIM_Period = 20000 - 1;
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM1, &TIM_TimeBaseStructure);

	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = SERVO_MIN_PULSE +
		(uint16_t)((SERVO_MAX_PULSE - SERVO_MIN_PULSE) * SERVO_CENTER_ANGLE / 180.0f);
	TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
	TIM_OC1Init(TIM1, &TIM_OCInitStructure);

	TIM_OC1PreloadConfig(TIM1, TIM_OCPreload_Enable);
	TIM_ARRPreloadConfig(TIM1, ENABLE);

	TIM_Cmd(TIM1, ENABLE);
	TIM_CtrlPWMOutputs(TIM1, ENABLE);       // 高级定时器必须开这个

	CurrentAngle = SERVO_CENTER_ANGLE;
}

/* 设置舵机角度，0~180度 */
void Servo_SetAngle(float angle)
{
	uint16_t pulse;

	if (angle < SERVO_MIN_ANGLE) angle = SERVO_MIN_ANGLE;
	if (angle > SERVO_MAX_ANGLE) angle = SERVO_MAX_ANGLE;

	CurrentAngle = angle;
	pulse = (uint16_t)(SERVO_MIN_PULSE + (SERVO_MAX_PULSE - SERVO_MIN_PULSE) * angle / 180.0f);
	TIM_SetCompare1(TIM1, pulse);
}

float Servo_GetAngle(void)
{
	return CurrentAngle;
}
