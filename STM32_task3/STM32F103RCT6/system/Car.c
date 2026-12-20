#include "stm32f10x.h"
#include <math.h>
#include <stdio.h>
#include "delay.h"
#include "Timer.h"
#include "Key.h"
#include "Motor.h"
#include "Encoder.h"
#include "Servo.h"
#include "Attitude.h"
#include "Comm.h"
#include "Protocol.h"
#include "Display.h"
#include "Car.h"

/*------------------ 可调参数 ------------------*/
#define CAR_FW_VERSION      "CAR v6.2"

#define LOOP_MS             10          // 采样周期(ms)
#define CONTROL_MS          20          // 控制周期(ms)
#define DISPLAY_MS          200         // 显示周期(ms)
#define TELEMETRY_MS        100         // 回传周期(ms)
#define TELEMETRY_BT_MS     500         // 手机蓝牙回传周期(ms)：9600 下太快会占满链路
#define CMD_TIMEOUT_MS      1500        // 遥控指令超时(ms)，超时平滑减速到0
#define STEER_TIMEOUT_MS    800         // 打舵超时(ms)：期间没再收到打舵命令就自动回正

#define SPEED_MAX_CM_S      90.0f       // 100%油门对应的速度(cm/s)，JGB520 333rpm 空载约113cm/s
#define STEER_MAX_DEG       50.0f       // 前轮最大转角(度)：GOTO/航向保持用
#define STEER_LEFT_DEG      (SERVO_CENTER_ANGLE - SERVO_MIN_ANGLE)   /* 左打满 40° */
#define STEER_RIGHT_DEG     (SERVO_MAX_ANGLE - SERVO_CENTER_ANGLE)   /* 右打满 60° */
#define STEER_DEG(cmd)      (((cmd) >= 0.0f) ? ((cmd) * STEER_RIGHT_DEG / 100.0f) : ((cmd) * STEER_LEFT_DEG / 100.0f))
#define YAW_SIGN            (-1.0f)     // 航向误差方向：若修正方向仍是反的，改成 1.0f
#define HEADING_KP          3.0f        // 航向保持比例系数
#define HEADING_KI          0.8f        // 航向积分系数：吃掉固定的单侧跑偏
#define HEADING_INT_MAX     25.0f       // 航向积分限幅(度)：机械偏一点也能纠回来
#define HEADING_REF_LEASE   0.0005f     // 参考航向缓慢跟随当前航向，抵消陀螺零漂（调小=纠偏更狠）
#define STRAIGHT_K          0.30f       // 左右轮速差(cm/s)换算成打舵角度(度)，用来走直线
#define SERVO_TRIM_DEG      0.0f        // 舵机机械中位补偿初值(度)，运行中可用 $W,<度> 调整
#define STEER_DIFF_GAIN     0.45f       // 转向差速比例：打满时内轮慢 45%、外轮快 45%
#define TARGET_SLEW         12.0f       // 目标速度变化率上限(cm/s，每 20ms 控制周期)
#define TURN_SLOW_GAIN      0.20f       // 打满舵时整体降速比例，转弯半径更小更跟手

#define NAV_ARRIVE_CM       8.0f        // 定点到达阈值(cm)
#define NAV_ALIGN_DEG       10.0f       // 车头偏差大于该角度：先"原地转向"对准目标
#define NAV_ALIGN_KP        2.0f        // 对准阶段转向增益
#define NAV_ALIGN_THROTTLE  25.0f       // 对准阶段爬行油门(%)：前轮转向的车不能原地转，只能低速画弧
#define NAV_U_TURN_DEG      90.0f       // 目标在身后（夹角>90°）：用"满舵前进+满舵倒车"掉头
#define NAV_TURN_SEG_DEG    50.0f       // 掉头每段转过约50°就换方向（比定时更稳）
#define NAV_TURN_SEG_MS     900         // 单段最长900ms（防止卡住）
#define NAV_U_TURN_THROTTLE 35.0f       // 掉头段油门(%)：比对准段快，掉头更干脆
#define NAV_TURN_MAX_MS     6000        // 一次导航最多掉头 6s，超时改为对准+直行
#define NAV_STEER_KP        1.5f        // 对准后直线趋近阶段的方向修正增益
#define SERVO_SLEW_STEP     6.0f        // 舵机每20ms最多转6°(≈300°/s)：消除突跳、保护舵机
#define STRAIGHT_SETTLE_MS  300         // 松开方向后先直走300ms再开始纠偏，避免反方向抽搐
#define STRAIGHT_SETTLE_MAX_MS 1500     // 稳定期最长1.5s：还在转(|yawRate|>YAW_SETTLE_RATE)就继续等
#define YAW_SETTLE_RATE     12.0f       // 稳定期判据：残余偏航角速度大于该值(°/s)就先不启用航向环
#define HEADING_KD          0.45f       // 偏航角速度阻尼：抑制航向环过冲/反方向抽搐
#define NAV_CRUISE_THROTTLE 50.0f       // 远距离巡航油门(%)
#define NAV_SLOW_THROTTLE   30.0f       // 接近目标时降速(%)
#define NAV_SLOW_CM         40.0f       // 定点减速距离(cm)

#define RAD2DEG             57.29578f
#define DEG2RAD             0.01745329f
#define CLAMP(x, lo, hi)    ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))

/*------------------ 速度环PI ------------------*/
typedef struct
{
	float Kp;
	float Ki;
	float Out;
	float LastErr;
} SpeedPID_t;

/*------------------ 小车状态 ------------------*/
static uint8_t  Car_Running = 0;                    // 运行标志
static uint8_t  Car_Mode    = CAR_MODE_STOP;        // 当前模式

static float    Car_Throttle = 0.0f;                // 遥控油门 -100~100
static float    Car_SteerCmd = 0.0f;                // 遥控转向 -100~100

static float    Car_TargetX  = 0.0f;                // 定点目标(cm)
static float    Car_TargetY  = 0.0f;

static float    Car_PosX     = 0.0f;                // 里程计位置(cm)
static float    Car_PosY     = 0.0f;
static float    Car_Yaw      = 0.0f;
static float    Car_Speed    = 0.0f;                // 平均速度(cm/s)
static float    Car_Servo    = 90.0f;               // 舵机角度(度)

static uint32_t Car_LastCmdTick = 0;                // 最近一次收到指令的时刻
static uint8_t  Car_SteerOnly = 0;                 // 1=只打舵，后轮不转
static uint32_t Car_LastSteerTick = 0;              // 最近一次收到打舵命令的时刻
static float    Car_ServoAbs  = -1.0f;              // >=0 时舵机按绝对角度输出（$K 测试）
static uint8_t  Car_TestMode = 0;                   // 1=开环PWM测试模式（$P命令）
static int16_t  Car_TestL = 0;                      // 测试模式左轮PWM
static int16_t  Car_TestR = 0;                      // 测试模式右轮PWM
static SpeedPID_t PidL, PidR;
static float Car_TgtL = 0.0f, Car_TgtR = 0.0f;  // 限幅后的左右轮目标速度

static float    Car_YawRef   = 0.0f;                // 航向保持参考角
static float    Car_YawInt   = 0.0f;                // 航向积分项(度)
static float    Car_YawIntFwd = 0.0f;              // 前进方向学到的直行偏置(积分项，度)，跨段保留
static float    Car_YawIntRev = 0.0f;              // 倒车方向学到的直行偏置(积分项，度)
static float    Car_LastDirSign = 0.0f;            // 上一控制周期的行进方向；0=没在直行（用于检测起步/换向）
static uint8_t  NavKStep     = 0;                   // 掉头段：0=前进段 1=倒车段
static uint32_t NavKStepTick = 0;                   // 掉头段切换时刻
static float    NavKSegYaw   = 0.0f;                // 掉头段起始航向
static uint32_t NavKStartTick = 0;                 // 本次导航开始掉头的时刻
static uint8_t  NavKDone      = 1;                 // 1=本次导航不再掉头（防止来回抽）
static float    Car_ServoOut = SERVO_CENTER_ANGLE;  // 实际输出到舵机的角度(带限速)
static uint32_t Car_SettleTick = 0;                 // 最近一次松方向键的时刻
static float    Car_ServoTrim = SERVO_TRIM_DEG;   // 运行时可调的中位补偿($W 命令修改)

static uint32_t LastRxTick = 0;                     // 接收速率统计
static uint32_t LastRxBytes = 0;
static uint32_t Car_RxRate = 0;                     // 蓝牙最近1秒收到的字节数

/* 主循环用到的缓冲：接收一行命令用 Line，回传组帧用 TxBuf */
static char Line[48];
static char TxBuf[112];

/* 角度归一到 -180~180 */
static float NormalizeAngle(float angle)
{
	while (angle >  180.0f) angle -= 360.0f;
	while (angle < -180.0f) angle += 360.0f;
	return angle;
}

/* 速度环：增量式PI，输出PWM */
static int16_t SpeedPID_Update(SpeedPID_t *pid, float target, float actual)
{
	float err = target - actual;

	float inc = pid->Kp * (err - pid->LastErr) + pid->Ki * err;

	/* 抗积分饱和：输出已到极限且这次还要往外推时，不再累加 */
	if ((pid->Out < MOTOR_PWM_MAX || inc < 0.0f) && (pid->Out > -MOTOR_PWM_MAX || inc > 0.0f))
	{
		pid->Out += inc;
	}
	pid->LastErr = err;

	if (pid->Out >  MOTOR_PWM_MAX) pid->Out =  MOTOR_PWM_MAX;
	if (pid->Out < -MOTOR_PWM_MAX) pid->Out = -MOTOR_PWM_MAX;

	return (int16_t)pid->Out;
}

static void SpeedPID_Reset(SpeedPID_t *pid)
{
	pid->Out = 0.0f;
	pid->LastErr = 0.0f;
}

/* 舵机输出限速：每 20ms 最多转 SERVO_SLEW_STEP 度，消除指令突跳 */
static void Car_ApplyServo(float target)
{
	float d = target - Car_ServoOut;

	if (d >  SERVO_SLEW_STEP) d =  SERVO_SLEW_STEP;
	if (d < -SERVO_SLEW_STEP) d = -SERVO_SLEW_STEP;

	Car_ServoOut += d;
	Servo_SetAngle(Car_ServoOut);
}

/* 停车：电机断电、舵机回中、清积分 */
static void Car_Stop(void)
{
	Car_Running = 0;
	Car_Mode = CAR_MODE_STOP;
	Car_Throttle = 0.0f;
	Car_SteerCmd = 0.0f;
	Car_SteerOnly = 0;
	Car_ServoAbs = -1.0f;
	Car_YawInt = 0.0f;
	Car_LastDirSign = 0.0f;
	Motor_SetPWM(0, 0);
			Car_ApplyServo(SERVO_CENTER_ANGLE);
	Car_Servo = SERVO_CENTER_ANGLE;
	SpeedPID_Reset(&PidL);
	SpeedPID_Reset(&PidR);
}

/*------------------ 初始化 ------------------*/
void Car_Init(void)
{
	delay_init();                   // 必须先初始化延时
	Timer_Init();                   // 1ms节拍
	Key_Init();
	Motor_Init();
	Encoder_Init();
	Servo_Init();
	Attitude_Init();                // 内部做MPU6050初始化与陀螺零偏校准，车要静止
	Comm_Init();
	Display_Init();

	Servo_SetAngle(SERVO_CENTER_ANGLE);
	Motor_SetPWM(0, 0);

	PidL.Kp = 4.0f;  PidL.Ki = 0.6f;
	PidR.Kp = 4.0f;  PidR.Ki = 0.6f;
	Car_Stop();

	Car_LastCmdTick = Timer_GetTick();
}

/*------------------ 启动/停止切换（按键） ------------------*/
void Car_ToggleRun(void)
{
	if (Car_Running)
	{
		Car_Stop();
	}
	else
	{
		Car_Running = 1;
		Car_Throttle  = 0.0f;               /* 启动瞬间先保证油门/目标速度为0，防止残留值直接窜车 */
		Car_SteerCmd  = 0.0f;
		Car_TgtL      = 0.0f;
		Car_TgtR      = 0.0f;
		Car_Mode = CAR_MODE_REMOTE;
		Car_YawInt = Car_YawIntFwd;         /* 起步就用上次学到的直行偏置 */
		Car_LastDirSign = 0.0f;
		Car_SteerOnly = 0;
		Car_YawRef = Car_Yaw;
		Car_LastCmdTick = Timer_GetTick();
	}
}

uint8_t Car_IsRunning(void) { return Car_Running; }
uint8_t Car_GetMode(void)   { return Car_Mode; }

/*------------------ 解析一行上位机命令 ------------------*/
static void Car_HandleLine(char *line)
{
	ProtocolCmd_t cmd;

	if (Protocol_Parse(line, &cmd) == 0) return;

	Car_TestMode = 0;                       // 除$P外，任何命令都退出开环测试

	/* 停止状态：只接受"打舵 / 停车 / 查版本"，
	   其他驱动命令直接丢弃，避免被存起来、一启动就突然执行 */
	if (Car_Running == 0)
	{
		if (cmd.type == CMD_STEER)
		{
			Car_SteerOnly     = 1;
			Car_ServoAbs      = -1.0f;
			Car_SteerCmd      = CLAMP(cmd.a, -100.0f, 100.0f);
			Car_LastSteerTick = Timer_GetTick();
		}
		else if (cmd.type == CMD_SERVO)
		{
			Car_SteerOnly     = 1;
			Car_ServoAbs      = CLAMP(cmd.a, SERVO_MIN_ANGLE, SERVO_MAX_ANGLE);
			Car_SteerCmd      = 0.0f;
			Car_LastSteerTick = Timer_GetTick();
		}
		else if (cmd.type == CMD_REMOTE)
		{
			/* 停止时只接受"转向"部分：油门坚决不存，防止启动后突然冲出去 */
			Car_SteerOnly     = 1;
			Car_ServoAbs      = -1.0f;
			Car_SteerCmd      = CLAMP(cmd.b, -100.0f, 100.0f);
			Car_LastSteerTick = Timer_GetTick();
		}
		else if (cmd.type == CMD_STOP)
		{
			Car_Stop();
		}
		else if (cmd.type == CMD_TRIM)            // 舵机中位补偿：停车时也能调
		{
			Car_ServoTrim = CLAMP(cmd.a, -20.0f, 20.0f);
		}
		else if (cmd.type == CMD_VERSION)
		{
			Comm_SendString(COMM_BT, CAR_FW_VERSION "\r\n");
			Comm_SendString(COMM_GS, CAR_FW_VERSION "\r\n");
		}
		return;                             /* 模式保持 STOP，不跳 REMOTE */
	}

	switch (cmd.type)
	{
		case CMD_REMOTE:                        // 遥控（只有按过WK-UP才能驱动）
			Car_SteerOnly = 0;
			Car_ServoAbs  = -1.0f;
			Car_Throttle  = CLAMP(cmd.a, -100.0f, 100.0f);
			Car_SteerCmd  = CLAMP(cmd.b, -100.0f, 100.0f);
			Car_Mode      = CAR_MODE_REMOTE;
			Car_LastCmdTick = Timer_GetTick();
			break;

		case CMD_GOTO:                          // 定点导航
			Car_SteerOnly = 0;
			Car_TargetX = cmd.a;
			Car_TargetY = cmd.b;
			Car_YawInt  = 0.0f;
			NavKStep    = 0;
			NavKStartTick = Timer_GetTick();
			NavKDone      = 0;
			NavKStepTick = Timer_GetTick();
			NavKSegYaw  = Car_Yaw;
			Car_Mode = CAR_MODE_GOTO;
			Car_LastCmdTick = Timer_GetTick();
			break;

		case CMD_STRAIGHT:                      // 锁航向直行
			Car_SteerOnly = 0;
			Car_Throttle = CLAMP(cmd.a, -100.0f, 100.0f);
			Car_SteerCmd = 0.0f;
			Car_YawRef = Car_Yaw;
			Car_LastDirSign = 0.0f;             /* 下一控制周期按方向载入学到的直行偏置 */
			Car_SettleTick = Timer_GetTick();   /* 锁航向后先走 300ms 稳定期 */
			Car_Mode = CAR_MODE_REMOTE;
			Car_LastCmdTick = Timer_GetTick();
			break;

		case CMD_PWM:                           // 开环测试
			Car_SteerOnly = 0;
			Car_TestMode = 1;
			Car_TestL = (int16_t)CLAMP(cmd.a, -MOTOR_PWM_MAX, MOTOR_PWM_MAX);
			Car_TestR = (int16_t)CLAMP(cmd.b, -MOTOR_PWM_MAX, MOTOR_PWM_MAX);
			Car_Mode = CAR_MODE_REMOTE;
			Car_LastCmdTick = Timer_GetTick();
			break;

		case CMD_STEER:                         // 行驶中打舵：只改方向，油门保持不变
			Car_SteerOnly = 0;
			Car_ServoAbs  = -1.0f;
			Car_SteerCmd  = CLAMP(cmd.a, -100.0f, 100.0f);
			Car_LastSteerTick = Timer_GetTick();
			break;

		case CMD_SERVO:                         // 舵机绝对角度（$K,角度），行驶中也只改方向
			Car_SteerOnly = 0;
			Car_ServoAbs  = CLAMP(cmd.a, SERVO_MIN_ANGLE, SERVO_MAX_ANGLE);
			Car_LastSteerTick = Timer_GetTick();
			break;

		case CMD_TRIM:                          // 舵机中位补偿(度)：直行还偏就微调
			Car_ServoTrim = CLAMP(cmd.a, -20.0f, 20.0f);
			Car_YawInt = 0.0f;                  // 换补偿时清积分，立刻生效
			Car_YawIntFwd = 0.0f;               // 中位变了，学到的直行偏置作废，重新学
			Car_YawIntRev = 0.0f;
			break;

		case CMD_VERSION:                       // 查询固件版本
			Comm_SendString(COMM_BT, CAR_FW_VERSION "\r\n");
			Comm_SendString(COMM_GS, CAR_FW_VERSION "\r\n");
			break;

		case CMD_STOP:                          // 停车
			Car_Stop();
			break;
	}
}
/*------------------ 20ms控制 ------------------*/
static void Car_Control(void)
{
	float speedL, speedR;
	float steerDeg = 0.0f;
	float throttle = 0.0f;
	float targetSpeed;
	float yawRate = 0.0f;                   /* 偏航角速度(°/s，左转为正)，用于航向阻尼/稳定期判断 */

	Car_Yaw = Attitude_GetYaw();
	yawRate = Attitude_GetYawRate();
	speedL = Encoder_GetLeftSpeed();
	speedR = Encoder_GetRightSpeed();
	Car_Speed = (speedL + speedR) * 0.5f;

	if (Car_TestMode)                       // 开环测试：直接给PWM，不走速度环
	{
		Motor_SetPWM(Car_TestL, Car_TestR);
		return;
	}

	if (Car_SteerOnly)                      // 只打舵：舵机跟随指令，后轮断电
	{
		/* 打舵超时：连续发送时一直保持；停发超过 STEER_TIMEOUT_MS 就自动回正 */
		if (Timer_GetTick() - Car_LastSteerTick > STEER_TIMEOUT_MS)
		{
			Car_SteerOnly = 0;
			Car_ServoAbs  = -1.0f;
			Car_SteerCmd  = 0.0f;
			Car_Throttle  = 0.0f;           // 回正的同时把油门清零，避免回到遥控后突然前进
		}
		else
		{
			if (Car_ServoAbs >= 0.0f) Car_Servo = Car_ServoAbs;
			else Car_Servo = CLAMP(SERVO_CENTER_ANGLE + STEER_DEG(Car_SteerCmd) + Car_ServoTrim, SERVO_MIN_ANGLE, SERVO_MAX_ANGLE);
			Car_ApplyServo(Car_Servo);
			Motor_SetPWM(0, 0);
			SpeedPID_Reset(&PidL);
			SpeedPID_Reset(&PidR);
			return;
		}
	}

	if (Car_Running == 0)                   // 停止状态
	{
		Motor_SetPWM(0, 0);
		Servo_SetAngle(SERVO_CENTER_ANGLE);
		Car_Servo    = SERVO_CENTER_ANGLE;
		Car_ServoOut = SERVO_CENTER_ANGLE;   /* 同步限速器，重新启动时不会一下甩到目标角 */
		Car_TgtL = 0.0f;
		Car_TgtR = 0.0f;
		SpeedPID_Reset(&PidL);
		SpeedPID_Reset(&PidR);
		return;
	}


	if (Car_Mode == CAR_MODE_REMOTE)
	{
		/* 指令断流（手机断开/丢包）：每个控制周期把油门收一点，平滑停车不顿挫 */
		if (Timer_GetTick() - Car_LastCmdTick > CMD_TIMEOUT_MS)
		{
			if (Car_Throttle > 0.0f)      { Car_Throttle -= 7.0f; if (Car_Throttle < 0.0f) Car_Throttle = 0.0f; }
			else if (Car_Throttle < 0.0f) { Car_Throttle += 7.0f; if (Car_Throttle > 0.0f) Car_Throttle = 0.0f; }
			Car_SteerCmd = 0.0f;
		}

		throttle = Car_Throttle;

		if (fabsf(Car_SteerCmd) < 5.0f)     // 转向为零：走直线
		{
			if (fabsf(throttle) > 1.0f)
			{
				/* 两个手段叠加：
				   1) 轮速差补偿：左轮比右轮快就往左修，机械上保证两轮同速（走直线的根本）
				   2) 航向保持：抑制颠簸造成的突发偏航；参考航向缓慢跟随当前航向，
				      不和陀螺零漂较劲，否则会慢慢画出一条弧线 */
				/* 倒车时舵机纠偏方向相反：整体乘一个方向系数，否则越修越偏 */
				float dirSign = (throttle >= 0.0f) ? 1.0f : -1.0f;

				/* 起步/换向：载入该方向上次学到的直行偏置（不再从 0 开始积分） */
				if (dirSign != Car_LastDirSign)
				{
					Car_LastDirSign = dirSign;
					Car_YawInt = (dirSign > 0.0f) ? Car_YawIntFwd : Car_YawIntRev;
				}

				/* 稳定期：刚松开方向键后，等车身残余转动停下来再启用航向环。
				   原来固定 300ms，车速快时车还在转，航向环一上来就往反方向猛打舵 → 前轮"抽搐"。
				   现在：至少 300ms；若还在转(|yawRate|>YAW_SETTLE_RATE)继续等，最多 1.5s。 */
				if (Timer_GetTick() - Car_SettleTick < STRAIGHT_SETTLE_MS ||
				    (Timer_GetTick() - Car_SettleTick < STRAIGHT_SETTLE_MAX_MS && fabsf(yawRate) > YAW_SETTLE_RATE))
				{
					steerDeg   = 0.0f;
					Car_YawRef = Car_Yaw;
					Car_YawInt = (dirSign > 0.0f) ? Car_YawIntFwd : Car_YawIntRev;
				}
				else
				{
					float yawErr = NormalizeAngle(Car_YawRef - Car_Yaw);

					/* 航向PI + 偏航角速度阻尼：积分吃掉固定单侧跑偏，阻尼项抑制过冲/反抽 */
					Car_YawInt += HEADING_KI * yawErr * (CONTROL_MS / 1000.0f);
					Car_YawInt  = CLAMP(Car_YawInt, -HEADING_INT_MAX, HEADING_INT_MAX);

					steerDeg = dirSign * (YAW_SIGN * (HEADING_KP * yawErr + Car_YawInt)
					                    - STRAIGHT_K * (speedL - speedR)
					                    + HEADING_KD * yawRate);
					steerDeg = CLAMP(steerDeg, -28.0f, 28.0f);

					Car_YawRef += HEADING_REF_LEASE * NormalizeAngle(Car_Yaw - Car_YawRef);

					/* 学到的直行偏置按方向存起来，下一段直行直接接着用 */
					if (dirSign > 0.0f) Car_YawIntFwd = Car_YawInt;
					else                Car_YawIntRev = Car_YawInt;
				}
			}
			else
			{
				/* 没在驱动：参考航向跟随当前航向（停车期间车被转动过，再起步也不会朝老航向猛纠），
				   学到的偏置保留不清零；置 0 让下次起步重新载入对应方向的偏置 */
				Car_YawRef = Car_Yaw;
				Car_LastDirSign = 0.0f;
			}
		}
		else                                // 手动转向
		{
			Car_YawRef = Car_Yaw;           // 一转向就重新记录参考航向
			Car_SettleTick = Timer_GetTick();   /* 松手后开始计时，用于直行稳定期 */
			Car_YawInt = 0.0f;
			Car_LastDirSign = 0.0f;         /* 下段直行重新载入学到的偏置 */
			steerDeg = STEER_DEG(Car_SteerCmd);
		}
	}
	else if (Car_Mode == CAR_MODE_GOTO)
	{
		float dx = Car_TargetX - Car_PosX;
		float dy = Car_TargetY - Car_PosY;
		float dist = sqrtf(dx * dx + dy * dy);
		float targetYaw, err;

		if (dist < NAV_ARRIVE_CM)           // 到达目标点
		{
			/* 到达后不停车：回到"遥控运行"状态、油门清零，
			   省得每次用地面站跑完还要再去按一下启动键 */
			Car_Mode        = CAR_MODE_REMOTE;
			Car_Throttle    = 0.0f;
			Car_SteerCmd    = 0.0f;
			Car_SteerOnly   = 0;
			Car_YawRef      = Car_Yaw;
			Car_YawInt = 0.0f;
			Car_LastCmdTick = Timer_GetTick();  /* 给后续遥控指令留出超时窗口 */

			throttle = 0.0f;
			steerDeg = 0.0f;
		}
		else
		{
			/* 期望航向 = 当前位置指向目标的方向 */
			targetYaw = atan2f(dy, dx) * RAD2DEG;
			err = NormalizeAngle(targetYaw - Car_Yaw);

			if (NavKDone == 0 && fabsf(err) > NAV_U_TURN_DEG &&
			    Timer_GetTick() - NavKStartTick < NAV_TURN_MAX_MS)
			{
				float dir = (err > 0.0f) ? -1.0f : 1.0f;

				/* 每段转够 NAV_TURN_SEG_DEG 或超时，就换下一段 */
				if (fabsf(NormalizeAngle(Car_Yaw - NavKSegYaw)) > NAV_TURN_SEG_DEG ||
				    Timer_GetTick() - NavKStepTick > NAV_TURN_SEG_MS)
				{
					NavKStepTick = Timer_GetTick();
					NavKSegYaw   = Car_Yaw;
					NavKStep     = (NavKStep == 0) ? 1 : 0;
				}

				if (NavKStep == 0)     /* 前进满舵：车头快速摆向目标方向 */
				{
					steerDeg = dir * STEER_MAX_DEG;
					throttle = NAV_U_TURN_THROTTLE;
				}
				else                   /* 倒车满舵：把车尾甩过来，累计转角更大 */
				{
					steerDeg = -dir * STEER_MAX_DEG;
					throttle = -NAV_U_TURN_THROTTLE;
				}
			}
			else
			{
				NavKDone = 1;      /* 一次导航只掉一次头，防止在两段之间反复抽 */

				if (fabsf(err) > NAV_ALIGN_DEG)   /* 车头还没对准：一律前进 + 打舵 */
				{
					steerDeg = CLAMP(YAW_SIGN * NAV_ALIGN_KP * err, -STEER_MAX_DEG, STEER_MAX_DEG);
					throttle = NAV_ALIGN_THROTTLE;
				}
				else                              /* 已对准：走直线，越靠近目标越慢 */
				{
					Car_YawRef = targetYaw;

					if (dist < NAV_SLOW_CM) throttle = NAV_SLOW_THROTTLE;
					else                    throttle = NAV_CRUISE_THROTTLE;

					steerDeg = CLAMP(YAW_SIGN * NAV_STEER_KP * NormalizeAngle(targetYaw - Car_Yaw)
					                 - STRAIGHT_K * (speedL - speedR),
					                 -STEER_MAX_DEG, STEER_MAX_DEG);
				}
			}
		}
	}

	/* 油门(%) → 目标速度(cm/s) */
	targetSpeed = throttle * SPEED_MAX_CM_S / 100.0f;

	/* 转向：先整体降速，再做内慢外快的差速；目标速度再经限幅，换挡/打舵不再顿挫 */
	{
		float tl = targetSpeed, tr = targetSpeed;

		if (Car_Mode == CAR_MODE_REMOTE && fabsf(Car_SteerCmd) >= 5.0f)
		{
			float d = STEER_DIFF_GAIN * Car_SteerCmd / 100.0f;

			/* 转弯时整体降速：转弯半径更小，感觉更跟手 */
			tl = targetSpeed * (1.0f - TURN_SLOW_GAIN * fabsf(Car_SteerCmd) / 100.0f);
			tr = tl;

			/* 内轮慢、外轮快 */
			tl *= (1.0f + d);
			tr *= (1.0f - d);
		}

		/* 目标速度限幅：每 20ms 最多变化 TARGET_SLEW，消除目标突变造成的顿挫 */
		if (tl > Car_TgtL + TARGET_SLEW) tl = Car_TgtL + TARGET_SLEW;
		if (tl < Car_TgtL - TARGET_SLEW) tl = Car_TgtL - TARGET_SLEW;
		if (tr > Car_TgtR + TARGET_SLEW) tr = Car_TgtR + TARGET_SLEW;
		if (tr < Car_TgtR - TARGET_SLEW) tr = Car_TgtR - TARGET_SLEW;
		Car_TgtL = tl;
		Car_TgtR = tr;

		/* 速度环输出 */
		Motor_SetPWM(SpeedPID_Update(&PidL, tl, speedL),
		             SpeedPID_Update(&PidR, tr, speedR));
	}

	/* 舵机输出：中位 + 修正角，限幅在机械允许范围内 */
	Car_Servo = CLAMP(SERVO_CENTER_ANGLE + steerDeg + Car_ServoTrim, SERVO_MIN_ANGLE, SERVO_MAX_ANGLE);
	Car_ApplyServo(Car_Servo);
}

/*------------------ 里程计（与控制同周期） ------------------*/
static void Car_UpdateOdometry(void)
{
	float dt = CONTROL_MS / 1000.0f;
	float rad = Car_Yaw * DEG2RAD;

	Car_PosX += Car_Speed * cosf(rad) * dt;
	Car_PosY += Car_Speed * sinf(rad) * dt;
}

/*------------------ 主循环调度 ------------------*/
void Car_Task(void)
{
	static uint32_t LastLoop = 0;
	static uint32_t LastCtrl = 0;
static uint16_t KeyHoldMs = 0;                   // 按键持续按住时间(ms)
static uint16_t KeyTestMs = 0;                   // 开环自检剩余时间(ms)
	static uint32_t LastDisp = 0;
	static uint32_t LastTelem = 0;
	static uint32_t LastTelemBt = 0;
	static uint32_t LastKeyTick = 0;   /* 按键切换最小间隔 */
	static uint32_t StillSince = 0;     /* 车速≈0 的起始时刻，用于判断"车停着" */
	static uint32_t CoastSince = 0;     /* 松油门后滑行的起始时刻，用于"滑行学零偏" */
	static uint32_t SteerFreeTick = 0;  /* 最近一次打方向/导航的时刻：直行满1s才敢在滑行时学零偏 */

	uint32_t now = Timer_GetTick();

	/* 10ms：按键、串口命令、传感器 */
	if (now - LastLoop >= LOOP_MS)
	{
		LastLoop = now;

		/* 长按 WK-UP 约1.2秒：两轮同时给 +250 PWM 的开环自检（车必须架空！）
		   用来确认"正 PWM 是不是让车往前开"，松手2秒后自动停 */
		if (Key_GetRaw())
		{
			if (KeyHoldMs < 3000) KeyHoldMs += LOOP_MS;
			if (KeyHoldMs == 1200 && KeyTestMs == 0)
			{
				Car_TestMode = 1;
				Car_TestL = 400;
				Car_TestR = 400;
				KeyTestMs = 2000;
			}
		}
		else KeyHoldMs = 0;

		if (KeyTestMs)
		{
			KeyTestMs = (KeyTestMs > LOOP_MS) ? (uint16_t)(KeyTestMs - LOOP_MS) : 0;
			if (KeyTestMs == 0)
			{
				Car_TestMode = 0;
				Car_Stop();                 /* 自检结束回到停止状态 */
			}
		}

		if (Key_Scan() && now - LastKeyTick > 400)   /* 防止按键抖动导致 RUN/OFF 反复翻转 */
		{
			LastKeyTick = now;
			Car_ToggleRun();
		}

		if (Comm_ReadLine(COMM_BT, Line, sizeof(Line))) Car_HandleLine(Line);
		if (Comm_ReadLine(COMM_GS, Line, sizeof(Line))) Car_HandleLine(Line);

		Encoder_Update();

		/* 静止检测：不在驱动且车速≈0 持续 300ms → 认为车停着，
		   让姿态模块在线学习陀螺零偏并冻结航向积分（消除 yaw 缓慢自增/自减） */
		if (fabsf(Car_Speed) < 2.0f && fabsf(Car_Throttle) < 1.0f && !Car_TestMode)
		{
			if (StillSince == 0) StillSince = now;
		}
		else
		{
			StillSince = 0;
		}
		Attitude_SetStationary((StillSince != 0 && (now - StillSince) >= 300) ? 1 : 0);

		/* 滑行学零偏：松油门后车还在滑行的那一段（1~2s）既没驱动也没打方向，航向基本不变，
		   这是"行驶中"陀螺零偏最好的采样时机。刚打过方向（1s 内）或正在定点导航时不学 ——
		   此时车可能还在转，会把真实的转向当成零偏。 */
		if (Car_Mode == CAR_MODE_GOTO || Car_SteerOnly || fabsf(Car_SteerCmd) >= 5.0f)
			SteerFreeTick = now;

		if (Car_Mode == CAR_MODE_REMOTE && !Car_TestMode && !Car_SteerOnly &&
		    fabsf(Car_SteerCmd) < 5.0f && fabsf(Car_Throttle) < 1.0f &&
		    fabsf(Car_Speed) >= 2.0f && (now - SteerFreeTick) >= 1000)
		{
			if (CoastSince == 0) CoastSince = now;
		}
		else
		{
			CoastSince = 0;
		}
		Attitude_SetCoastLearn((CoastSince != 0 && (now - CoastSince) >= 150) ? 1 : 0);

		Attitude_Update();
	}

	/* 20ms：控制 + 里程计 */
	if (now - LastCtrl >= CONTROL_MS)
	{
		LastCtrl = now;
		Car_Control();
		Car_UpdateOdometry();
	}

	/* 200ms：OLED显示 */
	if (now - LastDisp >= DISPLAY_MS)
	{
		LastDisp = now;
		Display_Update(Car_Running ? (Car_TestMode ? 3 : (Car_SteerOnly ? 4 : Car_Mode)) : 0, Car_Running, Car_Speed,
		               Car_PosX, Car_PosY, Car_Yaw, Car_Servo);
	}

	/* 100ms：回传地面站 */
	if (now - LastTelem >= TELEMETRY_MS)
	{
		LastTelem = now;
		Protocol_BuildTelemetry(TxBuf, Car_Mode, Car_Running,
		                        Car_PosX, Car_PosY, Car_Yaw,
		                        Attitude_GetPitch(), Attitude_GetRoll(),
		                        Car_Speed, Car_Servo,
		                        Car_TargetX, Car_TargetY);
		Comm_SendString(COMM_GS, TxBuf);
	}

	/* 250ms：回传给手机蓝牙（9600 波特率下降低速率，避免占满链路导致遥控卡顿） */
	/* 1秒统计一次蓝牙接收速率 */
	if (now - LastRxTick >= 1000)
	{
		LastRxTick  = now;
		Car_RxRate  = Comm_GetRxBytes(COMM_BT) - LastRxBytes;
		LastRxBytes = Comm_GetRxBytes(COMM_BT);
	}

	if (now - LastTelemBt >= TELEMETRY_BT_MS)
	{
		LastTelemBt = now;
		Protocol_BuildTelemetry(TxBuf, Car_Mode, Car_Running,
		                        Car_PosX, Car_PosY, Car_Yaw,
		                        Attitude_GetPitch(), Attitude_GetRoll(),
		                        Car_Speed, Car_Servo,
		                        Car_TargetX, Car_TargetY);
		Comm_SendString(COMM_BT, TxBuf);
	}
}
