#include "stm32f10x.h"
#include "Delay.h"

static volatile uint32_t g_system_tick_ms = 0;

/* 初始化 SysTick 为 1ms 节拍，作为全局软件时间基准。 */
void Delay_Init(void)
{
    SystemCoreClockUpdate();
    SysTick_Config(SystemCoreClock / 1000);
}

/* SysTick 中断里调用，每 1ms 递增一次。 */
void Delay_TickInc(void)
{
    g_system_tick_ms++;
}

uint32_t Delay_GetTick(void)
{
    return g_system_tick_ms;
}

/* 非阻塞周期判断：到时间返回 1，并自动刷新 last_tick。 */
uint8_t Delay_IsElapsed(uint32_t *last_tick, uint32_t period_ms)
{
    uint32_t now = Delay_GetTick();

    if((uint32_t)(now - *last_tick) >= period_ms)
    {
        *last_tick = now;
        return 1;
    }

    return 0;
}

/* 兼容旧代码的短延时函数。注意：仍是忙等，只建议用于很短的硬件时序。 */
void Delay_us(uint32_t us)
{
    uint32_t start = SysTick->VAL;
    uint32_t ticks = (SystemCoreClock / 1000000) * us;
    uint32_t reload = SysTick->LOAD + 1;
    uint32_t elapsed = 0;
    uint32_t current;

    while(elapsed < ticks)
    {
        current = SysTick->VAL;
        if(start >= current)
        {
            elapsed += start - current;
        }
        else
        {
            elapsed += start + reload - current;
        }
        start = current;
    }
}

/* 兼容旧代码的毫秒延时。新业务流程优先使用 Delay_IsElapsed。 */
void Delay_ms(uint32_t ms)
{
    uint32_t start = Delay_GetTick();

    while((uint32_t)(Delay_GetTick() - start) < ms)
    {
    }
}
 
void Delay_s(uint32_t s)
{
    while(s--)
    {
        Delay_ms(1000);
    }
} 
