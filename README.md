# STM32 Industrial Protocol Gateway

基于 STM32F103C8T6 的工业协议转换网关。项目通过 RS485/Modbus RTU 采集从机寄存器数据，使用 Air780E 4G 模块通过 TCP 上传至巴法云，并在 OLED 上显示温度、通信状态和诊断统计。

## Features

- Modbus RTU master over USART2 + RS485
- Modbus CRC16 check, frame parsing, timeout, retry and exception handling
- Air780E/M100P 4G module control over USART3 with AT commands
- TCP upload to Bemfa cloud
- OLED three-page runtime display
- Non-blocking Modbus and Air780E state machines
- FreeRTOS task scheduling
- IWDG watchdog with health-check feeding

## Hardware

- STM32F103C8T6
- Auto-direction RS485 module
- USB to RS485 adapter
- Air780E/M100P 4G module
- OLED display
- External 5V power module for the 4G module

All modules must share GND. The 4G module should be powered by an external 5V supply with enough current capacity.

## Configuration

Before downloading to hardware, edit `User/app_config.h`:

```c
#define BEMFA_UID   "YOUR_BEMFA_UID"
#define BEMFA_TOPIC "temp004"
```

Do not commit your real Bemfa UID or other private keys to a public repository.

## Documentation

完整项目说明见：

- [基于STM32的工业协议转换网关.md](./基于STM32的工业协议转换网关.md)

## Build

Open `Project.uvprojx` with Keil MDK-ARM and build target `Target 1`.

The project currently uses:

- STM32 Standard Peripheral Library
- FreeRTOS Kernel minimal port for ARM Cortex-M3
- Keil ARMCC 5

## Current Parameters

| Item | Value |
| --- | --- |
| Modbus UART | USART2 |
| 4G UART | USART3 |
| Modbus baudrate | 9600 |
| Air780E baudrate | 115200 |
| Modbus polling period | 1000 ms |
| Cloud upload period | 5000 ms |
| OLED page period | 3000 ms |
| Gateway task period | 5 ms |
| Watchdog task period | 500 ms |

## License Notice

This repository contains STM32 Standard Peripheral Library files and FreeRTOS Kernel files. Keep their original license headers when redistributing.
