#include "gateway.h"
#include "watchdog.h"
#include "Delay.h"
#include "FreeRTOS.h"
#include "task.h"

/*
 * FreeRTOS version:
 * - GatewayTask keeps the existing Modbus/Air780E/OLED state machines running.
 * - WatchdogTask feeds IWDG only when the gateway health check passes.
 */
static void GatewayTask(void *argument)
{
    (void)argument;//我知道这个参数没用上,别发出警告

    while(1)
    {
        Gateway_Task();
        vTaskDelay(pdMS_TO_TICKS(5));//用来让当前任务进入阻塞状态（延时）并释放 CPU
    }
}

static void WatchdogTask(void *argument)
{
    (void)argument;

    while(1)
    {
        if(Gateway_IsHealthy())//条件喂狗
        {
            Watchdog_Feed();
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

int main(void)
{
    Gateway_Init();
    Watchdog_Init();

    xTaskCreate(GatewayTask, "gateway", 384, NULL, 2, NULL);//网关任务优先级设置为2，栈大小设置为384字节
    xTaskCreate(WatchdogTask, "watchdog", 128, NULL, 3, NULL);//看门狗任务优先级设置为3(高优先级)，栈大小设置为128字节
    vTaskStartScheduler();//启动任务调度器

    while(1)
    {
    }
}

void vApplicationMallocFailedHook(void)//FreeRTOS 内存分配失败时的钩子，进入死循环，方便调试
{
    while(1)
    {
    }
}
