#ifndef __WATCHDOG_H
#define __WATCHDOG_H

#include "stm32f10x.h"

void Watchdog_Init(void);
void Watchdog_Feed(void);
uint8_t Watchdog_WasResetByIWDG(void);//可以用它在 OLED 或诊断页里显示“上次是否由看门狗复位”

#endif
