#include "stm32f10x.h"
#include "Motor.h"

/*
 * TB6612 电机驱动（后轮两个电机）
 *   左电机：PWMA=PA6(TIM3_CH1)，AIN1=PB12，AIN2=PB13
 *   右电机：PWMB=PA7(TIM3_CH2)，BIN1=PB14，BIN2=PB15
 *   STBY  ：PB1，高电平使能
 * 方向：AIN1=1/AIN2=0 正转，AIN1=0/AIN2=1 反转，都为0则电机自由滑行
 * PWM：TIM3，72MHz/3600 = 20kHz
 */
#define TB_PORT     GPIOB
#define AIN1_PIN    GPIO_Pin_12
#define AIN2_PIN    GPIO_Pin_13
#define BIN1_PIN    GPIO_Pin_14
#define BIN2_PIN    GPIO_Pin_15
#define STBY_PIN    GPIO_Pin_1

#define PWM_ARR     3600            // 自动重装值，决定20kHz

void Motor_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
	TIM_OCInitTypeDef TIM_OCInitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);

	/* PA6、PA7 复用推挽输出，作为两路PWM */
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* PB1、PB12~PB15 推挽输出，作为方向控制 */
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Pin = STBY_PIN | AIN1_PIN | AIN2_PIN | BIN1_PIN | BIN2_PIN;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(TB_PORT, &GPIO_InitStructure);

	GPIO_ResetBits(TB_PORT, AIN1_PIN | AIN2_PIN | BIN1_PIN | BIN2_PIN);
	GPIO_SetBits(TB_PORT, STBY_PIN);            // 使能TB6612

	/* TIM3 产生20kHz PWM */
	TIM_TimeBaseStructure.TIM_Prescaler = 0;
	TIM_TimeBaseStructure.TIM_Period = PWM_ARR - 1;
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM3, &TIM_TimeBaseStructure);

	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = 0;
	TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;

	TIM_OC1Init(TIM3, &TIM_OCInitStructure);    // CH1 → PA6
	TIM_OC2Init(TIM3, &TIM_OCInitStructure);    // CH2 → PA7

	TIM_OC1PreloadConfig(TIM3, TIM_OCPreload_Enable);
	TIM_OC2PreloadConfig(TIM3, TIM_OCPreload_Enable);
	TIM_ARRPreloadConfig(TIM3, ENABLE);

	TIM_Cmd(TIM3, ENABLE);
}

/* 设置一个电机的方向和占空比 */
static void Motor_SetOne(uint8_t channel, int16_t value, uint16_t in1, uint16_t in2)
{
	uint16_t duty;

	if (value > MOTOR_PWM_MAX)  value = MOTOR_PWM_MAX;
	if (value < -MOTOR_PWM_MAX) value = -MOTOR_PWM_MAX;

	if (value > 0)                              // 正转
	{
		GPIO_SetBits(TB_PORT, in1);
		GPIO_ResetBits(TB_PORT, in2);
	}
	else if (value < 0)                         // 反转
	{
		GPIO_ResetBits(TB_PORT, in1);
		GPIO_SetBits(TB_PORT, in2);
		value = -value;
	}
	else                                        // 停止（滑行）
	{
		GPIO_ResetBits(TB_PORT, in1 | in2);
	}

	duty = (uint16_t)((uint32_t)value * PWM_ARR / MOTOR_PWM_MAX);
	if (duty >= PWM_ARR) duty = PWM_ARR - 1;

	if (channel == 1) TIM_SetCompare1(TIM3, duty);      // 左轮
	else              TIM_SetCompare2(TIM3, duty);      // 右轮
}

/* 左右轮PWM，范围-1000~1000 */
void Motor_SetPWM(int16_t left, int16_t right)
{
	Motor_SetOne(1, left,  AIN1_PIN, AIN2_PIN);

	/* 右电机在底盘上是镜像安装的：+PWM 会让它倒转，所以这里统一取反，
	   保证"正数 = 两个轮子都往前转" */
	Motor_SetOne(2, (int16_t)(-right), BIN1_PIN, BIN2_PIN);
}
