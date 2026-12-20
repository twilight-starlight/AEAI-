#include "stm32f10x.h"                  // Device header
#include "Car.h"

/*
 * STM32F103RCT6 智能小车主程序
 * 所有功能都在 system 文件夹的各模块里实现，这里只做初始化和循环调度
 *
 *  system/Timer.c    1ms 系统节拍
 *  system/Key.c      按键启停
 *  system/Motor.c    TB6612 电机驱动 + PWM
 *  system/Encoder.c  编码电机测速、计里程
 *  system/Servo.c    舵机转向
 *  system/Attitude.c MPU6050 姿态解算
 *  system/Comm.c     蓝牙(USART1) + 地面站(USART2) 收发
 *  system/Protocol.c 通信协议解析与回传组帧
 *  system/Display.c  OLED 显示
 *  system/Car.c      整车逻辑：遥控、定点导航、里程计、直线保持
 */
int main(void)
{
	Car_Init();

	while (1)
	{
		Car_Task();
	}
}
