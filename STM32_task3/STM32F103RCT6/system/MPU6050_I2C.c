#include "MPU6050_I2C.h"

/* SDA切换成推挽输出(写数据时用) */
static void MPU6050_IIC_SDA_Out(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;      //推挽输出 不拉
	GPIO_InitStructure.GPIO_Pin = MPU6050_IIC_SDA_Pin;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(MPU6050_IIC_GPIO, &GPIO_InitStructure);
}

/* SDA切换成上拉输入(读数据/读应答时用) */
static void MPU6050_IIC_SDA_In(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;         //输入 上拉
	GPIO_InitStructure.GPIO_Pin = MPU6050_IIC_SDA_Pin;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(MPU6050_IIC_GPIO, &GPIO_InitStructure);
}
 
void MPU6050_IIC_IO_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);          //开GPIOB时钟

	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;              //推挽输出 不拉 50m
	GPIO_InitStructure.GPIO_Pin = MPU6050_IIC_SCL_Pin | MPU6050_IIC_SDA_Pin;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(MPU6050_IIC_GPIO, &GPIO_InitStructure);
 
	MPU6050_IIC_SCL=1;
	MPU6050_IIC_SDA=1;
}

void MPU6050_IIC_SDA_IO_OUT(void)
{
	MPU6050_IIC_SDA_Out();                                        //推挽输出 不拉 50m
}

void MPU6050_IIC_SDA_IO_IN(void)
{
	MPU6050_IIC_SDA_In();                                         //输入 上拉 50m
}
//产生MPU6050_IIC起始信号
void MPU6050_IIC_Start(void)
{
	  MPU6050_IIC_SDA_IO_OUT();
		MPU6050_IIC_SDA=1;	  	  
		MPU6050_IIC_SCL=1;
		MPU6050_IIC_delay_4us();
		MPU6050_IIC_SDA=0; 
		MPU6050_IIC_delay_4us();
		MPU6050_IIC_SCL=0; 
}	  
//产生MPU6050_IIC停止信号
void MPU6050_IIC_Stop(void)
{
	  MPU6050_IIC_SDA_IO_OUT();
		MPU6050_IIC_SCL=0;
		MPU6050_IIC_SDA=0;   
		MPU6050_IIC_delay_4us();
		MPU6050_IIC_SCL=1; 
		MPU6050_IIC_delay_4us(); 
		MPU6050_IIC_SDA=1;   
		MPU6050_IIC_delay_4us();  					   	
	}
//等待应答信号到来
//返回值：1，接收应答失败
//        0，接收应答成功
u8 MPU6050_IIC_Read_Ack(void)
{
		u8 ucErrTime=0;
	  MPU6050_IIC_SDA_IO_IN();
		MPU6050_IIC_SDA=1;
	  MPU6050_IIC_delay_4us();	   
		MPU6050_IIC_SCL=1;
	  MPU6050_IIC_delay_4us();	 
		while(MPU6050_IIC_SDA_IN)
		{
			ucErrTime++;
			if(ucErrTime>250)
			{
				MPU6050_IIC_Stop();
				return 1;
			}
		}
		MPU6050_IIC_SCL=0; 	   
		return 0;  
} 
//发送ACK应答
void MPU6050_IIC_Send_Ack(u8 ack)
{
		MPU6050_IIC_SDA_IO_OUT();
		MPU6050_IIC_SCL=0;
		MPU6050_IIC_SDA=ack;
		MPU6050_IIC_delay_4us();
		MPU6050_IIC_SCL=1;
		MPU6050_IIC_delay_4us();
		MPU6050_IIC_SCL=0;
}				 				     
//MPU6050_IIC发送一个字节
//返回从机有无应答
//1，有应答
//0，无应答			  
void MPU6050_IIC_Send_Byte(u8 txd)
{                        
    u8 t;
	  MPU6050_IIC_SDA_IO_OUT();	
    MPU6050_IIC_SCL=0; 
    for(t=0;t<8;t++)
    {              
			if((txd&0x80)>>7)
				MPU6050_IIC_SDA=1;
			else
				MPU6050_IIC_SDA=0;
			txd<<=1; 	  
			MPU6050_IIC_delay_4us();    
			MPU6050_IIC_SCL=1;
			MPU6050_IIC_delay_4us(); 
			MPU6050_IIC_SCL=0;	
			MPU6050_IIC_delay_4us();
    }
    MPU6050_IIC_Read_Ack();		
} 	    
//读1个字节，ack=1时，发送ACK，ack=0，发送nACK   
u8 MPU6050_IIC_Read_Byte(u8 ack)
{
		unsigned char i,receive=0;
		MPU6050_IIC_SDA_IO_IN();
		for(i=0;i<8;i++ )
		{
			MPU6050_IIC_SCL=0; 
			MPU6050_IIC_delay_4us();
			MPU6050_IIC_SCL=1;
			receive<<=1;
			if(MPU6050_IIC_SDA_IN)receive++;   
			MPU6050_IIC_delay_4us(); 
		}					 
		MPU6050_IIC_SCL=0;    
		MPU6050_IIC_delay_4us();
		MPU6050_IIC_Send_Ack(ack);
		return receive;
}