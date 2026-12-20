#ifndef __PROTOCOL_H
#define __PROTOCOL_H

#include "stm32f10x.h"

/*
 * 通信协议（文本帧，以换行结尾，方便电脑端/手机端调试）
 *
 * 上位机 → 小车：
 *   $M,<油门>,<转向>    遥控：油门 -100~100，转向 -100~100(负数左转)
 *   $G,<x>,<y>          定点导航：小车去往坐标(x,y)，单位cm
 *   $D,<油门>          直线行驶：锁定航向直行，油门 -100~100
 *   $P,<左PWM>,<右PWM> 开环测试：直接给两路PWM -1000~1000，不过速度环，调电机方向和接线用
 *   $S                  停车
 *   X<油门>             前进/后退：X40 前进40%，X-30 后退30%
 *   L / R               原地打舵（只动舵机，后轮不转），C 回正
 *   $W,<度>            舵机中位补偿：+ 往右修，- 往左修（直行还偏就调它）
 *   $S                  停车
 * 也支持单字符（蓝牙调试助手临时测试）：F前进 B后退 L左转 R右转 S停车
 *
 * 小车 → 上位机（每100ms一帧）：
 *   $T,<模式>,<运行>,<x>,<y>,<航向>,<俯仰>,<横滚>,<速度>,<舵机角>,<目标x>,<目标y>
 */
#define CMD_NONE        0
#define CMD_REMOTE      1
#define CMD_GOTO        2
#define CMD_STOP        3
#define CMD_STRAIGHT    4
#define CMD_PWM         5
#define CMD_STEER       6        // 只打舵（舵机单独动，后轮不转）
#define CMD_SERVO       7        // 舵机绝对角度测试 0~180
#define CMD_VERSION     8        // 查询固件版本
#define CMD_TRIM        9        // 舵机中位补偿(度)，直行仍偏时微调

typedef struct
{
	uint8_t type;       // 命令类型 CMD_xxx
	float a;            // 第一个参数
	float b;            // 第二个参数
} ProtocolCmd_t;

uint8_t Protocol_Parse(char *line, ProtocolCmd_t *cmd);
void    Protocol_BuildTelemetry(char *buf, uint8_t mode, uint8_t running,
                                float x, float y, float yaw,
                                float pitch, float roll,
                                float speed, float servo,
                                float targetX, float targetY);

#endif
