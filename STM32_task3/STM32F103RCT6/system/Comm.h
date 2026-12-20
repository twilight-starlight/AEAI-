#ifndef __COMM_H
#define __COMM_H

#include "stm32f10x.h"

/*
 * 两路串口：
 *   COMM_BT：USART1 (PA9-TX / PA10-RX)，接蓝牙模块，手机遥控
 *   COMM_GS：USART2 (PA2-TX / PA3-RX)，接电脑/第二块蓝牙，地面站通信
 * 接收全部用中断+环形缓冲，主循环里按行取，不会卡住主程序
 */
#define COMM_BT     0
#define COMM_GS     1

#define COMM_BAUD   9600                // 蓝牙模块默认9600；若用 AT+UART=115200,0,0 改了模块，这里同步改成 115200                // 蓝牙模块默认9600，USART2也用9600保持一致

void    Comm_Init(void);
uint8_t Comm_ReadLine(uint8_t port, char *buf, uint8_t size);   // 取到一行返回1
/* 诊断用：该串口累计收到的字节数（判断蓝牙/上位机有没有发来数据） */
uint32_t Comm_GetRxBytes(uint8_t port);
void    Comm_SendString(uint8_t port, const char *str);         // 发送字符串

#endif
