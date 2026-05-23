#ifndef __MODBUS_MASTER_H
#define __MODBUS_MASTER_H

#include "usart.h"

#define MODBUS_FUNC_READ_HOLDING    0x03// 读保持寄存器功能码
#define MODBUS_REQ_LEN              8// 发送请求帧固定长度
#define MODBUS_RESP_LEN             7// 正常响应长度（不含数据部分）
#define MODBUS_EXCEPT_LEN           5// 从机异常响应长度
#define MODBUS_RX_BUF_SIZE          100

typedef enum
{
    GATEWAY_STATUS_OK = 0,       /* 通信成功 */
    GATEWAY_STATUS_TIMEOUT,      /* 超时或响应不完整 */
    GATEWAY_STATUS_CRC_ERR,      /* CRC 校验错误 */
    GATEWAY_STATUS_FRAME_ERR,    /* 帧格式错误 */
    GATEWAY_STATUS_EXCEPTION     /* 从机返回异常码 */
} GatewayStatus;

typedef struct
{
    u8 slave_addr;// 从机地址
    u8 function;// 功能码
    u16 reg_addr;// 寄存器地址
    u16 reg_count;// 寄存器数量
} ModbusRequest;

void Modbus_BuildReadFrame(const ModbusRequest *req, u8 *frame);
GatewayStatus Modbus_ParseTemperatureResponse(const ModbusRequest *req,
                                               const u8 *buf,
                                               u8 len,
                                               u16 *value,
                                               u8 *exception_code);

#endif
