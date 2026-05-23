#include "watchdog.h"

static uint8_t g_was_iwdg_reset = 0;

/*
 * 独立看门狗 IWDG 使用片内 LSI 时钟，程序跑飞或主循环卡死时会自动复位。
 * 当前配置：LSI 约 40kHz，256 分频，重装载 4095，超时约 26 秒。
 * 这个时间要长于 4G 联网/TCP 等待窗口，避免正常网络等待被误复位。
 */
void Watchdog_Init(void)
{
    g_was_iwdg_reset = (RCC_GetFlagStatus(RCC_FLAG_IWDGRST) != RESET) ? 1 : 0;
    RCC_ClearFlag();

    IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);
    IWDG_SetPrescaler(IWDG_Prescaler_256);
    IWDG_SetReload(4095);
    IWDG_ReloadCounter();
    IWDG_Enable();
}

void Watchdog_Feed(void)
{
    IWDG_ReloadCounter();
}

uint8_t Watchdog_WasResetByIWDG(void)
{
    return g_was_iwdg_reset;
}
