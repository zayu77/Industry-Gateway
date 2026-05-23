#include "modbus_master.h"
//CRC 计算、请求帧组装以及响应帧解析//这一部分其实我不太熟悉

/* 计算 Modbus RTU 使用的 CRC16 校验码。 */
static u16 Modbus_CRC16(const u8 *buf, u16 len)
{
    u16 crc = 0xFFFF;
    u16 i;
    u16 j;

    for(i = 0; i < len; i++)
    {
        crc ^= buf[i];
        for(j = 0; j < 8; j++)
        {
            if(crc & 0x0001)
            {
                crc >>= 1;
                crc ^= 0xA001;
            }
            else
            {
                crc >>= 1;
            }
        }
    }

    return crc;
}

/* 组装 03 功能码读保持寄存器请求帧。 */
void Modbus_BuildReadFrame(const ModbusRequest *req, u8 *frame)
{
    u16 crc;

    frame[0] = req->slave_addr;
    frame[1] = req->function;
    frame[2] = (u8)(req->reg_addr >> 8);
    frame[3] = (u8)(req->reg_addr & 0xFF);
    frame[4] = (u8)(req->reg_count >> 8);
    frame[5] = (u8)(req->reg_count & 0xFF);

    crc = Modbus_CRC16(frame, 6);// 计算前 6 字节的 CRC16 校验
    frame[6] = (u8)(crc & 0xFF);
    frame[7] = (u8)(crc >> 8);
}

/* 解析读 1 个保持寄存器的响应帧，并输出寄存器原始值。 */
GatewayStatus Modbus_ParseTemperatureResponse(const ModbusRequest *req,
                                               const u8 *buf,
                                               u8 len,
                                               u16 *value,
                                               u8 *exception_code)
{
    u16 crc_calc;
    u16 crc_recv;

    if(len == MODBUS_EXCEPT_LEN)//优先检查异常帧
    {
        crc_calc = Modbus_CRC16(buf, 3);
        crc_recv = (u16)buf[3] | ((u16)buf[4] << 8);

        if(crc_calc != crc_recv)
        {
            return GATEWAY_STATUS_CRC_ERR;//CRC错误
        }

        if((buf[0] == req->slave_addr) && (buf[1] == (req->function | 0x80)))
        {
            if(exception_code != 0)
            {
                *exception_code = buf[2];
            }
            return GATEWAY_STATUS_EXCEPTION;
        }

        return GATEWAY_STATUS_FRAME_ERR;
    }

    if(len < MODBUS_RESP_LEN)//数据不完整
    {
        return GATEWAY_STATUS_TIMEOUT;
    }

    if(len != MODBUS_RESP_LEN)//帧格式错误
    {
        return GATEWAY_STATUS_FRAME_ERR;
    }

    crc_calc = Modbus_CRC16(buf, 5);
    crc_recv = (u16)buf[5] | ((u16)buf[6] << 8);
    if(crc_calc != crc_recv)
    {
        return GATEWAY_STATUS_CRC_ERR;
    }

    if((buf[0] != req->slave_addr) || (buf[1] != req->function) || (buf[2] != 0x02))
    {
        return GATEWAY_STATUS_FRAME_ERR;
    }

    *value = ((u16)buf[3] << 8) | buf[4];
    return GATEWAY_STATUS_OK;
}
