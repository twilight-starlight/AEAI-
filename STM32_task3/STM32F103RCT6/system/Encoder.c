#include "stm32f10x.h"
#include "Timer.h"
#include "delay.h"
#include "Encoder.h"

/*
 * 编码器接口
 *   左编码器 A/B → PC6/PC7 (TIM8_CH1/CH2)
 *   右编码器 A/B → PB6/PB7 (TIM4_CH1/CH2)
 * 用定时器的"编码器模式"硬件自动四倍频计数，不用中断，不丢脉冲
 */
static int16_t  LastCountL = 0;
static int16_t  LastCountR = 0;
static uint32_t LastTick   = 0;
static float    SpeedL = 0.0f;
static float    SpeedR = 0.0f;
static float    Distance = 0.0f;

/* 配置一个定时器为编码器模式 */
static void Encoder_TIM_Init(TIM_TypeDef *TIMx)
{
	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
	TIM_ICInitTypeDef TIM_ICInitStructure;

	TIM_TimeBaseStructure.TIM_Prescaler = 0;
	TIM_TimeBaseStructure.TIM_Period = 65535;               // 数满由硬件自动回绕
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIMx, &TIM_TimeBaseStructure);

	TIM_ICStructInit(&TIM_ICInitStructure);
	TIM_ICInitStructure.TIM_Channel = TIM_Channel_1;
	TIM_ICInitStructure.TIM_ICPolarity = TIM_ICPolarity_Rising;
	TIM_ICInitStructure.TIM_ICSelection = TIM_ICSelection_DirectTI;
	TIM_ICInitStructure.TIM_ICPrescaler = TIM_ICPSC_DIV1;
	TIM_ICInitStructure.TIM_ICFilter = 0x0F;                // 输入滤波，抗毛刺
	TIM_ICInit(TIMx, &TIM_ICInitStructure);

	TIM_ICInitStructure.TIM_Channel = TIM_Channel_2;
	TIM_ICInit(TIMx, &TIM_ICInitStructure);

	/* 两路都计数，实现四倍频 */
	TIM_EncoderInterfaceConfig(TIMx, TIM_EncoderMode_TI12,
	                           TIM_ICPolarity_Rising, TIM_ICPolarity_Rising);

	TIM_SetCounter(TIMx, 0);
	TIM_Cmd(TIMx, ENABLE);
}

void Encoder_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC | RCC_APB2Periph_GPIOB, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM8, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);

	/* PC6、PC7、PB6、PB7 浮空输入 */
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOC, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	Encoder_TIM_Init(TIM8);     // 左轮
	Encoder_TIM_Init(TIM4);     // 右轮

	LastCountL = 0;
	LastCountR = 0;
	SpeedL = 0.0f;
	SpeedR = 0.0f;
	Distance = 0.0f;
	LastTick = Timer_GetTick();
}

/* 定期调用（建议10ms）：按两次调用的真实间隔算速度，主循环偶尔被拖慢也不影响 */
void Encoder_Update(void)
{
	int16_t  NowL = (int16_t)TIM_GetCounter(TIM8);
	int16_t  NowR = (int16_t)TIM_GetCounter(TIM4);
	int16_t  DeltaL = (int16_t)(NowL - LastCountL);
	int16_t  DeltaR = (int16_t)(NowR - LastCountR);
	uint32_t now = Timer_GetTick();
	float    dt = (now - LastTick) * 0.001f;        // 单位：秒

	if (dt <= 0.0f) return;
	if (dt > 0.2f) dt = 0.2f;                       // 防止间隔过大

	LastTick = now;
	LastCountL = NowL;
	LastCountR = NowR;

	/* 脉冲数 / 每圈脉冲数 × 轮子周长 ÷ 时间 = 速度(cm/s) */
	SpeedL = (float)DeltaL / ENCODER_CPR * ENCODER_WHEEL_CM / dt * ENCODER_L_DIR;
	SpeedR = (float)DeltaR / ENCODER_CPR * ENCODER_WHEEL_CM / dt * ENCODER_R_DIR;

	Distance += ((float)DeltaL * ENCODER_L_DIR + (float)DeltaR * ENCODER_R_DIR) * 0.5f
	            / ENCODER_CPR * ENCODER_WHEEL_CM;
}

float Encoder_GetLeftSpeed(void)  { return SpeedL; }
float Encoder_GetRightSpeed(void) { return SpeedR; }
float Encoder_GetDistance(void)   { return Distance; }

void Encoder_ResetDistance(void)  { Distance = 0.0f; }
