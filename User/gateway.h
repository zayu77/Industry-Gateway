#ifndef __GATEWAY_H
#define __GATEWAY_H

#include "usart.h"
#include "modbus_master.h"

typedef struct
{
    u32 poll_count;// 总查询次数
    u32 success_count;// 通信成功次数
    u32 timeout_count;// 超时次数
    u32 crc_error_count;// CRC错误次数
    u32 frame_error_count;// 帧错误次数
    u32 exception_count;// 异常次数
    u32 retry_count;// 重试次数
    u32 consecutive_fail_count;// 连续失败次数
} GatewayStats;

typedef struct
{
    int current_tenths;// 当前原始温度值（单位：0.1℃）
    int filtered_tenths;// 滤波后的温度值（单位：0.1℃）
    int min_tenths;// 最小温度值（单位：0.1℃）
    int max_tenths;// 最大温度值（单位：0.1℃）
    u8 data_valid;// 数据有效性标志
    u8 online;// 在线状态标志
    u8 air_online;// 4G 在线状态标志
    u8 exception_code;// 从机异常代码
    GatewayStatus last_status;// 上次状态
} GatewayData;

void Gateway_Init(void);
void Gateway_Task(void);
u8 Gateway_IsHealthy(void);

#endif
