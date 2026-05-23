#ifndef __APP_CONFIG_H
#define __APP_CONFIG_H

/* Modbus slave and register configuration */
#define MODBUS_SLAVE_ADDR           0x01
#define TEMP_REG_ADDR               0x0000
#define TEMP_REG_COUNT              0x0001

/* UART and polling configuration */
#define MODBUS_BAUD                 9600
#define AIR_BAUD                    115200
#define POLL_TIMEOUT_MS             500
#define POLL_RETRY_MAX              1

/* Bemfa TCP cloud configuration.
 * Replace BEMFA_UID with your own private key before downloading to hardware.
 */
#define BEMFA_UID                   "YOUR_BEMFA_UID"
#define BEMFA_TOPIC                 "temp004"
#define BEMFA_HOST                  "bemfa.com"
#define BEMFA_PORT                  "8344"

/* Air780E network configuration */
#define AIR_APN                     "CMNET"
#define AIR_CMD_TIMEOUT_MS          5000
#define AIR_NET_TIMEOUT_MS          10000
#define MODBUS_TASK_PERIOD_MS       1000
#define OLED_TASK_PERIOD_MS         3000
#define CLOUD_TASK_PERIOD_MS        5000
#define AIR_RETRY_PERIOD_MS         60000
#define AIR_SEND_RETRY_PERIOD_MS    3000
#define MODBUS_HEALTH_TIMEOUT_MS    3000
#define AIR_HEALTH_MARGIN_MS        3000

/* Set to 1 to run USART3 RX self-test only. */
#define USART3_RX_SELFTEST          0

#endif
