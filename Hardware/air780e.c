#include "air780e.h"
#include "Delay.h"
#include "OLED.h"
#include <stdio.h>
#include <string.h>

typedef enum
{
    AIR_STATE_POWER_WAIT = 0,
    AIR_STATE_AT,
    AIR_STATE_ECHO_OFF,
    AIR_STATE_SIM,
    AIR_STATE_CSQ,
    AIR_STATE_REG,
    AIR_STATE_CGATT,
    AIR_STATE_CIPSHUT,
    AIR_STATE_CIPMUX,
    AIR_STATE_CIPQSEND,
    AIR_STATE_CSTT,
    AIR_STATE_CIICR,
    AIR_STATE_CIFSR,
    AIR_STATE_TCP,
    AIR_STATE_READY,
    AIR_STATE_SEND_PROMPT,
    AIR_STATE_SEND_RESULT,
    AIR_STATE_ERROR
} AirState;

static AirState g_air_state = AIR_STATE_POWER_WAIT;
static uint32_t g_air_state_tick = 0;
static u8 g_air_online = 0;
static u8 g_air_retry = 0;
static u8 g_air_send_pending = 0;
static u8 g_air_fast_retry = 0;
static char g_air_send_buf[128];

static u8 Air780E_Elapsed(uint32_t period_ms)//检查当前状态是否已经超过 period_ms 毫秒，适用于各种状态的超时判断
{
    return ((uint32_t)(Delay_GetTick() - g_air_state_tick) >= period_ms);
}

/* 每次进入新状态都刷新时间戳，用于后续超时判断。 */
static void Air780E_SetState(AirState state)
{
    g_air_state = state;
    g_air_state_tick = Delay_GetTick();
}

/* 清空 USART3 接收缓冲区，并清掉可能残留的串口错误标志。 */
static void Air780E_ClearRx(void)
{
    volatile u16 tmp;

    USART3_RxInterruptCmd(DISABLE);
    USART3_RX_CNT = 0;
    memset((void *)USART3_RX_BUF, 0, USART3_RX_BUF_SIZE);

    while((USART_GetFlagStatus(USART3, USART_FLAG_RXNE) != RESET) ||
          (USART_GetFlagStatus(USART3, USART_FLAG_ORE) != RESET) ||
          (USART_GetFlagStatus(USART3, USART_FLAG_FE) != RESET) ||
          (USART_GetFlagStatus(USART3, USART_FLAG_NE) != RESET) ||
          (USART_GetFlagStatus(USART3, USART_FLAG_PE) != RESET))
    {
        tmp = USART3->SR;
        tmp = USART3->DR;
        (void)tmp;
    }

    USART3_RxInterruptCmd(ENABLE);
}

//清理可能堆积的错误
static void Air780E_PollError(void)
{
    volatile u16 tmp;

    if((USART_GetFlagStatus(USART3, USART_FLAG_ORE) != RESET) ||
       (USART_GetFlagStatus(USART3, USART_FLAG_FE) != RESET) ||
       (USART_GetFlagStatus(USART3, USART_FLAG_NE) != RESET) ||
       (USART_GetFlagStatus(USART3, USART_FLAG_PE) != RESET))
    {
        tmp = USART3->SR;
        tmp = USART3->DR;
        (void)tmp;
    }
}

//检测有无关键词
static u8 Air780E_Has(const char *keyword)
{
    Air780E_PollError();
    return (strstr((const char *)USART3_RX_BUF, keyword) != 0);
}

//发送AT命令
static void Air780E_SendCmd(const char *cmd)
{
    Air780E_ClearRx();
    USART3_SendString(cmd);
    USART3_SendString("\r\n");
    g_air_state_tick = Delay_GetTick();
}

static void Air780E_StartConnect(void)
{
    g_air_online = 0;//模块上线状态重置
    g_air_retry = 0;//重试计数器重置
    g_air_send_pending = 0;//发送状态重置
    g_air_fast_retry = 0;//快速重试标志重置
    OLED_ShowString(4, 1, "4G Init...      ");
    Air780E_SetState(AIR_STATE_POWER_WAIT);//上电等待状态
}

void Air780E_Init(void)
{
    USART3_Init(AIR_BAUD);
    Air780E_StartConnect();
}

u8 Air780E_IsOnline(void)
{
    return g_air_online;
}

u8 Air780E_IsHealthy(void)
{
    uint32_t elapsed = Delay_GetTick() - g_air_state_tick;

    switch(g_air_state)
    {
        case AIR_STATE_POWER_WAIT:
            return (elapsed <= (3000 + AIR_HEALTH_MARGIN_MS));

        case AIR_STATE_AT:
            return (elapsed <= (AIR_CMD_TIMEOUT_MS + AIR_HEALTH_MARGIN_MS));

        case AIR_STATE_SIM:
        case AIR_STATE_REG:
        case AIR_STATE_CGATT:
        case AIR_STATE_CIPSHUT:
        case AIR_STATE_CIICR:
        case AIR_STATE_CIFSR:
        case AIR_STATE_TCP:
        case AIR_STATE_SEND_RESULT:
            return (elapsed <= (AIR_NET_TIMEOUT_MS + AIR_HEALTH_MARGIN_MS));

        case AIR_STATE_ECHO_OFF:
        case AIR_STATE_CSQ:
        case AIR_STATE_CIPMUX:
        case AIR_STATE_CIPQSEND:
        case AIR_STATE_CSTT:
        case AIR_STATE_SEND_PROMPT:
            return (elapsed <= (AIR_CMD_TIMEOUT_MS + AIR_HEALTH_MARGIN_MS));

        case AIR_STATE_READY:
        case AIR_STATE_ERROR:
            return 1;

        default:
            return 0;
    }
}

/* 只负责投递上传请求，不在这里等待模组发送完成。 */
u8 Air780E_SendTextAsync(const char *text)
{
    if((g_air_online == 0) || (g_air_state != AIR_STATE_READY) || g_air_send_pending)
    {
        return 0;
    }

    strncpy(g_air_send_buf, text, sizeof(g_air_send_buf) - 1);
    g_air_send_buf[sizeof(g_air_send_buf) - 1] = '\0';
    g_air_send_pending = 1;
    return 1;
}

void Air780E_Task(void)
{
    char cmd[96];

    switch(g_air_state)
    {
        case AIR_STATE_POWER_WAIT://上电等待
            if(Air780E_Elapsed(3000))
            {
                OLED_ShowString(4, 1, "4G AT...        ");
                Air780E_SendCmd("AT");
                Air780E_SetState(AIR_STATE_AT);
            }
            break;

        case AIR_STATE_AT://基础 AT 测试
            if(Air780E_Has("OK"))
            {
                Air780E_SendCmd("ATE0");
                Air780E_SetState(AIR_STATE_ECHO_OFF);
            }
            else if(Air780E_Elapsed(AIR_CMD_TIMEOUT_MS))
            {
                g_air_retry++;
                if(g_air_retry < 5)
                {
                    Air780E_SendCmd("AT");
                }
                else
                {
                    Air780E_SetState(AIR_STATE_ERROR);
                }
            }
            break;

        case AIR_STATE_ECHO_OFF://回显关闭,但其实不影响后续功能
            if(Air780E_Has("OK") || Air780E_Elapsed(AIR_CMD_TIMEOUT_MS))
            {
                OLED_ShowString(4, 1, "4G SIM...       ");
                Air780E_SendCmd("AT+CPIN?");
                Air780E_SetState(AIR_STATE_SIM);
            }
            break;

        case AIR_STATE_SIM://检查 SIM 卡
            if(Air780E_Has("READY"))
            {
                OLED_ShowString(4, 1, "4G CSQ...       ");
                Air780E_SendCmd("AT+CSQ");
                Air780E_SetState(AIR_STATE_CSQ);
            }
            else if(Air780E_Elapsed(AIR_NET_TIMEOUT_MS))
            {
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_CSQ://检查信号质量
            if(Air780E_Has("OK") || Air780E_Elapsed(AIR_CMD_TIMEOUT_MS))
            {
                OLED_ShowString(4, 1, "4G REG...       ");
                Air780E_SendCmd("AT+CREG?");
                Air780E_SetState(AIR_STATE_REG);
            }
            break;

        case AIR_STATE_REG://检查注册状态
            if(Air780E_Has(",1") || Air780E_Has(",5"))
            {
                Air780E_SendCmd("AT+CGATT?");
                Air780E_SetState(AIR_STATE_CGATT);
            }
            else if(Air780E_Elapsed(AIR_NET_TIMEOUT_MS))
            {
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_CGATT://检查 GPRS 附着状态
            if(Air780E_Has("+CGATT: 1") || Air780E_Has("+CGATT:1"))
            {
                OLED_ShowString(4, 1, "4G PDP...       ");
                Air780E_SendCmd("AT+CIPSHUT");
                Air780E_SetState(AIR_STATE_CIPSHUT);
            }
            else if(Air780E_Elapsed(AIR_NET_TIMEOUT_MS))
            {
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_CIPSHUT://关闭旧 PDP 场景
            if(Air780E_Has("SHUT OK") || Air780E_Elapsed(AIR_NET_TIMEOUT_MS))
            {
                Air780E_SendCmd("AT+CIPMUX=0");
                Air780E_SetState(AIR_STATE_CIPMUX);
            }
            break;

        case AIR_STATE_CIPMUX://设置单连接模式
            if(Air780E_Has("OK"))
            {
                Air780E_SendCmd("AT+CIPQSEND=1");
                Air780E_SetState(AIR_STATE_CIPQSEND);
            }
            else if(Air780E_Elapsed(AIR_CMD_TIMEOUT_MS))
            {
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_CIPQSEND://设置快速发送模式
            if(Air780E_Has("OK") || Air780E_Elapsed(AIR_CMD_TIMEOUT_MS))
            {
                sprintf(cmd, "AT+CSTT=\"%s\"", AIR_APN);
                Air780E_SendCmd(cmd);
                Air780E_SetState(AIR_STATE_CSTT);
            }
            break;

        case AIR_STATE_CSTT://接下来三个是 PDP 激活   
            if(Air780E_Has("OK"))
            {
                Air780E_SendCmd("AT+CIICR");
                Air780E_SetState(AIR_STATE_CIICR);
            }
            else if(Air780E_Elapsed(AIR_CMD_TIMEOUT_MS))
            {
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_CIICR:
            if(Air780E_Has("OK"))
            {
                Air780E_SendCmd("AT+CIFSR");
                Air780E_SetState(AIR_STATE_CIFSR);
            }
            else if(Air780E_Elapsed(AIR_NET_TIMEOUT_MS))
            {
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_CIFSR:
            if(Air780E_Has("."))
            {
                OLED_ShowString(4, 1, "4G TCP...       ");
                sprintf(cmd, "AT+CIPSTART=TCP,%s,%s", BEMFA_HOST, BEMFA_PORT);
                Air780E_SendCmd(cmd);
                Air780E_SetState(AIR_STATE_TCP);
            }
            else if(Air780E_Elapsed(AIR_NET_TIMEOUT_MS))
            {
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_TCP://建立 TCP 连接
            if(Air780E_Has("CONNECT OK") || Air780E_Has("ALREADY CONNECT"))
            {
                g_air_online = 1;
                OLED_ShowString(4, 1, "4G OK           ");
                Air780E_SetState(AIR_STATE_READY);
            }
            else if(Air780E_Elapsed(AIR_NET_TIMEOUT_MS))
            {
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_READY://在线待命/触发发送
            if(Air780E_Has("CLOSED"))
            {
                g_air_fast_retry = 1;
                Air780E_SetState(AIR_STATE_ERROR);
                break;
            }
            if(g_air_send_pending)//有数据待发送
            {
                sprintf(cmd, "AT+CIPSEND=%u", (unsigned int)strlen(g_air_send_buf));
                Air780E_SendCmd(cmd);//告诉4G模块我要发多大的数据
                Air780E_SetState(AIR_STATE_SEND_PROMPT);
            }
            break;

        case AIR_STATE_SEND_PROMPT:// 等待 > 提示
            if(Air780E_Has(">"))
            {
                Air780E_ClearRx();
                USART3_SendString(g_air_send_buf);
                g_air_state_tick = Delay_GetTick();
                Air780E_SetState(AIR_STATE_SEND_RESULT);
            }
            else if(Air780E_Has("ERROR") || Air780E_Has("CLOSED"))
            {
                g_air_send_pending = 0;
                g_air_fast_retry = 1;
                Air780E_SetState(AIR_STATE_ERROR);
            }
            else if(Air780E_Elapsed(AIR_CMD_TIMEOUT_MS))
            {
                g_air_send_pending = 0;
                g_air_fast_retry = 1;
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_SEND_RESULT://等待发送结果
            if(Air780E_Has("DATA ACCEPT") || Air780E_Has("SEND OK") || Air780E_Has("OK"))
            {
                g_air_send_pending = 0;
                Air780E_SetState(AIR_STATE_READY);
            }
            else if(Air780E_Has("ERROR") || Air780E_Has("CLOSED"))
            {
                g_air_send_pending = 0;
                g_air_fast_retry = 1;
                Air780E_SetState(AIR_STATE_ERROR);
            }
            else if(Air780E_Elapsed(AIR_NET_TIMEOUT_MS))
            {
                g_air_send_pending = 0;
                g_air_fast_retry = 1;
                Air780E_SetState(AIR_STATE_ERROR);
            }
            break;

        case AIR_STATE_ERROR:
            if(g_air_online != 0)
            {
                g_air_online = 0;
            }
            if((g_air_fast_retry && Air780E_Elapsed(AIR_SEND_RETRY_PERIOD_MS)) ||
               ((!g_air_fast_retry) && Air780E_Elapsed(AIR_RETRY_PERIOD_MS)))
            {
                Air780E_StartConnect();
            }
            break;

        default:
            Air780E_SetState(AIR_STATE_ERROR);
            break;
    }
}

#if USART3_RX_SELFTEST
void Air780E_USART3RxSelfTest(void)
{
    USART3_Init(AIR_BAUD);
    Air780E_ClearRx();
    OLED_ShowString(4, 1, "U3 RX TEST      ");
    USART3_SendString("USART3 RX TEST\r\n");

    while(1)
    {
        if(USART3_RX_CNT > 0)
        {
            OLED_ShowString(4, 1, "U3 RX OK        ");
            USART3_SendString("RX OK\r\n");
            Air780E_ClearRx();
        }
    }
}
#endif
