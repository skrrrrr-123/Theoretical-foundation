/**
 * FreeRTOS UART 通信示例
 *
 * 功能：UART接收数据 → 处理 → UART发送回去
 *       同时有一个心跳任务定期打印系统状态
 *
 * 涉及知识点：
 * - 任务创建与优先级
 * - 队列通信
 * - 互斥锁保护共享资源
 * - 中断中使用队列（xQueueSendFromISR）
 */

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

/* ==================== 句柄 ==================== */
QueueHandle_t xUartRxQueue;       // UART接收队列
QueueHandle_t xProcessQueue;      // 处理后的数据队列
SemaphoreHandle_t xUartTxMutex;   // UART发送互斥锁

/* ==================== 任务函数声明 ==================== */
void vTaskUartRx(void *pvParameters);
void vTaskProcess(void *pvParameters);
void vTaskUartTx(void *pvParameters);
void vTaskHeartbeat(void *pvParameters);

/* ==================== 主函数 ==================== */
int main(void)
{
    /* 硬件初始化 */
    USART_Config();
    NVIC_Config();

    /* 创建接收队列，容量10个字节 */
    xUartRxQueue = xQueueCreate(10, sizeof(uint8_t));

    /* 创建处理队列，容量10个字节 */
    xProcessQueue = xQueueCreate(10, sizeof(uint8_t));

    /* 创建互斥锁，保护UART发送 */
    xUartTxMutex = xSemaphoreCreateMutex();

    /* 创建任务 */
    xTaskCreate(vTaskUartRx,   "UART_RX",   256, NULL, 3, NULL);  // 接收任务，优先级3
    xTaskCreate(vTaskProcess,  "Process",   256, NULL, 2, NULL);  // 处理任务，优先级2
    xTaskCreate(vTaskUartTx,   "UART_TX",   256, NULL, 1, NULL);  // 发送任务，优先级1
    xTaskCreate(vTaskHeartbeat,"Heartbeat", 256, NULL, 1, NULL);  // 心跳任务，优先级1

    /* 启动调度器 */
    vTaskStartScheduler();

    /* 正常不会跑到这里，如果到这里说明调度器启动失败 */
    while(1);
}

/* ==================== 中断服务函数 ==================== */

/**
 * UART中断：收到一个字节后，放进接收队列
 *
 * 注意：中断里必须用 xQueueSendFromISR，不能用 xQueueSend
 * 因为中断上下文不能调用可能阻塞的API
 */
void USART1_IRQHandler(void)
{
    uint8_t data;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
    {
        data = USART_ReceiveData(USART1);

        // 从ISR往队列里放数据，不会阻塞
        xQueueSendFromISR(xUartRxQueue, &data, &xHigherPriorityTaskWoken);

        // 如果有更高优先级任务被唤醒，触发上下文切换
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

/* ==================== 任务实现 ==================== */

/**
 * 接收任务：周期性打印心跳信息
 * 每2秒通过UART发送一次系统状态
 * 使用互斥锁保护UART发送，避免和其他任务的输出混在一起
 */
void vTaskHeartbeat(void *pvParameters)
{
    while(1)
    {
        xSemaphoreTake(xUartTxMutex, portMAX_DELAY);
        printf("[HEARTBEAT] System running...\r\n");
        xSemaphoreGive(xUartTxMutex);

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

/**
 * 处理任务：从接收队列取数据，处理后放入处理队列
 * 这里演示的是小写转大写
 * 如果收到换行符，触发一次批量发送
 */
void vTaskProcess(void *pvParameters)
{
    uint8_t raw_data;
    uint8_t processed_data;
    uint8_t buffer[64];
    uint8_t index = 0;

    while(1)
    {
        /* 阻塞等待数据，portMAX_DELAY表示一直等 */
        xQueueReceive(xUartRxQueue, &raw_data, portMAX_DELAY);

        /* 处理：小写转大写 */
        if (raw_data >= 'a' && raw_data <= 'z')
            processed_data = raw_data - 32;
        else
            processed_data = raw_data;

        /* 放入处理队列，发给发送任务 */
        xQueueSend(xProcessQueue, &processed_data, portMAX_DELAY);
    }
}

/**
 * 发送任务：从处理队列取数据，通过UART发出去
 * 使用互斥锁保护UART发送
 */
void vTaskUartTx(void *pvParameters)
{
    uint8_t data;

    while(1)
    {
        /* 阻塞等待处理后的数据 */
        xQueueReceive(xProcessQueue, &data, portMAX_DELAY);

        /* 拿锁，保护UART发送 */
        xSemaphoreTake(xUartTxMutex, portMAX_DELAY);

        USART_SendData(USART1, data);
        while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);

        /* 释放锁 */
        xSemaphoreGive(xUartTxMutex);
    }
}
