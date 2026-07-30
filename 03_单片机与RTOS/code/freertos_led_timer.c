/**
 * FreeRTOS 按键控制LED + 软件定时器示例
 *
 * 功能：
 * - 按键按下，LED亮起
 * - LED亮5秒后自动熄灭
 * - 5秒内再次按下，重新计时
 * - 串口打印LED状态变化
 *
 * 涉及知识点：
 * - 二值信号量（中断通知任务）
 * - 软件定时器
 * - 任务通知（轻量级通信）
 */

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "timers.h"

/* ==================== 引脚定义 ==================== */
#define LED_PIN     GPIO_Pin_13
#define LED_PORT    GPIOC
#define KEY_PIN     GPIO_Pin_0
#define KEY_PORT    GPIOA

/* ==================== 句柄 ==================== */
SemaphoreHandle_t xKeySem;        // 按键信号量
TimerHandle_t xLedTimer;          // LED自动熄灭定时器
TaskHandle_t xUartTaskHandle;     // 串口任务句柄（用于任务通知）

/* ==================== 全局变量 ==================== */
volatile uint8_t led_state = 0;   // 0:灭  1:亮

/* ==================== 任务函数声明 ==================== */
void vTaskLed(void *pvParameters);
void vTaskUart(void *pvParameters);

/* ==================== 主函数 ==================== */
int main(void)
{
    /* 硬件初始化 */
    LED_Config();
    KEY_Config();
    USART_Config();

    /* 创建二值信号量，初始状态为"空" */
    xKeySem = xSemaphoreCreateBinary();

    /* 创建软件定时器，周期5秒，单次触发 */
    xLedTimer = xTimerCreate(
        "LedTimer",                         // 名字
        pdMS_TO_TICKS(5000),                // 周期：5000ms
        pdFALSE,                            // pdFALSE = 单次定时器（不自动重载）
        NULL,                               // 定时器ID，这里不用
        vLedTimerCallback                   // 超时回调函数
    );

    /* 创建任务 */
    xTaskCreate(vTaskLed,  "LED",   256, NULL, 2, NULL);
    xTaskCreate(vTaskUart, "UART",  256, NULL, 1, &xUartTaskHandle);

    /* 启动调度器 */
    vTaskStartScheduler();

    while(1);
}

/* ==================== 中断服务函数 ==================== */

/**
 * 按键外部中断：按下时释放信号量
 */
void EXTI0_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if (EXTI_GetITStatus(EXTI_Line0) != RESET)
    {
        /* 释放信号量，通知LED任务 */
        xSemaphoreGiveFromISR(xKeySem, &xHigherPriorityTaskWoken);

        /* 清除中断标志 */
        EXTI_ClearITPendingBit(EXTI_Line0);

        /* 触发上下文切换 */
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

/* ==================== 软件定时器回调 ==================== */

/**
 * 定时器超时回调：关闭LED
 * 注意：这个函数运行在定时器服务任务的上下文中，不是中断
 * 所以可以调用普通API，但不要阻塞太久
 */
void vLedTimerCallback(TimerHandle_t xTimer)
{
    /* 关闭LED */
    GPIO_SetBits(LED_PORT, LED_PIN);    // 假设低电平点亮
    led_state = 0;

    /* 通过任务通知，告诉串口任务LED已关闭 */
    xTaskNotify(xUartTaskHandle, 0, eNoAction);
}

/* ==================== 任务实现 ==================== */

/**
 * LED任务：等待按键信号量，控制LED和定时器
 */
void vTaskLed(void *pvParameters)
{
    while(1)
    {
        /* 阻塞等待按键信号量 */
        xSemaphoreTake(xKeySem, portMAX_DELAY);

        /* 开启LED */
        GPIO_ResetBits(LED_PORT, LED_PIN);  // 低电平点亮
        led_state = 1;

        /* 启动或重启5秒定时器 */
        if (xTimerIsTimerActive(xLedTimer) != pdFALSE)
        {
            /* 定时器正在运行，重置它（重新计5秒） */
            xTimerReset(xLedTimer, portMAX_DELAY);
        }
        else
        {
            /* 定时器没在运行，启动它 */
            xTimerStart(xLedTimer, portMAX_DELAY);
        }
    }
}

/**
 * 串口任务：等待任务通知，打印状态
 * 使用任务通知代替队列，更轻量
 */
void vTaskUart(void *pvParameters)
{
    uint32_t ulNotificationValue;

    while(1)
    {
        /* 阻塞等待任务通知 */
        ulNotificationValue = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        /* 收到通知，打印LED已关闭 */
        printf("[LED] Auto off after 5 seconds\r\n");
    }
}
