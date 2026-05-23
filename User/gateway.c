#include "gateway.h"
#include "app_config.h"
#include "air780e.h"
#include "Delay.h"
#include "OLED.h"
#include <stdio.h>
#include <string.h>

static GatewayStats g_stats = {0};
static GatewayData g_data = {0, 0, 0, 0, 0, 0, 0, 0, GATEWAY_STATUS_TIMEOUT};
static uint32_t g_modbus_last_tick = 0;
static uint32_t g_oled_last_tick = 0;
static uint32_t g_cloud_last_tick = 0;

typedef enum
{
    MODBUS_SM_IDLE = 0,
    MODBUS_SM_SEND,
    MODBUS_SM_WAIT,
    MODBUS_SM_PARSE,
    MODBUS_SM_RETRY_DELAY
} ModbusSmState;

static ModbusSmState g_modbus_state = MODBUS_SM_IDLE;
static ModbusRequest g_modbus_req;
static u8 g_modbus_tx_frame[MODBUS_REQ_LEN];
static u8 g_modbus_rx_frame[MODBUS_RX_BUF_SIZE];
static u8 g_modbus_rx_len = 0;
static u8 g_modbus_attempt = 0;
static uint32_t g_modbus_state_tick = 0;

/* 清理 Modbus 接收区，开始一次新的主站查询。 */  //清理接收缓冲区
static void Gateway_ClearRx(void)
{
    u8 i;

    USART2_RxInterruptCmd(DISABLE);//一定要先关闭接收中断，避免在清理过程中被新的数据打断，导致状态不一致和数据混乱
    USART2_RX_CNT = 0;
    USART2_RX_FLAG = 0;
    for(i = 0; i < MODBUS_RX_BUF_SIZE; i++)
    {
        ((u8 *)USART2_RX_BUF)[i] = 0;
    }
    USART2_RxInterruptCmd(ENABLE);
}

//拷贝接收帧到本地缓冲区，并返回长度
static u8 Gateway_CopyRxFrame(u8 *buf, u8 buf_size)
{
    u8 rx_len;
    u8 i;

    USART2_RxInterruptCmd(DISABLE);
    rx_len = USART2_RX_CNT;
    if(rx_len > buf_size)
    {
        rx_len = buf_size;
    }

    for(i = 0; i < rx_len; i++)
    {
        buf[i] = USART2_RX_BUF[i];
    }
    USART2_RX_FLAG = 0;
    USART2_RxInterruptCmd(ENABLE);

    return rx_len;
}

//温度更新与滤波，同时更新在线状态和异常代码
static void Gateway_UpdateTemperature(u16 reg_value)
{
    int temp_tenths = (int)reg_value;

    g_data.current_tenths = temp_tenths;
    if(g_data.data_valid == 0)
    {
        g_data.filtered_tenths = temp_tenths;
        g_data.min_tenths = temp_tenths;
        g_data.max_tenths = temp_tenths;
    }
    else
    {
        /* 简单一阶滤波：旧值占 75%，新值占 25%。 */  //抑制传感器噪声和偶发尖峰，使显示温度和上报数据更加平滑稳定
        g_data.filtered_tenths = (g_data.filtered_tenths * 3 + temp_tenths) / 4;
        if(temp_tenths < g_data.min_tenths)
        {
            g_data.min_tenths = temp_tenths;
        }
        if(temp_tenths > g_data.max_tenths)
        {
            g_data.max_tenths = temp_tenths;
        }
    }

    g_data.data_valid = 1;
    g_data.online = 1;
    g_data.exception_code = 0;
}

//更新通信状态与统计数据
static void Gateway_UpdateStatus(GatewayStatus status)
{
    g_data.last_status = status;

    if(status == GATEWAY_STATUS_OK)
    {
        g_stats.success_count++;
        g_stats.consecutive_fail_count = 0;
        g_data.online = 1;//一次成功就应该立即回复通信状态为在线
    }
    else
    {
        g_stats.consecutive_fail_count++;
        if(g_stats.consecutive_fail_count >= 3)//连续失败3次才认为离线
        {
            g_data.online = 0;
        }

        switch(status)
        {
            case GATEWAY_STATUS_TIMEOUT:
                g_stats.timeout_count++;
                break;

            case GATEWAY_STATUS_CRC_ERR:
                g_stats.crc_error_count++;
                break;

            case GATEWAY_STATUS_FRAME_ERR:
                g_stats.frame_error_count++;
                break;

            case GATEWAY_STATUS_EXCEPTION:
                g_stats.exception_count++;
                break;

            default:
                break;
        }
    }
}

//负责构造一条符合 Modbus 协议规范的“读保持寄存器”请求帧，并准备好状态机进行发送
static void Gateway_ModbusStart(void)
{
    g_modbus_req.slave_addr = MODBUS_SLAVE_ADDR;
    g_modbus_req.function = MODBUS_FUNC_READ_HOLDING;
    g_modbus_req.reg_addr = TEMP_REG_ADDR;
    g_modbus_req.reg_count = TEMP_REG_COUNT;

    Modbus_BuildReadFrame(&g_modbus_req, g_modbus_tx_frame);
    g_modbus_attempt = 0;
    g_stats.poll_count++;
    g_modbus_state = MODBUS_SM_SEND;
}

static void Gateway_ModbusFinish(GatewayStatus status, u16 reg_value)
{
    if(status == GATEWAY_STATUS_OK)
    {
        Gateway_UpdateTemperature(reg_value);
    }

    Gateway_UpdateStatus(status);
    g_modbus_state = MODBUS_SM_IDLE;
}

/* Modbus 非阻塞状态机：发送后立即返回，后续靠 IDLE 中断和 tick 判断结果。 */
static void Gateway_ModbusTask(void)
{
    u16 reg_value = 0;
    GatewayStatus status;

    switch(g_modbus_state)
    {
        case MODBUS_SM_IDLE: //空闲等待
            if(Delay_IsElapsed(&g_modbus_last_tick, MODBUS_TASK_PERIOD_MS))
            {
                Gateway_ModbusStart();
            }
            break;

        case MODBUS_SM_SEND://发送请求帧
            Gateway_ClearRx();
            USART2_SendBuffer(g_modbus_tx_frame, MODBUS_REQ_LEN);
            g_modbus_state_tick = Delay_GetTick();
            g_modbus_state = MODBUS_SM_WAIT;
            break;

        case MODBUS_SM_WAIT://等待响应帧
            if(USART2_RX_FLAG != 0)
            {
                g_modbus_rx_len = Gateway_CopyRxFrame(g_modbus_rx_frame, MODBUS_RX_BUF_SIZE);
                g_modbus_state = MODBUS_SM_PARSE;
            }
            else if((uint32_t)(Delay_GetTick() - g_modbus_state_tick) >= POLL_TIMEOUT_MS)//判断是否超时
            {
                if(g_modbus_attempt < POLL_RETRY_MAX)
                {
                    g_modbus_attempt++;
                    g_stats.retry_count++;
                    g_modbus_state_tick = Delay_GetTick();
                    g_modbus_state = MODBUS_SM_RETRY_DELAY;//准备重试
                }
                else
                {
                    Gateway_ModbusFinish(GATEWAY_STATUS_TIMEOUT, 0);
                }
            }
            break;

        case MODBUS_SM_PARSE://解析应答帧
            status = Modbus_ParseTemperatureResponse(&g_modbus_req,
                                                     g_modbus_rx_frame,
                                                     g_modbus_rx_len,
                                                     &reg_value,
                                                     &g_data.exception_code);
            if((status != GATEWAY_STATUS_OK) && (g_modbus_attempt < POLL_RETRY_MAX))
            {
                g_modbus_attempt++;
                g_stats.retry_count++;
                g_modbus_state_tick = Delay_GetTick();
                g_modbus_state = MODBUS_SM_RETRY_DELAY;
            }
            else
            {
                Gateway_ModbusFinish(status, reg_value);
            }
            break;

        case MODBUS_SM_RETRY_DELAY:
            if((uint32_t)(Delay_GetTick() - g_modbus_state_tick) >= 50)//50ms的等待期
            {
                g_modbus_state = MODBUS_SM_SEND;
            }
            break;

        default:
            g_modbus_state = MODBUS_SM_IDLE;
            break;
    }
}

//状态文本转换
static const char *Gateway_StatusText(GatewayStatus status)
{
    switch(status)
    {
        case GATEWAY_STATUS_OK:
            return "OK";

        case GATEWAY_STATUS_TIMEOUT:
            return "TIMEOUT";

        case GATEWAY_STATUS_CRC_ERR:
            return "CRC ERR";

        case GATEWAY_STATUS_FRAME_ERR:
            return "FRAME ERR";

        case GATEWAY_STATUS_EXCEPTION:
            return "SLAVE EX";

        default:
            return "UNKNOWN";
    }
}
//温度格式化为字符串，单位：0.1℃ -> "xx.xC"
static void Gateway_FormatTemp(char *buf, int value_tenths)
{
    int integer_part = value_tenths / 10;
    int decimal_part = value_tenths % 10;

    if(decimal_part < 0)
    {
        decimal_part = -decimal_part;
    }

    sprintf(buf, "%d.%dC", integer_part, decimal_part);
}
//三个OLED显示页面
static void Gateway_DisplayProcessPage(void)
{
    char line[17];
    char temp_now[10];
    char temp_avg[10];

    OLED_ShowString(1, 1, "RTU Gateway");

    if(g_data.data_valid)
    {
        Gateway_FormatTemp(temp_now, g_data.current_tenths);
        Gateway_FormatTemp(temp_avg, g_data.filtered_tenths);

        sprintf(line, "Temp:%-8s", temp_now);//用当前温度构造显示的字符串
        OLED_ShowString(2, 1, "                "); 
        OLED_ShowString(2, 1, line);

        sprintf(line, "Avg :%-8s", temp_avg);//用平均温度构造显示的字符串
        OLED_ShowString(3, 1, "                ");
        OLED_ShowString(3, 1, line);
    }
    else
    {
        OLED_ShowString(2, 1, "Temp:---.-C     ");
        OLED_ShowString(3, 1, "Avg :---.-C     ");
    }

    if(g_data.last_status == GATEWAY_STATUS_OK)
    {
        OLED_ShowString(4, 1, g_data.online ? "COMM OK         " : "DEVICE OFFLINE  ");
    }
    else if(g_data.last_status == GATEWAY_STATUS_EXCEPTION)
    {
        sprintf(line, "EXC:%02d         ", g_data.exception_code);
        OLED_ShowString(4, 1, line);
    }
    else
    {
        sprintf(line, "%-16s", Gateway_StatusText(g_data.last_status));
        OLED_ShowString(4, 1, line);
    }
}

static void Gateway_DisplayDiagPage(void)
{
    char line[17];

    OLED_ShowString(1, 1, g_data.air_online ? "Gateway Diag 4G " : "Gateway Diag -- ");

    sprintf(line, "OK:%4lu RT:%3lu", g_stats.success_count % 10000UL, g_stats.retry_count % 1000UL);
    OLED_ShowString(2, 1, "                ");
    OLED_ShowString(2, 1, line);

    sprintf(line, "TO:%3lu C:%4lu", g_stats.timeout_count % 1000UL, g_stats.crc_error_count % 10000UL);
    OLED_ShowString(3, 1, "                ");
    OLED_ShowString(3, 1, line);

    sprintf(line, "EX:%3lu F:%4lu", g_stats.exception_count % 1000UL, g_stats.frame_error_count % 10000UL);
    OLED_ShowString(4, 1, "                ");
    OLED_ShowString(4, 1, line);
}

static void Gateway_DisplayExtPage(void)
{
    char line[17];
    char temp_min[10];
    char temp_max[10];

    OLED_ShowString(1, 1, "Edge Buffer     ");

    if(g_data.data_valid)
    {
        Gateway_FormatTemp(temp_min, g_data.min_tenths);
        Gateway_FormatTemp(temp_max, g_data.max_tenths);

        sprintf(line, "Min:%-9s", temp_min);
        OLED_ShowString(2, 1, "                ");
        OLED_ShowString(2, 1, line);

        sprintf(line, "Max:%-9s", temp_max);
        OLED_ShowString(3, 1, "                ");
        OLED_ShowString(3, 1, line);
    }
    else
    {
        OLED_ShowString(2, 1, "Min:---.-C      ");
        OLED_ShowString(3, 1, "Max:---.-C      ");
    }

    sprintf(line, "Poll:%5lu", g_stats.poll_count % 100000UL);
    OLED_ShowString(4, 1, "                ");
    OLED_ShowString(4, 1, line);
}

//显示调度器，每次调用显示不同页面
static void Gateway_RefreshDisplay(void)
{
    static u8 page = 0;

    if(page == 0)
    {
        Gateway_DisplayProcessPage();
    }
    else if(page == 1)
    {
        Gateway_DisplayDiagPage();
    }
    else
    {
        Gateway_DisplayExtPage();
    }

    page++;
    if(page >= 3)
    {
        page = 0;
    }
}
//云平台上报，返回是否成功
static u8 Gateway_ReportUplink(void)
{
    char tx[96];
    char msg[16];

    if(g_data.data_valid)
    {
        sprintf(msg, "%d.%d", g_data.current_tenths / 10, g_data.current_tenths % 10);
    }
    else
    {
        sprintf(msg, "NA");
    }

    sprintf(tx, "cmd=2&uid=%s&topic=%s&msg=%s\r\n", BEMFA_UID, BEMFA_TOPIC, msg);
    return Air780E_SendTextAsync(tx);
}

void Gateway_Init(void)
{
    Delay_Init();
    OLED_Init();
    USART2_Init(MODBUS_BAUD);
    USART3_Init(AIR_BAUD);

#if USART3_RX_SELFTEST
    Air780E_USART3RxSelfTest();
#endif

    OLED_ShowString(1, 1, "RTU Gateway");
    OLED_ShowString(2, 1, "Booting...      ");
    OLED_ShowString(3, 1, "Master->Slave   ");
    OLED_ShowString(4, 1, "4G Init...      ");

    Air780E_Init();
    g_data.air_online = 0;
    Delay_ms(1000);
    OLED_Clear();

    //将所有业务模块的“上次执行时刻”统一设置为当前系统时间，避免启动后立即执行所有模块导致的资源竞争和状态混乱
    //循序渐进,他们将在各自设定的周期到来时依次执行,而不是一启动就全都挤在一起执行
    g_modbus_last_tick = Delay_GetTick();
    g_oled_last_tick = g_modbus_last_tick;
    g_cloud_last_tick = g_modbus_last_tick;
    g_modbus_state_tick = g_modbus_last_tick;
}

void Gateway_Task(void)
{
    Gateway_ModbusTask();
    Air780E_Task();
    g_data.air_online = Air780E_IsOnline();

    if(Delay_IsElapsed(&g_oled_last_tick, OLED_TASK_PERIOD_MS))
    {
        Gateway_RefreshDisplay();
    }

    if(g_data.air_online)
    {
        if(Delay_IsElapsed(&g_cloud_last_tick, CLOUD_TASK_PERIOD_MS))
        {
            Gateway_ReportUplink();
        }
    }
}

u8 Gateway_IsHealthy(void)
{
    uint32_t modbus_elapsed;

    if(Air780E_IsHealthy() == 0)
    {
        return 0;
    }

    if(g_modbus_state != MODBUS_SM_IDLE)
    {
        modbus_elapsed = Delay_GetTick() - g_modbus_state_tick;
        if(modbus_elapsed > MODBUS_HEALTH_TIMEOUT_MS)
        {
            return 0;
        }
    }

    return 1;
}
