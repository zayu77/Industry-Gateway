#ifndef __USART_H
#define __USART_H
#include "stm32f10x.h"

#include <stdint.h>  // 使用标准整数类型

// 类型重定义
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;

#define USART2_RX_BUF_SIZE 100
//volatile 告诉编译器该变量可能在中断服务程序（ISR）中被修改，因此编译器不会对其进行优化，确保每次访问该变量时都从内存中读取最新的值。
extern volatile u8  USART2_RX_BUF[USART2_RX_BUF_SIZE];
extern volatile u8 USART2_RX_CNT;//当前接收缓冲区内已存储的字节数
#define USART3_RX_BUF_SIZE 200
extern volatile u8 USART3_RX_BUF[USART3_RX_BUF_SIZE];
extern volatile u8 USART3_RX_CNT;

extern volatile u8  USART2_RX_FLAG;   // 收到完整一帧

void USART2_Init(u32 baud);
void USART3_Init(u32 baud);
void USART2_SendByte(u8 ch);
void USART3_SendByte(u8 ch);
void USART2_SendBuffer(const u8 *buf, u16 len);
void USART3_SendBuffer(const u8 *buf, u16 len);
void USART2_SendString(const char *str);
void USART3_SendString(const char *str);
void USART2_RxInterruptCmd(FunctionalState NewState);
void USART3_RxInterruptCmd(FunctionalState NewState);
    
#endif
