#ifndef __AIR780E_H
#define __AIR780E_H

#include "app_config.h"
#include "usart.h"

void Air780E_Init(void);
void Air780E_Task(void);
u8 Air780E_IsOnline(void);
u8 Air780E_IsHealthy(void);
u8 Air780E_SendTextAsync(const char *text);

#if USART3_RX_SELFTEST
void Air780E_USART3RxSelfTest(void);
#endif

#endif
