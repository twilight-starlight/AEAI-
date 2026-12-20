#include "stm32f10x.h"
#include "OLED.h"
#include "OLED_Font.h"

/*
 * 屏幕缓存：8页 × 128列，每个bit对应屏幕上的一个像素
 * bit=1 点亮，bit=0 熄灭。画点/画线/显示字符都先改这块缓存，
 * 调用OLED_Update()后才整屏写到OLED上。
 */
uint8_t OLED_DisplayBuf[8][128];

/* ============================================================
 * 引脚配置：使用板子顶部标着 "OLED/TFT GND 3V3 SCL SDA RES DC CS BLK"
 * 的那排接口。4 针 OLED 只接 GND、3V3、SCL、SDA 四根，
 * RES/DC/CS/BLK 是给 SPI 屏用的，4 针 I2C 屏不用接。
 * 若万用表量出 SCL/SDA 不是 PB8/PB9，只改下面 5 行即可。
 * ============================================================ */
#define OLED_SCL_PORT		GPIOB
#define OLED_SCL_PIN		GPIO_Pin_4
#define OLED_SDA_PORT		GPIOB
#define OLED_SDA_PIN		GPIO_Pin_5
#define OLED_GPIO_CLK		RCC_APB2Periph_GPIOB

/* 引脚电平操作（软件I2C，开漏输出，模块内部已有上拉） */
#define OLED_W_SCL(x)		GPIO_WriteBit(OLED_SCL_PORT, OLED_SCL_PIN, (BitAction)(x))
#define OLED_W_SDA(x)		GPIO_WriteBit(OLED_SDA_PORT, OLED_SDA_PIN, (BitAction)(x))

/*引脚初始化*/
void OLED_I2C_Init(void)
{
    RCC_APB2PeriphClockCmd(OLED_GPIO_CLK | RCC_APB2Periph_AFIO, ENABLE);

	/* PB4 是 JTAG 的 NJTRST 引脚，当普通IO用必须先关闭 JTAG（SWD 下载口 PA13/PA14 保留） */
	GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable, ENABLE);
	
	GPIO_InitTypeDef GPIO_InitStructure;
 	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_OD;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_InitStructure.GPIO_Pin = OLED_SCL_PIN;
 	GPIO_Init(OLED_SCL_PORT, &GPIO_InitStructure);
	GPIO_InitStructure.GPIO_Pin = OLED_SDA_PIN;
 	GPIO_Init(OLED_SDA_PORT, &GPIO_InitStructure);
	
	OLED_W_SCL(1);
	OLED_W_SDA(1);
}

/**
  * @brief  I2C开始
  * @param  无
  * @retval 无
  */
void OLED_I2C_Start(void)
{
	OLED_W_SDA(1);
	OLED_W_SCL(1);
	OLED_W_SDA(0);
	OLED_W_SCL(0);
}

/**
  * @brief  I2C停止
  * @param  无
  * @retval 无
  */
void OLED_I2C_Stop(void)
{
	OLED_W_SDA(0);
	OLED_W_SCL(1);
	OLED_W_SDA(1);
}

/**
  * @brief  I2C发送一个字节
  * @param  Byte 要发送的一个字节
  * @retval 无
  */
void OLED_I2C_SendByte(uint8_t Byte)
{
	uint8_t i;
	for (i = 0; i < 8; i++)
	{
		OLED_W_SDA(!!(Byte & (0x80 >> i)));
		OLED_W_SCL(1);
		OLED_W_SCL(0);
	}
	OLED_W_SCL(1);	//额外的一个时钟，不处理应答信号
	OLED_W_SCL(0);
}

/**
  * @brief  OLED写命令
  * @param  Command 要写入的命令
  * @retval 无
  */
void OLED_WriteCommand(uint8_t Command)
{
	OLED_I2C_Start();
	OLED_I2C_SendByte(0x78);		//从机地址
	OLED_I2C_SendByte(0x00);		//写命令
	OLED_I2C_SendByte(Command); 
	OLED_I2C_Stop();
}

/**
  * @brief  OLED写数据
  * @param  Data 要写入的数据
  * @retval 无
  */
void OLED_WriteData(uint8_t Data)
{
	OLED_I2C_Start();
	OLED_I2C_SendByte(0x78);		//从机地址
	OLED_I2C_SendByte(0x40);		//写数据
	OLED_I2C_SendByte(Data);
	OLED_I2C_Stop();
}

/**
  * @brief  OLED设置光标位置
  * @param  Y 以左上角为原点，向下方向的坐标，范围：0~7
  * @param  X 以左上角为原点，向右方向的坐标，范围：0~127
  * @retval 无
  */
void OLED_SetCursor(uint8_t Y, uint8_t X)
{
	OLED_WriteCommand(0xB0 | Y);					//设置Y位置
	OLED_WriteCommand(0x10 | ((X & 0xF0) >> 4));	//设置X位置高4位
	OLED_WriteCommand(0x00 | (X & 0x0F));			//设置X位置低4位
}

/**
  * @brief  OLED清屏
  * @param  无
  * @retval 无
  */
void OLED_Clear(void)
{
	uint8_t i, j;
	for (j = 0; j < 8; j++)
	{
		for (i = 0; i < 128; i++)
		{
			OLED_DisplayBuf[j][i] = 0x00;		//缓存全部清0
		}
	}
	OLED_Update();								//清完立刻刷新到屏幕
}

/**
  * @brief  OLED刷新屏幕（把缓存里的内容整屏写到OLED）
  * @param  无
  * @retval 无
  * @note   画点、画线、显示字符都只是改缓存，必须调用本函数才会真正显示
  */
void OLED_Update(void)
{
	uint8_t i, j;
	for (j = 0; j < 8; j++)						//一页一页地写
	{
		OLED_SetCursor(j, 0);					//光标定位到第j页的第0列
		for (i = 0; i < 128; i++)
		{
			OLED_WriteData(OLED_DisplayBuf[j][i]);	//把这一页的128个字节发出去
		}
	}
}

/**
  * @brief  OLED画点
  * @param  X 横坐标，范围：0~127（左上角为原点，向右为正）
  * @param  Y 纵坐标，范围：0~63（向下为正）
  * @param  Color 1=点亮，0=熄灭
  * @retval 无
  * @note   只是修改缓存，调用OLED_Update后才显示
  */
void OLED_DrawPoint(uint8_t X, uint8_t Y, uint8_t Color)
{
	uint8_t Page, Bit;

	if (X > 127 || Y > 63)  return;			//超出屏幕范围直接忽略

	Page = Y / 8;							//纵坐标属于第几页(每页8个点)
	Bit  = Y % 8;							//在这一页里的第几位

	if (Color)
	{
		OLED_DisplayBuf[Page][X] |=  (uint8_t)(0x01 << Bit);	//对应位置1(点亮)
	}
	else
	{
		OLED_DisplayBuf[Page][X] &= (uint8_t)~(0x01 << Bit);	//对应位清0(熄灭)
	}
}

/**
  * @brief  OLED画线（Bresenham算法，任意方向都支持）
  * @param  X1 起点横坐标，范围：0~127
  * @param  Y1 起点纵坐标，范围：0~63
  * @param  X2 终点横坐标，范围：0~127
  * @param  Y2 终点纵坐标，范围：0~63
  * @param  Color 1=点亮，0=熄灭
  * @retval 无
  * @note   只是修改缓存，调用OLED_Update后才显示
  */
void OLED_DrawLine(uint8_t X1, uint8_t Y1, uint8_t X2, uint8_t Y2, uint8_t Color)
{
	int16_t x = X1, y = Y1;							//当前点坐标
	int16_t dx = (X2 > X1) ? (X2 - X1) : (X1 - X2);	//横坐标差值的绝对值
	int16_t dy = (Y2 > Y1) ? (Y2 - Y1) : (Y1 - Y2);	//纵坐标差值的绝对值
	int16_t sx = (X1 < X2) ? 1 : -1;				//横坐标的步进方向
	int16_t sy = (Y1 < Y2) ? 1 : -1;				//纵坐标的步进方向
	int16_t err = dx - dy;							//误差项
	int16_t e2;

	while (1)
	{
		OLED_DrawPoint((uint8_t)x, (uint8_t)y, Color);	//画当前点

		if (x == X2 && y == Y2)  break;					//到达终点，结束

		e2 = err * 2;									//下面两句是Bresenham的误差修正
		if (e2 > -dy) { err -= dy; x += sx; }
		if (e2 <  dx) { err += dx; y += sy; }
	}
}

/**
  * @brief  OLED显示一个字符
  * @param  Line 行位置，范围：1~4
  * @param  Column 列位置，范围：1~16
  * @param  Char 要显示的一个字符，范围：ASCII可见字符
  * @retval 无
  * @note   只是修改缓存，调用OLED_Update后才显示
  */
void OLED_ShowChar(uint8_t Line, uint8_t Column, char Char)
{
	uint8_t i;
	uint8_t Page, Col;

	if (Line < 1 || Line > 4 || Column < 1 || Column > 16)  return;	//超出屏幕范围直接忽略

	Page = (Line - 1) * 2;			//一个字符占上下两页
	Col  = (Column - 1) * 8;		//一个字符占8列

	for (i = 0; i < 8; i++)
	{
		OLED_DisplayBuf[Page][Col + i]     = OLED_F8x16[Char - ' '][i];		//上半部分
		OLED_DisplayBuf[Page + 1][Col + i] = OLED_F8x16[Char - ' '][i + 8];	//下半部分
	}
}

/**
  * @brief  OLED显示字符串
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  String 要显示的字符串，范围：ASCII可见字符
  * @retval 无
  */
void OLED_ShowString(uint8_t Line, uint8_t Column, char *String)
{
	uint8_t i;
	for (i = 0; String[i] != '\0'; i++)
	{
		OLED_ShowChar(Line, Column + i, String[i]);
	}
}

/**
  * @brief  OLED次方函数
  * @retval 返回值等于X的Y次方
  */
uint32_t OLED_Pow(uint32_t X, uint32_t Y)
{
	uint32_t Result = 1;
	while (Y--)
	{
		Result *= X;
	}
	return Result;
}

/**
  * @brief  OLED显示数字（十进制，正数）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：0~4294967295
  * @param  Length 要显示数字的长度，范围：1~10
  * @retval 无
  */
void OLED_ShowNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
	uint8_t i;
	for (i = 0; i < Length; i++)							
	{
		OLED_ShowChar(Line, Column + i, Number / OLED_Pow(10, Length - i - 1) % 10 + '0');
	}
}

/**
  * @brief  OLED显示数字（十进制，带符号数）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：-2147483648~2147483647
  * @param  Length 要显示数字的长度，范围：1~10
  * @retval 无
  */
void OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length)
{
	uint8_t i;
	uint32_t Number1;
	if (Number >= 0)
	{
		OLED_ShowChar(Line, Column, '+');
		Number1 = Number;
	}
	else
	{
		OLED_ShowChar(Line, Column, '-');
		Number1 = -Number;
	}
	for (i = 0; i < Length; i++)							
	{
		OLED_ShowChar(Line, Column + i + 1, Number1 / OLED_Pow(10, Length - i - 1) % 10 + '0');
	}
}

/**
  * @brief  OLED显示数字（十六进制，正数）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：0~0xFFFFFFFF
  * @param  Length 要显示数字的长度，范围：1~8
  * @retval 无
  */
void OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
	uint8_t i, SingleNumber;
	for (i = 0; i < Length; i++)							
	{
		SingleNumber = Number / OLED_Pow(16, Length - i - 1) % 16;
		if (SingleNumber < 10)
		{
			OLED_ShowChar(Line, Column + i, SingleNumber + '0');
		}
		else
		{
			OLED_ShowChar(Line, Column + i, SingleNumber - 10 + 'A');
		}
	}
}

/**
  * @brief  OLED显示数字（二进制，正数）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，范围：0~1111 1111 1111 1111
  * @param  Length 要显示数字的长度，范围：1~16
  * @retval 无
  */
void OLED_ShowBinNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length)
{
	uint8_t i;
	for (i = 0; i < Length; i++)							
	{
		OLED_ShowChar(Line, Column + i, Number / OLED_Pow(2, Length - i - 1) % 2 + '0');
	}
}

/**
  * @brief  OLED初始化
  * @param  无
  * @retval 无
  */
void OLED_Init(void)
{
	uint32_t i, j;
	
	for (i = 0; i < 1000; i++)			//上电延时
	{
		for (j = 0; j < 1000; j++);
	}
	
	OLED_I2C_Init();			//端口初始化
	
	OLED_WriteCommand(0xAE);	//关闭显示
	
	OLED_WriteCommand(0xD5);	//设置显示时钟分频比/振荡器频率
	OLED_WriteCommand(0x80);
	
	OLED_WriteCommand(0xA8);	//设置多路复用率
	OLED_WriteCommand(0x3F);
	
	OLED_WriteCommand(0xD3);	//设置显示偏移
	OLED_WriteCommand(0x00);
	
	OLED_WriteCommand(0x40);	//设置显示开始行
	
	OLED_WriteCommand(0xA1);	//设置左右方向，0xA1正常 0xA0左右反置
	
	OLED_WriteCommand(0xC8);	//设置上下方向，0xC8正常 0xC0上下反置

	OLED_WriteCommand(0xDA);	//设置COM引脚硬件配置
	OLED_WriteCommand(0x12);
	
	OLED_WriteCommand(0x81);	//设置对比度控制
	OLED_WriteCommand(0xCF);

	OLED_WriteCommand(0xD9);	//设置预充电周期
	OLED_WriteCommand(0xF1);

	OLED_WriteCommand(0xDB);	//设置VCOMH取消选择级别
	OLED_WriteCommand(0x30);

	OLED_WriteCommand(0xA4);	//设置整个显示打开/关闭

	OLED_WriteCommand(0xA6);	//设置正常/倒转显示

	OLED_WriteCommand(0x8D);	//设置充电泵
	OLED_WriteCommand(0x14);

	OLED_WriteCommand(0xAF);	//开启显示
		
	OLED_Clear();				//OLED清屏
}

/**
  * @brief  OLED显示浮点数（带符号，整数部分自动去掉前导零）
  * @param  Line 起始行位置，范围：1~4
  * @param  Column 起始列位置，范围：1~16
  * @param  Number 要显示的数字，负数自动显示负号
  * @param  IntLength 整数部分最大位数，范围：1~9
  * @param  DecLength 小数部分位数，范围：0~6
  * @retval 无
  */
void OLED_ShowFloat(uint8_t Line, uint8_t Column, float Number, uint8_t IntLength, uint8_t DecLength)
{
	char Buf[24];
	uint8_t i, n = 0, started = 0, digit;
	uint32_t IntPart, DecPart, Div, Pow = 1;
	float Round = 0.5f;

	for (i = 0; i < DecLength; i++)
	{
		Pow *= 10;
		Round /= 10.0f;
	}

	if (Number < 0)
	{
		Buf[n++] = '-';
		Number = -Number;
	}
	else
	{
		Buf[n++] = '+';
	}

	Number += Round;                                  //四舍五入
	IntPart = (uint32_t)Number;
	DecPart = (uint32_t)((Number - (float)IntPart) * (float)Pow);

	Div = OLED_Pow(10, IntLength - 1);
	for (i = 0; i < IntLength; i++)
	{
		digit = (uint8_t)(IntPart / Div % 10);
		if (digit != 0 || started || i == IntLength - 1)
		{
			Buf[n++] = (char)(digit + '0');
			started = 1;
		}
		Div /= 10;
	}

	if (DecLength > 0)
	{
		Buf[n++] = '.';
		Div = OLED_Pow(10, DecLength - 1);
		for (i = 0; i < DecLength; i++)
		{
			Buf[n++] = (char)(DecPart / Div % 10 + '0');
			Div /= 10;
		}
	}
	Buf[n] = '\0';

	/*先用空格填满整个显示区，避免上一次的长数字留下残影*/
	for (i = 0; i < 1 + IntLength + (DecLength > 0 ? DecLength + 1 : 0); i++)
	{
		OLED_ShowChar(Line, Column + i, ' ');
	}

	OLED_ShowString(Line, Column, Buf);
}