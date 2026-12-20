#include "stm32f10x.h"
#include "Comm.h"
#include <string.h>

#define BUF_SIZE        256

/* 收发都是环形缓冲区，中断里搬数据，主循环不会被串口卡住 */
typedef struct
{
	volatile uint16_t Head;
	volatile uint16_t Tail;
	char Buf[BUF_SIZE];
} RingBuffer_t;

static RingBuffer_t RxRing[2];
static volatile uint32_t RxCount[2];   // 累计收到的字节数（诊断用）
static char     LineBuf[2][BUF_SIZE];   // 行组装缓冲：一帧可能分几次中断/几轮循环才到齐
static uint16_t LineLen[2];             // 行组装缓冲里的字节数
static RingBuffer_t TxRing[2];
static USART_TypeDef *const Ports[2] = {USART1, USART2};

/* 配置一个串口：8位数据、1停止位、无校验 */
static void Comm_ConfigUSART(USART_TypeDef *USARTx, uint32_t BaudRate)
{
	USART_InitTypeDef USART_InitStructure;

	USART_InitStructure.USART_BaudRate = BaudRate;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
	USART_Init(USARTx, &USART_InitStructure);

	USART_ITConfig(USARTx, USART_IT_RXNE, ENABLE);      // 接收中断常开
	USART_Cmd(USARTx, ENABLE);
}

void Comm_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	NVIC_InitTypeDef NVIC_InitStructure;
	uint8_t i;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);

	/* PA9(USART1_TX) 复用推挽 */
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_9;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* PA10(USART1_RX)、PA3(USART2_RX) 上拉输入 */
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10 | GPIO_Pin_3;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	/* PA2(USART2_TX) 复用推挽 */
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	Comm_ConfigUSART(USART1, COMM_BAUD);
	Comm_ConfigUSART(USART2, COMM_BAUD);

	NVIC_InitStructure.NVIC_IRQChannel = USART1_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);

	NVIC_InitStructure.NVIC_IRQChannel = USART2_IRQn;
	NVIC_Init(&NVIC_InitStructure);

	for (i = 0; i < 2; i++)
	{
		RxRing[i].Head = 0; RxRing[i].Tail = 0; RxCount[i] = 0;
		TxRing[i].Head = 0; TxRing[i].Tail = 0; LineLen[i] = 0;
	}
}

/* 中断里把收到的字节放进接收缓冲 */
static void Comm_PushRx(uint8_t port, char c)
{
	uint16_t Next = (RxRing[port].Head + 1) % BUF_SIZE;

	RxCount[port]++;                                // 收到一个字节就 +1

	if (Next != RxRing[port].Tail)
	{
		RxRing[port].Buf[RxRing[port].Head] = c;
		RxRing[port].Head = Next;
	}
}

/* 两个串口共用的中断处理：接收 + 发送 */
static void Comm_Handler(uint8_t port)
{
	USART_TypeDef *USARTx = Ports[port];

	/* 收到一个字节 */
	if (USART_GetITStatus(USARTx, USART_IT_RXNE) == SET)
	{
		Comm_PushRx(port, (char)USART_ReceiveData(USARTx));
		USART_ClearITPendingBit(USARTx, USART_IT_RXNE);
	}

	/* 发送寄存器空：从发送缓冲取下一个字节 */
	if (USART_GetITStatus(USARTx, USART_IT_TXE) == SET)
	{
		if (TxRing[port].Tail != TxRing[port].Head)
		{
			USART_SendData(USARTx, (uint8_t)TxRing[port].Buf[TxRing[port].Tail]);
			TxRing[port].Tail = (TxRing[port].Tail + 1) % BUF_SIZE;
		}
		else
		{
			USART_ITConfig(USARTx, USART_IT_TXE, DISABLE);   // 发完了就关中断
		}
	}
}

void USART1_IRQHandler(void)
{
	Comm_Handler(COMM_BT);
}

void USART2_IRQHandler(void)
{
	Comm_Handler(COMM_GS);
}

/* 从接收缓冲取一行（以'\n'结尾），取到返回1。
 * 关键：一帧 12 字节在 9600 下要 12.5ms 才能收完，而本函数 10ms 才轮询一次，
 * 所以必须把"这一行还没收完的部分"存到 LineBuf 里，下次调用接着拼，
 * 否则半帧被丢掉，整条命令就再也解析不出来了（原来的 bug）。 */
uint8_t Comm_ReadLine(uint8_t port, char *buf, uint8_t size)
{
	while (RxRing[port].Tail != RxRing[port].Head)
	{
		char c = RxRing[port].Buf[RxRing[port].Tail];
		RxRing[port].Tail = (uint16_t)((RxRing[port].Tail + 1) % BUF_SIZE);

		if (c == '\r') continue;                 /* 行尾回车直接忽略 */

		if (c == '\n')
		{
			uint16_t len = LineLen[port];
			LineLen[port] = 0;
			if (len == 0) continue;              /* 空行 */
			if (len > (uint16_t)(size - 1)) len = (uint16_t)(size - 1);
			memcpy(buf, LineBuf[port], len);
			buf[len] = '\0';
			return 1;
		}

		if (LineLen[port] < (uint16_t)(BUF_SIZE - 1))
			LineBuf[port][LineLen[port]++] = c;
		else
			LineLen[port] = 0;                   /* 超长行整行丢弃 */
	}
	return 0;
}
/* 取该串口累计收到的字节数，用来判断蓝牙线路是否真的在来数据 */
uint32_t Comm_GetRxBytes(uint8_t port)
{
	return RxCount[port];
}

/* 发送字符串：只放进缓冲，中断里慢慢发，不阻塞主循环 */
void Comm_SendString(uint8_t port, const char *str)
{
	uint16_t head = TxRing[port].Head;
	uint16_t tail = TxRing[port].Tail;
	uint16_t used = (uint16_t)((head + BUF_SIZE - tail) % BUF_SIZE);
	uint16_t len = 0;
	const char *p = str;

	while (*p++ != '\0') len++;

	/* 放不下就整帧丢弃：只发半帧会让对端收到残缺的行，解析全乱 */
	if (len > (uint16_t)(BUF_SIZE - 1 - used)) return;

	while (*str != '\0')
	{
		TxRing[port].Buf[head] = *str++;
		head = (uint16_t)((head + 1) % BUF_SIZE);
	}
	TxRing[port].Head = head;

	USART_ITConfig(Ports[port], USART_IT_TXE, ENABLE);  // 启动发送中断
}
