#include "delay.h"

static uint32_t fac_us;   // 每微秒需要多少个SysTick计数（72MHz时=72）

// 初始化SysTick：时钟源 = HCLK（72MHz），不开启中断
void delay_init(void)
{
    SysTick_CLKSourceConfig(SysTick_CLKSource_HCLK); 
    fac_us = SystemCoreClock / 1000000;   // 72000000 / 1000000 = 72
}

// 微秒精准延时（最多 0xFFFFFF /72 ≈233ms，单次不要传太大）
void delay_us(uint32_t us)
{
    uint32_t temp;
    SysTick->LOAD = us * fac_us;       // 装载计数值
    SysTick->VAL  = 0x00;              // 清空当前计数器
    SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk; // 开始计数

    do
    {
        temp = SysTick->CTRL;
    }
    // 等待：计数到0(COUNTFLAG=1) 并且 定时器仍开启
    while( (temp & 0x01) && !(temp & (1<<16)) );

    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk; // 关闭定时器
    SysTick->VAL  = 0x00;                      // 清空值
}

// 毫秒延时：多次调用us延时实现
void delay_ms(uint32_t ms)
{
    while(ms--)
    {
        delay_us(1000);
    }
}