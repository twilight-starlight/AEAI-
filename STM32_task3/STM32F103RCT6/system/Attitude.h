#ifndef __ATTITUDE_H
#define __ATTITUDE_H

#include "stm32f10x.h"

void  Attitude_Init(void);          // 初始化MPU6050并校准陀螺仪零偏
void  Attitude_Update(void);        // 每隔10ms调用一次，解算姿态
float Attitude_GetPitch(void);      // 俯仰角，单位度
float Attitude_GetRoll(void);       // 横滚角，单位度
float Attitude_GetYaw(void);        // 航向角，单位度，-180~180，上电时为0
void  Attitude_SetStationary(uint8_t stationary);  // 1=车停着：在线学习陀螺零偏且不积分航向
void  Attitude_SetCoastLearn(uint8_t enable);      // 1=滑行中：只在线学习Z轴零偏，航向照常积分
float Attitude_GetYawRate(void);    // 偏航角速度(°/s)，左转为正，已减零偏

#endif
