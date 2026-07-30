/**
 * FreeRTOS 多传感器报警系统
 *
 * 功能：
 * - 3个传感器（烟雾、温度、门窗），任意一个触发就报警
 * - 3个传感器同时触发，进入紧急模式
 * - 报警日志排队处理，最多缓存5条
 * - 空闲时打印系统运行时间
 *
 * 涉及知识点：
 * - 事件组（Event Groups）：多个事件，等待任意/全部
 * - 计数信号量（Counting Semaphore）：资源计数
 * - 空闲任务钩子函数（Idle Hook）
 */

#include "FreeRTOS.h"
#include "task.h"
#include "event_groups.h"
#include "semphr.h"

/* ==================== 事件位定义 ==================== */
#define EVENT_SMOKE     (1 << 0)   // 烟雾传感器，bit0
#define EVENT_TEMP      (1 << 1)   // 温度传感器，bit1
#define EVENT_DOOR      (1 << 2)   // 门窗传感器，bit2

/* ==================== 句柄 ==================== */
EventHandle_t xSensorEvent;           // 事件组
SemaphoreHandle_t xLogSemaphore;      // 计数信号量
TaskHandle_t xAlarmTaskHandle;        // 报警任务句柄

/* ==================== 任务函数声明 ==================== */
void vTaskSmoke(void *pvParameters);
void vTaskTemp(void *pvParameters);
void vTaskDoor(void *pvParameters);
void vTaskAlarm(void *pvParameters);
void vTaskLog(void *pvParameters);

/* ==================== 主函数 ==================== */
int main(void)
{
    /* 硬件初始化 */
    Sensor_Config();
    USART_Config();

    /* 创建事件组 */
    xSensorEvent = xEventGroupCreate();

    /* 创建计数信号量，最大计数5，初始值0 */
    xLogSemaphore = xSemaphoreCreateCounting(5, 0);

    /* 创建任务 */
    xTaskCreate(vTaskSmoke, "Smoke", 256, NULL, 3, NULL);
    xTaskCreate(vTaskTemp,  "Temp",  256, NULL, 3, NULL);
    xTaskCreate(vTaskDoor,  "Door",  256, NULL, 3, NULL);
    xTaskCreate(vTaskAlarm, "Alarm", 256, NULL, 4, &xAlarmTaskHandle);
    xTaskCreate(vTaskLog,   "Log",   256, NULL, 1, NULL);

    /* 启动调度器 */
    vTaskStartScheduler();

    while(1);
}

/* ==================== 中断服务函数 ==================== */

/**
 * 烟雾传感器中断
 */
void EXTI_Smoke_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if (EXTI_GetITStatus(SMOKE_EXTI_LINE) != RESET)
    {
        /* 设置烟雾事件位 */
        xEventGroupSetBitsFromISR(xSensorEvent, EVENT_SMOKE,
                                  &xHigherPriorityTaskWoken);

        /* 放一条日志（计数信号量+1） */
        xSemaphoreGiveFromISR(xLogSemaphore, &xHigherPriorityTaskWoken);

        EXTI_ClearITPendingBit(SMOKE_EXTI_LINE);
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

/**
 * 温度传感器中断
 */
void EXTI_Temp_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if (EXTI_GetITStatus(TEMP_EXTI_LINE) != RESET)
    {
        xEventGroupSetBitsFromISR(xSensorEvent, EVENT_TEMP,
                                  &xHigherPriorityTaskWoken);
        xSemaphoreGiveFromISR(xLogSemaphore, &xHigherPriorityTaskWoken);

        EXTI_ClearITPendingBit(TEMP_EXTI_LINE);
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

/**
 * 门窗传感器中断
 */
void EXTI_Door_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if (EXTI_GetITStatus(DOOR_EXTI_LINE) != RESET)
    {
        xEventGroupSetBitsFromISR(xSensorEvent, EVENT_DOOR,
                                  &xHigherPriorityTaskWoken);
        xSemaphoreGiveFromISR(xLogSemaphore, &xHigherPriorityTaskWoken);

        EXTI_ClearITPendingBit(DOOR_EXTI_LINE);
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

/* ==================== 任务实现 ==================== */

/**
 * 报警任务：等待事件组，根据触发的传感器做出响应
 *
 * xEventGroupWaitBits 参数说明：
 * - uxBitsToWaitFor: 等待哪些位
 * - xClearOnExit: 退出时是否清除这些位
 * - xWaitForAllBits: pdFALSE=任意一个就唤醒  pdTRUE=全部等到才唤醒
 * - xTicksToTimeout: 超时时间
 */
void vTaskAlarm(void *pvParameters)
{
    EventBits_t uxBits;

    while(1)
    {
        /* 等待任意一个传感器事件 */
        uxBits = xEventGroupWaitBits(
            xSensorEvent,
            EVENT_SMOKE | EVENT_TEMP | EVENT_DOOR,  // 等待这3个位
            pdTRUE,          // 唤醒后清除事件位
            pdFALSE,         // 任意一个就唤醒（OR关系）
            portMAX_DELAY    // 一直等
        );

        /* 判断触发了哪些传感器 */
        if (uxBits & EVENT_SMOKE)
        {
            printf("[ALARM] Smoke detected!\r\n");
        }
        if (uxBits & EVENT_TEMP)
        {
            printf("[ALARM] High temperature!\r\n");
        }
        if (uxBits & EVENT_DOOR)
        {
            printf("[ALARM] Door opened!\r\n");
        }

        /* 如果3个传感器同时触发，进入紧急模式 */
        if ((uxBits & (EVENT_SMOKE | EVENT_TEMP | EVENT_DOOR))
            == (EVENT_SMOKE | EVENT_TEMP | EVENT_DOOR))
        {
            printf("[EMERGENCY] All sensors triggered! Emergency mode!\r\n");
        }
    }
}

/**
 * 日志任务：等待计数信号量，打印日志
 * 计数信号量记录了有多少条日志待处理
 */
void vTaskLog(void *pvParameters)
{
    while(1)
    {
        /* 等待信号量，每收到一个就处理一条日志 */
        xSemaphoreTake(xLogSemaphore, portMAX_DELAY);

        printf("[LOG] Event recorded at %lu ms\r\n",
               xTaskGetTickCount() * portTICK_PERIOD_MS);
    }
}

/* ==================== 空闲任务钩子 ==================== */

/**
 * 空闲任务钩子：CPU没事干的时候自动调用
 * 可以用来做：
 * - 低功耗处理（进入睡眠模式）
 * - 系统监控（打印运行时间）
 * - 喂看门狗
 *
 * 注意：不能阻塞，不能调用可能阻塞的API
 */
void vApplicationIdleHook(void)
{
    static uint32_t last_print = 0;
    uint32_t now = xTaskGetTickCount();

    /* 每10秒打印一次系统运行时间 */
    if (now - last_print > pdMS_TO_TICKS(10000))
    {
        printf("[IDLE] System uptime: %lu seconds\r\n",
               now / configTICK_RATE_HZ);
        last_print = now;
    }
}
