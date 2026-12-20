#ifndef __MPU6050_I2C_H
#define __MPU6050_I2C_H
#include "stm32f10x.h"                  // Device header
#include "delay.h"

/* 位带操作：直接读写某一个引脚(原来由sys.h提供，这里自带，去掉对sys.h的依赖) */
#define BITBAND(addr, bitnum) ((addr & 0xF0000000)+0x2000000+((addr &0xFFFFF)<<5)+(bitnum<<2))
#define MEM_ADDR(addr)  *((volatile unsigned long  *)(addr))
#define BIT_ADDR(addr, bitnum)   MEM_ADDR(BITBAND(addr, bitnum))
#define GPIOB_ODR_Addr    (GPIOB_BASE+12) //0x40010C0C
#define GPIOB_IDR_Addr    (GPIOB_BASE+8)  //0x40010C08
#define PBout(n)   BIT_ADDR(GPIOB_ODR_Addr,n)  //输出
#define PBin(n)    BIT_ADDR(GPIOB_IDR_Addr,n)  //输入

//如果移植程序时只要改一下地方就行了
#define MPU6050_IIC_GPIO                   GPIOB
#define MPU6050_IIC_SCL_Pin                GPIO_Pin_10	         //PB10
#define MPU6050_IIC_SDA_Pin                GPIO_Pin_11	         //PB11

#define	MPU6050_IIC_SCL                    PBout(10)
#define	MPU6050_IIC_SDA                    PBout(11)  
#define	MPU6050_IIC_SDA_IN                 PBin(11)              //读数据端口
#define MPU6050_IIC_delay_4us()            delay_us(4)


//MPU6050_IIC所有操作函数
void MPU6050_IIC_IO_Init(void);               //初始化MPU6050_IIC的IO口	
void MPU6050_IIC_SDA_IO_OUT(void);    
void MPU6050_IIC_SDA_IO_IN(void);
void MPU6050_IIC_Start(void);				          //发送MPU6050_IIC开始信号
void MPU6050_IIC_Stop(void);	  			        //发送MPU6050_IIC停止信号
void MPU6050_IIC_Send_Byte(u8 txd);			      //MPU6050_IIC发送一个字节
u8   MPU6050_IIC_Read_Byte(u8 ack);           //MPU6050_IIC读取一个字节
u8   MPU6050_IIC_Read_Ack(void); 				      //MPU6050_IIC等待ACK信号
void MPU6050_IIC_Send_Ack(u8 ack);					  //MPU6050_IIC发送ACK信号

#endif