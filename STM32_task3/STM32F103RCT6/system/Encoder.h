#ifndef __ENCODER_H
#define __ENCODER_H

#include "stm32f10x.h"

/*
 * ===== 编码器参数（换电机/换轮子只改这里）=====
 *   ENCODER_LINES     ：编码器线数（电机轴每转输出的脉冲数）
 *                       13线霍尔填 13.0f；500线GMR填 500.0f
 *   ENCODER_GEAR      ：减速比，1:30 就填 30.0f
 *   ENCODER_QUAD      ：四倍频（A/B两相上下沿都计数），固定 4.0f
 *   ENCODER_CPR       ：减速箱输出轴转一圈的计数值 = 线数×4×减速比
 *                       13线×4×30 = 1560
 *   ENCODER_DIAMETER_CM：轮子直径(cm)，65mm 轮填 6.5f
 *   ENCODER_WHEEL_CM  ：轮子转一圈走的距离 = π×直径 ≈ 20.42cm
 *   单计数分辨率 = 20.42/1560 ≈ 0.0131cm（约0.13mm）
 */
#define ENCODER_LINES        13.0f
#define ENCODER_GEAR         30.0f
#define ENCODER_QUAD         4.0f
#define ENCODER_CPR          (ENCODER_LINES * ENCODER_QUAD * ENCODER_GEAR)
#define ENCODER_DIAMETER_CM  6.5f
#define ENCODER_WHEEL_CM     (3.14159265f * ENCODER_DIAMETER_CM)
#define ENCODER_PERIOD_MS    10.0f

#define ENCODER_L_DIR        (-1.0f)    /* 左轮计数方向：实测推车前进为负，故取 -1 */
#define ENCODER_R_DIR        (1.0f)     /* 右轮计数方向，装反了改成 -1.0f */

void  Encoder_Init(void);               /* 初始化TIM8(左)/TIM4(右)编码器模式 */
void  Encoder_Update(void);             /* 每10ms调用一次，更新速度与里程 */
float Encoder_GetLeftSpeed(void);       /* 左轮速度 cm/s */
float Encoder_GetRightSpeed(void);      /* 右轮速度 cm/s */
float Encoder_GetDistance(void);        /* 左右轮平均里程 cm */
void  Encoder_ResetDistance(void);

#endif
