# 基于 STM32 的工业协议转换网关

## 项目概述

本项目实现了一个基于 STM32F103C8T6 的工业协议转换网关。STM32 通过 RS485 总线以 Modbus RTU 主机方式周期性读取从机寄存器数据，并通过 Air780E/M100P 4G 模块将采集结果上传至巴法云 TCP 设备云，同时使用 OLED 显示温度、通信状态、4G 状态和运行统计信息。

当前 MVP 以“单个温度寄存器采集”为业务场景，但系统本质是一个“现场总线数据采集 + 边缘解析 + 4G 上云 + 本地可视化 + 异常自恢复”的小型工业网关框架。后续可扩展为多寄存器采集、多类型工业数据解析，以及 MQTT 多主题上云。

## 当前功能

- STM32 作为 Modbus RTU 主机，通过 USART2 + RS485 周期性读取从机保持寄存器。
- 支持 Modbus 请求帧构造、CRC16 校验、响应帧解析、异常帧识别、超时检测和失败重试。
- 使用 USART2 的 RXNE + IDLE 中断接收 Modbus 响应帧，避免依赖固定延时判断帧结束。
- 使用 USART3 控制 Air780E 4G 模块，通过 AT 指令完成 SIM 检测、网络注册、PDP 激活和 TCP 连接。
- 通过巴法云 TCP 设备云上传温度数据，当前主题为 `temp004`。
- OLED 三页轮播显示实时温度、滤波温度、通信状态、4G 状态、轮询次数、成功次数、重试次数、超时次数、CRC 错误次数等信息。
- Modbus 与 Air780E 通信流程均采用非阻塞状态机实现。
- 引入 FreeRTOS，将网关主业务和健康检查喂狗逻辑拆分为独立任务。
- 使用 IWDG 独立看门狗，并结合健康检查机制，只有系统状态正常时才喂狗。

## 量化指标

| 指标 | 当前值 |
| --- | --- |
| 主控芯片 | STM32F103C8T6 |
| Modbus 通信口 | USART2 |
| 4G 模块通信口 | USART3 |
| Modbus 波特率 | 9600 |
| Air780E 波特率 | 115200 |
| Modbus 轮询周期 | 1000 ms |
| Modbus 响应超时 | 500 ms |
| 云端上传周期 | 5000 ms |
| OLED 页面切换周期 | 3000 ms |
| FreeRTOS Tick | 1 ms |
| GatewayTask 周期 | 5 ms |
| WatchdogTask 周期 | 500 ms |
| IWDG 超时时间 | 约 26 s |
| 最近编译结果 | 0 Error / 0 Warning |
| 固件资源占用 | Code 约 13.5 KB，ZI-data 约 10.5 KB |

## 分层架构

当前项目可以按“硬件层 -> 驱动层 -> 协议层 -> 系统服务层 -> 网关应用层 -> 云端/上位机接口层”来理解。

```text
云端/上位机接口层
├── 巴法云 TCP 设备云
├── 后续可扩展 MQTT Topic 发布
└── 后续可扩展 Qt 上位机参数配置

网关应用层
├── Gateway_Init()
├── Gateway_Task()
├── Gateway_IsHealthy()
├── 温度数据管理
├── 通信统计管理
├── OLED 页面调度
└── 云端上传调度

系统服务层
├── FreeRTOS 任务调度
│   ├── GatewayTask：周期运行网关业务状态机
│   └── WatchdogTask：周期健康检查与喂狗
├── SysTick 毫秒节拍
├── 非阻塞时间片判断
└── IWDG 独立看门狗

协议与设备控制层
├── Modbus RTU Master
│   ├── 03 功能码读保持寄存器
│   ├── CRC16 校验
│   ├── 正常响应解析
│   └── 异常响应解析
└── Air780E 4G 控制
    ├── AT 指令状态机
    ├── SIM/CSQ/CREG/CGATT 检测
    ├── PDP 激活
    ├── TCP 连接
    └── 文本数据异步发送

硬件驱动层
├── USART2：RS485/Modbus 通信
├── USART3：Air780E AT 指令通信
├── OLED：本地数据显示
├── Delay：SysTick 软件时间基准
└── Watchdog：IWDG 初始化与喂狗

硬件层
├── STM32F103C8T6
├── 自动收发 RS485 模块
├── USB 转 RS485
├── Air780E/M100P 4G 模块
├── OLED 显示屏
└── 外部 5V 电源与共地系统
```

### 分层说明

**硬件层**

负责真实电气连接，包括 STM32、RS485 模块、USB 转 485、Air780E 4G 模块、OLED 和外部供电。该层决定通信接口、电平、供电能力和共地关系。

**硬件驱动层**

封装具体外设操作，例如 USART 初始化、串口收发、中断接收、OLED 显示、SysTick 时间基准和 IWDG 看门狗。上层不直接关心寄存器细节，只调用驱动接口。

**协议与设备控制层**

把“字节流”变成“协议语义”。Modbus 层负责构造请求帧、校验 CRC、解析响应和识别异常；Air780E 层负责把 AT 指令流程封装成 4G 联网和 TCP 发送状态机。

**系统服务层**

提供调度和可靠性保障。FreeRTOS 负责周期性运行任务；SysTick 提供毫秒级时间基准；IWDG 与健康检查机制配合，防止系统卡死后长期失控。

**网关应用层**

负责业务编排：什么时候采集、什么时候刷新 OLED、什么时候上传云端、如何统计错误、如何判断在线离线。该层体现“工业网关”的核心逻辑。

**云端/上位机接口层**

当前实现巴法云 TCP 上传。后续可扩展 MQTT 上云，也可以新增 Qt 上位机，通过串口读取状态和配置参数。

## 工程目录结构

```text
4-2 工业协议转换网关
├── Hardware
│   ├── usart.c/.h        USART2/USART3 初始化、中断接收、发送接口
│   ├── air780e.c/.h      Air780E AT 指令与 TCP 状态机
│   ├── OLED.c/.h         OLED 显示驱动
│   ├── watchdog.c/.h     IWDG 看门狗驱动
│   ├── LED.c/.h
│   └── Key.c/.h
├── User
│   ├── main.c            FreeRTOS 任务创建与系统入口
│   ├── gateway.c/.h      网关业务逻辑、OLED 页面、上传调度、健康检查
│   ├── modbus_master.c/.h Modbus RTU 主站组帧与解析
│   ├── app_config.h      业务参数配置
│   ├── FreeRTOSConfig.h  FreeRTOS 配置
│   └── stm32f10x_it.c/.h 中断入口
├── System
│   └── Delay.c/.h        SysTick 毫秒节拍与非阻塞时间判断
├── FreeRTOS              FreeRTOS Kernel 最小移植文件
├── Library               STM32 标准外设库
└── Start                 启动文件与 CMSIS 文件
```

## 硬件连线

所有模块必须共地。Air780E/M100P 电流峰值较大，建议使用外部 DC 电源模块供电，不建议直接从 STM32 开发板 3.3V 或弱 5V 引脚供电。

| 模块 | 连接 |
| --- | --- |
| OLED SCL | PB8 |
| OLED SDA | PB9 |
| OLED VCC | STM32 3.3V 或模块支持电压 |
| OLED GND | STM32 GND |
| STM32 PA2 USART2_TX | RS485 模块 RX/TX 输入端，按模块丝印连接 |
| STM32 PA3 USART2_RX | RS485 模块 TX/RX 输出端，按模块丝印连接 |
| RS485 A/B | USB 转 RS485 A/B |
| STM32 PB10 USART3_TX | Air780E RXD |
| STM32 PB11 USART3_RX | Air780E TXD |
| Air780E VIN | DC 电源模块 5V |
| Air780E GND | DC 电源 GND 与 STM32 GND 共地 |

## 数据流

```text
电脑端 Modbus Slave
    ↑↓
USB 转 RS485
    ↑↓
RS485 A/B 总线
    ↑↓
自动收发 RS485 模块
    ↑↓
STM32 USART2
    ↓
Modbus RTU CRC 校验与协议解析
    ↓
温度值/统计信息/通信状态
    ├── OLED 本地显示
    ↓
Air780E AT/TCP 状态机
    ↓
STM32 USART3
    ↑↓
Air780E/M100P 4G 模块
    ↓
4G 网络
    ↓
巴法云 TCP 设备云
```

## 运行流程

1. STM32 上电后初始化 SysTick、OLED、USART2、USART3、Air780E 状态机等模块。
2. 初始化完成后启动 IWDG 独立看门狗。
3. 创建 FreeRTOS 任务：
   - `GatewayTask`：每 5 ms 调用一次 `Gateway_Task()`。
   - `WatchdogTask`：每 500 ms 调用一次 `Gateway_IsHealthy()`，健康时喂狗。
4. Air780E 状态机依次执行 AT 通信、关闭回显、SIM 检测、信号检测、网络注册、PDP 激活、TCP 连接。
5. 4G TCP 连接成功后，OLED 显示 `4G OK`。
6. Modbus 状态机每 1 s 发送一次读寄存器请求，例如 `01 03 00 00 00 01 84 0A`。
7. 从机返回响应帧后，USART2 通过 RXNE 逐字节接收，IDLE 中断标记一帧结束。
8. STM32 复制接收帧，进行 CRC16 校验、地址检查、功能码检查、字节数检查和异常码判断。
9. 解析成功后，将寄存器原始值换算为温度。例如寄存器值 `250` 表示 `25.0C`。
10. OLED 周期显示实时温度、滤波温度、最值、通信状态和统计计数。
11. 每 5 s 通过 Air780E 向巴法云上传一次温度数据。

## Modbus RTU 设计

### 当前请求帧

当前读取 1 号从机、0 地址、1 个保持寄存器：

```text
01 03 00 00 00 01 84 0A
```

| 字节 | 含义 |
| --- | --- |
| `01` | 从机地址 |
| `03` | 功能码，读保持寄存器 |
| `00 00` | 起始寄存器地址 |
| `00 01` | 读取寄存器数量 |
| `84 0A` | CRC16，低字节在前 |

### 正常响应帧

读取 1 个寄存器时，正常响应格式为：

```text
01 03 02 DATA_H DATA_L CRC_L CRC_H
```

例如寄存器值为 `250`，数据区为：

```text
00 FA
```

STM32 解析后按 0.1 摄氏度单位显示为：

```text
25.0C
```

### 异常响应帧

如果从机返回异常，格式为：

```text
01 83 EX_CODE CRC_L CRC_H
```

其中 `0x83 = 0x03 | 0x80`，表示 03 功能码发生异常。STM32 会记录异常码，并在 OLED 诊断页面显示。

## Modbus 非阻塞状态机

Modbus 主站轮询不是用阻塞式 `Delay_ms()` 等待，而是拆成多个状态。每次调用只执行一步，因此不会长时间占用 CPU。

```text
MODBUS_SM_IDLE
    │ 周期到
    ↓
MODBUS_SM_SEND
    │ 发送完成
    ↓
MODBUS_SM_WAIT
    ├── 收到 IDLE 帧完成标志 -> MODBUS_SM_PARSE
    └── 超时且可重试       -> MODBUS_SM_RETRY_DELAY
    └── 超时且不可重试     -> 结束本轮轮询

MODBUS_SM_PARSE
    ├── 解析成功           -> 更新温度与状态，回到 IDLE
    ├── 解析失败且可重试   -> MODBUS_SM_RETRY_DELAY
    └── 解析失败且不可重试 -> 更新错误状态，回到 IDLE

MODBUS_SM_RETRY_DELAY
    │ 等待 50 ms
    ↓
MODBUS_SM_SEND
```

关键点：

- `MODBUS_SM_IDLE`：等待 `MODBUS_TASK_PERIOD_MS` 到期。
- `MODBUS_SM_SEND`：清空接收缓冲区并发送请求帧。
- `MODBUS_SM_WAIT`：等待 `USART2_RX_FLAG` 或超时。
- `MODBUS_SM_PARSE`：调用 Modbus 解析函数，判断 CRC、帧格式和寄存器值。
- `MODBUS_SM_RETRY_DELAY`：失败后等待 50 ms 再重发，避免立即重试造成总线压力。

## Air780E 4G 状态机

Air780E 初始化和 TCP 连接也采用状态机方式实现，避免在主循环或任务中长时间阻塞。

```text
POWER_WAIT
    ↓
AT
    ↓
ECHO_OFF
    ↓
SIM
    ↓
CSQ
    ↓
REG
    ↓
CGATT
    ↓
CIPSHUT
    ↓
CIPMUX
    ↓
CIPQSEND
    ↓
CSTT
    ↓
CIICR
    ↓
CIFSR
    ↓
TCP
    ↓
READY
    ↓
SEND_PROMPT / SEND_RESULT
```

状态机能够识别：

- `OK`
- `READY`
- `+CGATT: 1`
- `CONNECT OK`
- `ALREADY CONNECT`
- `>`
- `DATA ACCEPT`
- `SEND OK`
- `CLOSED`
- `ERROR`

当发送失败或 TCP 被关闭时，会进入错误状态，并根据情况进行快速重连或周期重连。

## FreeRTOS 任务设计

当前 FreeRTOS 接入采用保守方案：不拆散原有状态机，只把调度从裸机 `while(1)` 迁移到任务。

```c
static void GatewayTask(void *argument)
{
    while(1)
    {
        Gateway_Task();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static void WatchdogTask(void *argument)
{
    while(1)
    {
        if(Gateway_IsHealthy())
        {
            Watchdog_Feed();
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
```

这种设计的好处：

- 网关主业务保持集中，迁移风险低。
- Modbus、4G、OLED、云上传仍由原状态机调度。
- 看门狗健康检查独立运行，不依赖业务任务主动喂狗。
- 后续可以继续拆分为 `ModbusTask`、`AirTask`、`OledTask`、`CloudTask`。

## 健康检查与看门狗

项目使用 IWDG 独立看门狗，当前超时时间约 26 秒。系统不是无条件喂狗，而是先检查网关健康状态：

- Air780E 状态机是否长时间停留在某个异常状态。
- Modbus 状态机是否长时间没有退出等待或解析流程。
- 如果状态机卡死或通信流程异常停滞，则停止喂狗，由 IWDG 触发系统复位。

这种方式比简单定时喂狗更可靠，因为它能发现“主循环还在跑，但关键业务已经卡住”的情况。

## OLED 显示设计

OLED 当前采用三页轮播：

**业务页面**

```text
RTU Gateway
Temp:25.0C
Avg :25.0C
COMM OK
```

**诊断页面**

```text
Gateway Diag 4G
OK:成功次数 RT:重试次数
TO:超时次数 C:CRC错误次数
EX:异常次数 F:帧错误次数
```

**扩展页面**

```text
Edge Buffer
Min:xx.xC
Max:xx.xC
Poll:轮询次数
```

页面刷新周期由 `OLED_TASK_PERIOD_MS` 控制，当前为 3000 ms。

## 云端上传

当前使用巴法云 TCP 设备云。上传数据格式类似：

```text
cmd=2&uid=***&topic=temp004&msg=25.0
```

说明：

- `uid`：巴法云用户私钥，不建议在公开文档或开源仓库中直接展示。
- `topic`：巴法云主题，当前为 `temp004`。
- `msg`：上传的传感器数据，当前为温度值。

当前上云方式是 TCP，但协议层可以扩展为 MQTT。MQTT 更适合多主题、多设备、远程订阅和控制，例如：

```text
gateway/001/temperature
gateway/001/status
gateway/001/alarm
gateway/001/config
```

## 错误处理与调试记录

### USART3 接收异常

早期 4G 模块初始化失败时，STM32 能发出 AT 指令，但无法稳定识别模块返回的 `OK`。通过 USB-TTL 和串口助手抓取 AT 指令后，确认 Air780E 波特率、SIM、信号和网络注册都正常，问题出在 STM32 端 USART3 接收处理不及时。

原来的方式相当于“主程序有空才去看串口有没有数据”。当 Air780E 返回数据较快时，RXNE 没有及时处理，后续字节继续进入，可能产生 ORE 溢出，导致 `OK` 被丢失。

解决方式：

- 给 USART3 增加 RXNE 中断。
- 在 `USART3_IRQHandler()` 中立即读取 DR 并写入接收缓冲区。
- Air780E 状态机只解析缓冲区内容，不再依赖阻塞等待。
- 增加 ORE/FE/NE/PE 错误标志清理。

### USART2 Modbus 帧结束判断

早期使用固定延时或轮询方式判断 Modbus 响应是否接收完成，稳定性不够好。后来改为 USART2 RXNE + IDLE：

- RXNE：逐字节接收数据。
- IDLE：串口空闲时认为一帧结束。
- `USART2_RX_FLAG`：通知上层可以复制并解析完整帧。

这更符合 Modbus RTU 的帧间隔特性，也为后续升级 DMA + IDLE 打下基础。

### OLED 被 4G 状态覆盖

某次上传失败后，Air780E 状态机误判为离线，并持续在 OLED 第 4 行显示 `4G Offline`，导致正常业务页面被覆盖。

解决方式：

- 发送结果同时识别 `OK`、`SEND OK`、`DATA ACCEPT`。
- 识别 `CLOSED` 或 `ERROR` 后进入快速重连。
- Air780E 错误状态不再持续抢占 OLED 显示行。
- OLED 显示统一由 Gateway 层调度。

## 可扩展设计

### TCP 扩展为 MQTT

当前版本通过 TCP 连接巴法云设备云。后续可以改成 MQTT，上报方式从“发送一段文本协议”变为“向指定 Topic Publish 消息”。

TCP 方式：

```text
cmd=2&uid=***&topic=temp004&msg=25.0
```

MQTT 方式：

```text
topic: gateway/001/temp
payload: {"value":25.0}
```

MQTT 更适合多设备、多主题和云端订阅，也方便后续做远程控制。

### 单寄存器扩展为多寄存器

当前请求读取 1 个寄存器：

```text
01 03 00 00 00 01 CRC
```

如果读取 4 个寄存器，只需要把寄存器数量改为 4：

```text
01 03 00 00 00 04 CRC
```

响应数据区会变为 8 字节：

```text
01 03 08 Reg1_H Reg1_L Reg2_H Reg2_L Reg3_H Reg3_L Reg4_H Reg4_L CRC
```

后续可以将解析结果保存为数组：

```c
uint16_t reg_values[8];
```

再根据寄存器映射表解析成不同物理量。

### 温度扩展为多类型工业数据

当前业务只处理温度，规则是：

```text
寄存器值 250 -> 25.0C
```

但网关本质可以处理任意 Modbus 寄存器数据，例如：

| 寄存器 | 数据类型 | 换算规则 |
| --- | --- | --- |
| 0x0000 | 温度 | value / 10.0 C |
| 0x0001 | 湿度 | value / 10.0 %RH |
| 0x0002 | 压力 | value / 10.0 kPa |
| 0x0003 | 电压 | value / 10.0 V |
| 0x0004 | 电流 | value / 1000.0 A |
| 0x0005 | 报警状态 | bit 位解析 |

后续可以增加“寄存器映射表”：

```c
typedef struct
{
    uint16_t reg_addr;
    const char *name;
    int scale;
    const char *unit;
} DataPointConfig;
```

这样项目就可以从“温度采集器”升级成“通用 Modbus 数据采集网关”。

### Qt 上位机扩展

后续可以开发 C++/Qt 上位机，通过 USB-TTL 或调试串口连接 STM32，实现：

- 读取当前状态。
- 修改 Modbus 从机地址。
- 修改寄存器地址和寄存器数量。
- 修改轮询周期。
- 修改云上传周期。
- 修改 Topic 和设备 ID。
- 查看运行日志和错误统计。
- 保存参数到 Flash。

建议先定义文本命令协议，例如：

```text
GET STATUS
GET CONFIG
SET SLAVE 1
SET REG 0
SET POLL 1000
SET CLOUD 5000
SET TOPIC temp004
SAVE
REBOOT
```

STM32 返回：

```text
OK
ERR PARAM
STATUS,TEMP=25.0,MODBUS=OK,AIR=OK,CLOUD=OK,POLL=1234,TO=0,CRC=0
CONFIG,SLAVE=1,REG=0,POLL=1000,CLOUD=5000,TOPIC=temp004
```

## 后续优化方向

优先级较高：

- 增加 FreeRTOS 任务创建返回值检查。
- 打开 FreeRTOS 栈溢出检测，并实现 `vApplicationStackOverflowHook()`。
- 增加任务心跳，WatchdogTask 同时检查 GatewayTask 是否仍在运行。
- 将巴法云 UID、Topic、APN 等敏感或可变参数移出公开配置，后续支持 Flash 保存。
- 进行 24 小时稳定性测试，记录轮询次数、上传次数、错误次数和看门狗复位次数。

中期优化：

- USART3 接收改为环形缓冲区，按行解析 AT 响应。
- 增加云端离线缓存，4G 恢复后补发最近 N 条数据。
- 增加多寄存器批量读取和数据点映射表。
- 增加 MQTT 上云版本。
- 增加 Qt 上位机配置工具。

长期优化：

- USART2 升级为 DMA + IDLE 接收。
- 增加参数 Flash 持久化。
- 增加设备 ID、时间戳和数据质量标志。
- 增加故障注入测试，例如断开 RS485、断开 4G、模拟 CRC 错误。
- 支持多个 Modbus 从机轮询。

## 简历描述

**项目名称：基于 STM32 + 4G 的工业协议转换网关**

- 基于 STM32F103C8T6、RS485、Air780E 4G 模块设计工业协议转换网关，实现现场 Modbus RTU 数据采集、本地 OLED 显示和云端 TCP 上传。
- 使用 USART2 作为 Modbus RTU 主站通信口，每 1 s 主动轮询从机温度寄存器，实现请求帧构造、CRC16 校验、响应解析、超时重试和异常状态统计。
- 使用 USART3 驱动 Air780E 4G 模块，通过 AT 指令完成入网检测、TCP 连接和数据发送，每 5 s 将温度数据上传至巴法云指定主题。
- 设计三页 OLED 运行界面，每 3 s 轮换展示实时温度、滤波温度、4G 状态、轮询次数、成功次数、重试次数、超时次数、CRC 错误次数等诊断信息。
- 采用非阻塞状态机重构 Modbus 与 4G 通信流程，网关主任务以 5 ms 周期运行，避免传统 delay 阻塞导致串口接收丢失或任务响应变慢。
- 引入 FreeRTOS，将网关业务任务与看门狗健康检查任务解耦；看门狗任务每 500 ms 检查系统健康状态，并结合 IWDG 实现约 26 s 异常复位保护。
- 当前 MVP 实现单路温度寄存器采集与 TCP 上云，架构可扩展为多寄存器批量采集、多类型工业数据解析以及 MQTT 多主题发布。

## 技术栈

```text
STM32F103C8T6
C
Keil MDK
STM32 标准外设库
FreeRTOS
USART
RS485
Modbus RTU
CRC16
Air780E/M100P
AT 指令
TCP
巴法云
OLED
IWDG
SysTick
非阻塞状态机
```
