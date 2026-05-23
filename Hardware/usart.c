#include "stm32f10x.h"
#include "usart.h"

// 接收缓冲、计数器和帧完成标志会被主循环和中断同时访问，因此需要用 volatile。

//volatile关键字确保变量不被编译器优化，在中断和主程序中都可见，适用于USART接收缓冲区和计数器。
volatile u8 USART2_RX_BUF[USART2_RX_BUF_SIZE] = {0};// USART2接收缓冲区
volatile u8 USART2_RX_CNT = 0;// USART2接收计数器
volatile u8 USART3_RX_BUF[USART3_RX_BUF_SIZE] = {0};// USART3接收缓冲区
volatile u8 USART3_RX_CNT = 0;// USART3接收计数器

volatile u8 USART2_RX_FLAG = 0;       // 由IDLE中断置1，表示收到完整一帧数据

void USART2_Init(u32 baud)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef usart;
    NVIC_InitTypeDef nvic;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);

    //PA2 - USART2_TX
    gpio.GPIO_Pin = GPIO_Pin_2;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;//复用推挽输出,交给 USART 外设，推挽输出强驱动
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &gpio);

    //PA3 - USART2_RX
    gpio.GPIO_Pin = GPIO_Pin_3;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;//浮空输入,等待外部信号驱动，适合 USART 接收引脚
    GPIO_Init(GPIOA, &gpio);

    usart.USART_BaudRate = baud;//默认9600波特率,可以通过参数调整
    usart.USART_WordLength = USART_WordLength_8b;//8位数据位
    usart.USART_StopBits = USART_StopBits_1;//1个停止位
    usart.USART_Parity = USART_Parity_No;//无奇偶校验
    usart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;//接收和发送模式
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;//无硬件流控制
    USART_Init(USART2, &usart);

    //使能接收中断 + IDLE 中断
    USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);//单字节接收完成中断
    USART_ITConfig(USART2, USART_IT_IDLE,  ENABLE);//总线空闲中断，标志一帧数据接收完成

    nvic.NVIC_IRQChannel = USART2_IRQn;// USART2中断通道
    nvic.NVIC_IRQChannelPreemptionPriority = 1;//抢占优先级
    nvic.NVIC_IRQChannelSubPriority = 1;//子优先级
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);

    USART_Cmd(USART2, ENABLE);
}

//USART3没有配置IDLE中断，因为它主要用于4G模块通信，数据帧边界不明显，靠协议解析来判断帧完成。
void USART3_Init(u32 baud)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef usart;
    NVIC_InitTypeDef nvic;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART3, ENABLE);

    gpio.GPIO_Pin = GPIO_Pin_10;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_11;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOB, &gpio);

    usart.USART_BaudRate = baud;
    usart.USART_WordLength = USART_WordLength_8b;
    usart.USART_StopBits = USART_StopBits_1;
    usart.USART_Parity = USART_Parity_No;
    usart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_Init(USART3, &usart);

    USART_ITConfig(USART3, USART_IT_RXNE, ENABLE);

    nvic.NVIC_IRQChannel = USART3_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 1;
    nvic.NVIC_IRQChannelSubPriority = 2;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);

    USART_Cmd(USART3, ENABLE);
}

//字节发送函数，发送一个字节数据并'等待'发送完成。
void USART2_SendByte(u8 ch)
{
    USART_SendData(USART2, ch);
    while(USART_GetFlagStatus(USART2, USART_FLAG_TXE) == RESET);
}

void USART3_SendByte(u8 ch)
{
    USART_SendData(USART3, ch);
    while(USART_GetFlagStatus(USART3, USART_FLAG_TXE) == RESET);
}

//缓冲区发送函数，发送一个字节数组数据并等待发送完成。
void USART2_SendBuffer(const u8 *buf, u16 len)
{
    u16 i;
    for(i = 0; i < len; i++)
    {
        USART2_SendByte(buf[i]);
    }
}

void USART3_SendBuffer(const u8 *buf, u16 len)
{
    u16 i;
    for(i = 0; i < len; i++)
    {
        USART3_SendByte(buf[i]);
    }
}

//字符串发送函数，发送一个字符串数据并等待发送完成。
void USART2_SendString(const char *str)
{
    while(*str != '\0')
    {
        USART2_SendByte((u8)(*str));//强制转换为 u8 避免有符号字符扩展问题
        str++;
    }
}

void USART3_SendString(const char *str)
{
    while(*str != '\0')
    {
        USART3_SendByte((u8)(*str));
        str++;
    }
}

//接收中断使能/失能函数，控制是否使能 USART 接收中断。
void USART2_RxInterruptCmd(FunctionalState NewState)
{
    USART_ITConfig(USART2, USART_IT_RXNE, NewState);
    USART_ITConfig(USART2, USART_IT_IDLE, NewState);
}

void USART3_RxInterruptCmd(FunctionalState NewState)
{
    USART_ITConfig(USART3, USART_IT_RXNE, NewState);
}

void USART2_IRQHandler(void)
{
    /* RXNE：每收到 1 个字节，就把它放进接收缓冲区。 */
    /* 接收一个字节 */
    if(USART_GetITStatus(USART2, USART_IT_RXNE) != RESET)
    {
        if(USART2_RX_CNT < USART2_RX_BUF_SIZE)
            USART2_RX_BUF[USART2_RX_CNT++] = USART_ReceiveData(USART2);
        else
            USART_ReceiveData(USART2);  // 溢出时读掉数据避免ORE中断
        USART_ClearITPendingBit(USART2, USART_IT_RXNE);
    }

    /* 总线空闲 -> 完整帧接收完成 */
    //IDLE中断机制:当 USART 接收线上在连续的一个字节时间以上没有新的起始位，硬件会置位 IDLE 标志。利用此特点可以检测一帧数据的结束，无需依赖特定的帧尾字符
    if(USART_GetITStatus(USART2, USART_IT_IDLE) != RESET)
    {
        volatile u8 tmp = USART2->SR;   // 清除IDLE标志
        tmp = USART2->DR;
        (void)tmp;

        if(USART2_RX_CNT > 0)
        {
            USART2_RX_FLAG = 1;         // 通知主循环有帧待处理
        }
    }
}

void USART3_IRQHandler(void)
{
    if(USART_GetITStatus(USART3, USART_IT_RXNE) != RESET)
    {
        if(USART3_RX_CNT < (USART3_RX_BUF_SIZE - 1))
        {
            USART3_RX_BUF[USART3_RX_CNT++] = USART_ReceiveData(USART3);
            USART3_RX_BUF[USART3_RX_CNT] = '\0';
        }
        else
        {
            USART_ReceiveData(USART3);
        }
        USART_ClearITPendingBit(USART3, USART_IT_RXNE);
    }
    //ORE溢出错误处理,但是USART2没有配置溢出中断
    if(USART_GetFlagStatus(USART3, USART_FLAG_ORE) != RESET)
    {
        volatile u16 tmp = USART3->SR;
        tmp = USART3->DR;
        (void)tmp;
    }
}
