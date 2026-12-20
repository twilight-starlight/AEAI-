#include "stm32f10x.h"
#include "math.h"
#include "delay.h"
#include <stdio.h>
#include "MPU6050.h"
#include "Timer.h"
#include "Attitude.h"

/*
 * MPU6050姿态解算（互补滤波）
 *   加速度计：静态准，但振动噪声大  → 算 pitch/roll 的基准
 *   陀螺仪  ：动态准，但积分会漂移  → 短期用它的积分
 *   两者按 0.98 : 0.02 加权，既有动态响应又不会慢慢跑偏
 *   航向角只有陀螺仪可用（没有磁力计），上电时校准零偏后积分
 */
#define RAD2DEG         57.29578f
#define GYRO_LSB        16.4f           // ±2000dps 时的灵敏度 LSB/(°/s)
#define ACC_LSB         16384.0f        // ±2g 时的灵敏度 LSB/g
#define ALPHA           0.98f           // 互补滤波系数
#define BIAS_SAMPLES    400             // 上电零偏校准采样次数（约0.8s）

static float Pitch = 0.0f;
static float Roll  = 0.0f;
static float Yaw   = 0.0f;

static float BiasX = 0.0f;
static float BiasY = 0.0f;
static float BiasZ = 0.0f;

static uint32_t LastTick = 0;
static uint8_t  Ready = 0;
static uint8_t  Stationary = 0;             // 1=车停着：学零偏、不积分航向
static uint8_t  CoastLearn = 0;             // 1=车在滑行、方向回正：继续学Z轴零偏（不冻结航向）
static float    YawRate   = 0.0f;            // 最近一次解算出的偏航角速度(°/s，左转为正，已减零偏)

/* 初始化：开启MPU6050，静止采集200次求陀螺仪零偏 */
void Attitude_Init(void)
{
	short AX, AY, AZ, GX, GY, GZ;
	float SumX = 0.0f, SumY = 0.0f, SumZ = 0.0f;
	uint16_t i;

	MPU6050_Init();                         // 复位、唤醒、设置量程和采样率
	delay_ms(100);

	/* 校准期间车身必须静止 */
	for (i = 0; i < BIAS_SAMPLES; i++)
	{
		MPU_Get_Gyroscope(&GX, &GY, &GZ);
		SumX += GX;
		SumY += GY;
		SumZ += GZ;
		delay_ms(2);
	}
	BiasX = SumX / BIAS_SAMPLES;
	BiasY = SumY / BIAS_SAMPLES;
	BiasZ = SumZ / BIAS_SAMPLES;

	/* 用第一帧加速度算出初始pitch/roll，避免上电跳变 */
	MPU_Get_Accelerometer(&AX, &AY, &AZ);
	Pitch = atan2f(-(float)AX, sqrtf((float)AY * AY + (float)AZ * AZ)) * RAD2DEG;
	Roll  = atan2f((float)AY, (float)AZ) * RAD2DEG;
	Yaw   = 0.0f;

	LastTick = Timer_GetTick();
	Ready = 1;
}

/* 每隔10ms调用一次 */
void Attitude_Update(void)
{
	short AX, AY, AZ, GX, GY, GZ;
	float dt, ax, ay, az, pitchAcc, rollAcc;

	if (!Ready) return;

	dt = (Timer_GetTick() - LastTick) * 0.001f;     // 两次之间的时间，单位秒
	if (dt <= 0.0f) return;
	if (dt > 0.1f) dt = 0.1f;                       // 防止第一次调用时间过大
	LastTick = Timer_GetTick();

	MPU_Get_Accelerometer(&AX, &AY, &AZ);
	MPU_Get_Gyroscope(&GX, &GY, &GZ);

	ax = AX / ACC_LSB;
	ay = AY / ACC_LSB;
	az = AZ / ACC_LSB;

	/* 加速度计算出的角度 */
	pitchAcc = atan2f(-ax, sqrtf(ay * ay + az * az)) * RAD2DEG;
	rollAcc  = atan2f(ay, az) * RAD2DEG;

	/* 陀螺仪角速度积分（减去零偏） */
	Pitch = ALPHA * (Pitch + (GY - BiasY) / GYRO_LSB * dt) + (1.0f - ALPHA) * pitchAcc;
	Roll  = ALPHA * (Roll  + (GX - BiasX) / GYRO_LSB * dt) + (1.0f - ALPHA) * rollAcc;

	if (Stationary)
	{
		/* 车停着：陀螺仪读数就是零偏，用一阶低通跟住它（温度变了也能跟上），
		   同时航向不积分 —— 这样停着时 yaw 不会再"自增/自减" */
		BiasX += (GX - BiasX) * 0.02f;
		BiasY += (GY - BiasY) * 0.02f;
		BiasZ += (GZ - BiasZ) * 0.02f;
		YawRate = 0.0f;
	}
	else
	{
		Yaw += (GZ - BiasZ) / GYRO_LSB * dt;
		YawRate = (GZ - BiasZ) / GYRO_LSB;

		if (Yaw > 180.0f)   Yaw -= 360.0f;
		if (Yaw < -180.0f)  Yaw += 360.0f;

		if (CoastLearn)
		{
			/* 滑行（油门=0、方向回正、车还在动）：没被驱动也没打方向，航向基本不变，
			   陀螺读数 GZ 就是"行驶中"的零偏（含振动影响）。一阶低通跟踪它 ——
			   静止时学到的零偏和行驶中可能差零点几度每秒，这正是反复锁航向越走越偏的根源 */
			BiasZ += (GZ - BiasZ) * 0.02f;
		}

	}
}

/* 车停着(静止)时由主循环置1：在线学习陀螺零偏，且不积分航向 */
void Attitude_SetStationary(uint8_t stationary)
{
	Stationary = stationary ? 1 : 0;
}

/* 滑行时由主循环置1：车没停稳也在滑行，照样用陀螺读数校准 Z 轴零偏（只学零偏，不冻结航向） */
void Attitude_SetCoastLearn(uint8_t enable)
{
	CoastLearn = enable ? 1 : 0;
}

/* 最近一次解算出的偏航角速度(°/s，左转为正)；车停着时为 0。直行阻尼项用它抑制过冲 */
float Attitude_GetYawRate(void) { return YawRate; }

float Attitude_GetPitch(void) { return Pitch; }
float Attitude_GetRoll(void)  { return Roll;  }
float Attitude_GetYaw(void)   { return Yaw;   }
