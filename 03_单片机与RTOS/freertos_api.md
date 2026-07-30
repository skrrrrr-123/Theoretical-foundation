# FreeRTOS API 函数详解与示例代码

> 本文档涵盖 FreeRTOS 所有常用 API 函数，每个函数都有详细的说明和示例代码。
> 基于 FreeRTOS v10.x 版本，适用于 STM32 平台。

---

## 目录

1. [任务管理](#1-任务管理)
2. [队列管理](#2-队列管理)
3. [信号量管理](#3-信号量管理)
4. [互斥锁管理](#4-互斥锁管理)
5. [事件组管理](#5-事件组管理)
6. [软件定时器](#6-软件定时器)
7. [任务通知](#7-任务通知)
8. [内存管理](#8-内存管理)
9. [临界区与中断](#9-临界区与中断)
10. [延时函数](#10-延时函数)
11. [队列集](#11-队列集)
12. [流缓冲区](#12-流缓冲区)
13. [消息缓冲区](#13-消息缓冲区)
14. [常用配置宏](#14-常用配置宏)

---

## 1. 任务管理

### 1.1 xTaskCreate - 创建任务

```c
BaseType_t xTaskCreate(
    TaskFunction_t pvTaskCode,      // 任务函数
    const char * const pcName,      // 任务名称
    const uint16_t usStackDepth,    // 堆栈大小（字）
    void *pvParameters,             // 任务参数
    UBaseType_t uxPriority,         // 任务优先级
    TaskHandle_t *pxCreatedTask     // 任务句柄
);
```

**示例：创建 LED 闪烁任务**

```c
#include "FreeRTOS.h"
#include "task.h"

// 任务句柄
TaskHandle_t LED_Task_Handle;

// 任务函数
void LED_Task(void *pvParameters)
{
    while (1)
    {
        HAL_GPIO_TogglePin(GPIOA, GPIO_Pin_5);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

int main(void)
{
    // 创建任务
    xTaskCreate(
        LED_Task,              // 任务函数
        "LED_Task",            // 任务名称
        128,                   // 堆栈大小（字）
        NULL,                  // 参数
        2,                     // 优先级
        &LED_Task_Handle       // 任务句柄
    );

    // 启动调度器
    vTaskStartScheduler();

    while (1);  // 不应该执行到这里
}
```

### 1.2 vTaskDelete - 删除任务

```c
void vTaskDelete(TaskHandle_t xTaskToDelete);
```

**示例：任务自我删除**

```c
void Temp_Task(void *pvParameters)
{
    // 执行一次性任务
    DoSomething();

    // 任务完成后自我删除
    vTaskDelete(NULL);  // NULL 表示删除自己
}

// 删除其他任务
void Delete_Other_Task(void)
{
    if (Other_Task_Handle != NULL)
    {
        vTaskDelete(Other_Task_Handle);
        Other_Task_Handle = NULL;
    }
}
```

### 1.3 vTaskDelay - 相对延时

```c
void vTaskDelay(const TickType_t xTicksToDelay);
```

**示例：周期性任务**

```c
void Periodic_Task(void *pvParameters)
{
    while (1)
    {
        // 执行任务
        Read_Sensor();

        // 延时 100ms
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
```

### 1.4 vTaskDelayUntil - 绝对延时

```c
void vTaskDelayUntil(TickType_t * const pxPreviousWakeTime,
                     const TickType_t xTimeIncrement);
```

**示例：精确周期任务**

```c
void Precise_Periodic_Task(void *pvParameters)
{
    TickType_t xLastWakeTime;

    // 初始化上次唤醒时间
    xLastWakeTime = xTaskGetTickCount();

    while (1)
    {
        // 执行任务
        Process_Data();

        // 精确延时 10ms（从上次唤醒开始算）
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(10));
    }
}
```

### 1.5 vTaskSuspend / vTaskResume - 挂起与恢复

```c
void vTaskSuspend(TaskHandle_t xTaskToSuspend);
void vTaskResume(TaskHandle_t xTaskToResume);
```

**示例：动态控制任务**

```c
TaskHandle_t Sensor_Task_Handle;

void Sensor_Task(void *pvParameters)
{
    while (1)
    {
        Read_Sensor();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void Control_Task(void *pvParameters)
{
    while (1)
    {
        if (Button_Pressed())
        {
            // 挂起传感器任务
            vTaskSuspend(Sensor_Task_Handle);
        }
        else
        {
            // 恢复传感器任务
            vTaskResume(Sensor_Task_Handle);
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
```

### 1.6 vTaskPrioritySet - 设置任务优先级

```c
void vTaskPrioritySet(TaskHandle_t xTask, UBaseType_t uxNewPriority);
```

**示例：动态调整优先级**

```c
void Emergency_Task(void *pvParameters)
{
    while (1)
    {
        if (Emergency_Detected())
        {
            // 提高自己优先级
            vTaskPrioritySet(NULL, configMAX_PRIORITIES - 1);
        }
        else
        {
            // 恢复正常优先级
            vTaskPrioritySet(NULL, 2);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
```

### 1.7 uxTaskPriorityGet - 获取任务优先级

```c
UBaseType_t uxTaskPriorityGet(const TaskHandle_t xTask);
```

### 1.8 eTaskGetState - 获取任务状态

```c
eTaskState eTaskGetState(TaskHandle_t xTask);
```

**任务状态说明：**

| 状态 | 说明 |
|------|------|
| `eRunning` | 运行中 |
| `eReady` | 就绪 |
| `eBlocked` | 阻塞 |
| `eSuspended` | 挂起 |
| `eDeleted` | 已删除 |

### 1.9 uxTaskGetStackHighWaterMark - 获取堆栈使用情况

```c
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t xTask);
```

**示例：检查堆栈溢出风险**

```c
void Monitor_Task(void *pvParameters)
{
    UBaseType_t stack_remaining;

    while (1)
    {
        stack_remaining = uxTaskGetStackHighWaterMark(NULL);

        if (stack_remaining < 20)
        {
            // 堆栈即将溢出！
            printf("Warning: Stack low! %d words remaining\r\n", stack_remaining);
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
```

### 1.10 vTaskList - 获取任务列表信息

```c
void vTaskList(char *pcWriteBuffer);
```

**示例：打印任务信息**

```c
void Print_Task_Info(void)
{
    char buffer[512];

    vTaskList(buffer);
    printf("Name\t\tState\tPrio\tStack\tNum\r\n");
    printf("--------------------------------\r\n");
    printf("%s\r\n", buffer);
}
```

**输出示例：**
```
Name            State   Prio    Stack   Num
------------------------------------------
LED_Task        R       2       100     1
UART_Task       B       3       85      2
IDLE            R       0       120     3 //空闲任务
```

### 1.11 vTaskGetRunTimeStats - 获取运行时间统计

```c
void vTaskGetRunTimeStats(char *pcWriteBuffer);
```

**前提：需要配置 `configGENERATE_RUN_TIME_STATS` 为 1**

---

## 2. 队列管理

### 2.1 xQueueCreate - 创建队列

```c
QueueHandle_t xQueueCreate(
    const UBaseType_t uxQueueLength,    // 队列长度
    const UBaseType_t uxItemSize        // 每个元素大小（字节）
);
```

**示例：创建整数队列**

```c
QueueHandle_t IntegerQueue;

void Queue_Init(void)
{
    // 创建长度为 10 的整数队列
    IntegerQueue = xQueueCreate(10, sizeof(int32_t));

    if (IntegerQueue == NULL)
    {
        // 创建失败
        Error_Handler();
    }
}
```

### 2.2 xQueueSend - 发送数据到队列

```c
BaseType_t xQueueSend(
    QueueHandle_t xQueue,
    const void * pvItemToQueue,
    TickType_t xTicksToWait
);
```

**示例：发送传感器数据**

```c
typedef struct {
    uint32_t timestamp;
    float temperature;
    float humidity;
} SensorData_t;

QueueHandle_t SensorQueue;//队列句柄

void Sensor_Task(void *pvParameters)
{
    SensorData_t data;

    while (1)
    {
        // 读取传感器
        data.timestamp = HAL_GetTick();
        data.temperature = Read_Temperature();
        data.humidity = Read_Humidity();

        // 发送到队列（等待最多 100ms）
        if (xQueueSend(SensorQueue, &data, pdMS_TO_TICKS(100)) != pdPASS)
        {
            // 队列满，发送失败
            printf("Queue full!\r\n");
        }

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}
```

### 2.3 xQueueReceive - 从队列接收数据

```c
BaseType_t xQueueReceive(
    QueueHandle_t xQueue,
    void * pvBuffer,
    TickType_t xTicksToWait
);
```

**示例：接收并处理数据**

```c
void Process_Task(void *pvParameters)
{
    SensorData_t receivedData;

    while (1)
        {
        // 从队列接收数据（阻塞等待）
        if (xQueueReceive(SensorQueue, &receivedData, portMAX_DELAY) == pdPASS)
        {
            // 处理接收到的数据
            printf("Temp: %.1f, Humi: %.1f\r\n",
                   receivedData.temperature,
                   receivedData.humidity);

            // 保存到存储
            Save_Data(&receivedData);
        }
    }
}
```

### 2.4 xQueueSendToFront - 发送到队列前端

```c
BaseType_t xQueueSendToFront(
    QueueHandle_t xQueue,
    const void * pvItemToQueue,
    TickType_t xTicksToWait
); //因为队列是后端进前端出
```

**示例：优先处理紧急消息**

```c
void Send_Urgent_Message(uint32_t msg_id)
{
    Message_t msg;
    msg.id = msg_id;
    msg.priority = HIGH_PRIORITY;

    // 发送到队列前端，优先处理
    xQueueSendToFront(MsgQueue, &msg, pdMS_TO_TICKS(100));
}
```

### 2.5 xQueuePeek - 查看队列数据（不取出）

```c
BaseType_t xQueuePeek(
    QueueHandle_t xQueue,
    void * pvBuffer,
    TickType_t xTicksToWait
);
```

**示例：查看但不取出**

```c
void Check_Queue_Status(void)
{
    SensorData_t data;

    // 查看队列是否有数据
    if (xQueuePeek(SensorQueue, &data, 0) == pdPASS)
    {
        printf("Next data: Temp=%.1f\r\n", data.temperature);
        // 数据还在队列中
    }
}
```

### 2.6 uxQueueMessagesWaiting - 获取队列中消息数量

```c
UBaseType_t uxQueueMessagesWaiting(const QueueHandle_t xQueue);
```

### 2.7 uxQueueSpacesAvailable - 获取队列剩余空间

```c
UBaseType_t uxQueueSpacesAvailable(const QueueHandle_t xQueue);
```

### 2.8 vQueueDelete - 删除队列

```c
void vQueueDelete(QueueHandle_t xQueue);
```

---

## 3. 信号量管理

### 3.1 xSemaphoreCreateBinary - 创建二值信号量

```c
SemaphoreHandle_t xSemaphoreCreateBinary(void);
```

**示例：任务同步**

```c
SemaphoreHandle_t BinarySemaphore;

void Init(void)
{
    BinarySemaphore = xSemaphoreCreateBinary(); //创建默认二值信号量为0，未触发
}

void ISR_Handler(void)
{
    // 中断中释放信号量
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xSemaphoreGiveFromISR(BinarySemaphore, &xHigherPriorityTaskWoken); //信号量变为1
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

void Wait_Task(void *pvParameters)
{
    while (1)
    {
        // 等待信号量
        if (xSemaphoreTake(BinarySemaphore, portMAX_DELAY) == pdPASS)
        {
            // 收到信号，执行任务
            Process_Event();
        }
    }
}
```

### 3.2 xSemaphoreCreateCounting - 创建计数信号量

```c
SemaphoreHandle_t xSemaphoreCreateCounting(
    UBaseType_t uxMaxCount, //最大计数量
    UBaseType_t uxInitialCount //初始化可用数量
);
```

**示例：资源管理（如缓冲区）**

```c
SemaphoreHandle_t BufferSemaphore;

void Init(void)
{
    // 创建计数信号量，最大 5 个资源，初始 5 个可用
    BufferSemaphore = xSemaphoreCreateCounting(5, 5);
}

void Use_Buffer(void)
{
    // 获取资源（等待最多 100ms）
    if (xSemaphoreTake(BufferSemaphore, pdMS_TO_TICKS(100)) == pdPASS)
    {
        // 使用缓冲区
        Write_To_Buffer();

        // 释放资源
        xSemaphoreGive(BufferSemaphore);
    }
    else
    {
        // 无可用资源
        printf("No buffer available!\r\n");
    }
}//give+1 take-1，当资源用完就会阻塞等待
```

### 3.3 xSemaphoreGive - 释放信号量

```c
BaseType_t xSemaphoreGive(SemaphoreHandle_t xSemaphore);
```

### 3.4 xSemaphoreTake - 获取信号量

```c
BaseType_t xSemaphoreTake(
    SemaphoreHandle_t xSemaphore,
    TickType_t xTicksToWait
);
```

### 3.5 xSemaphoreGiveFromISR - 从中断释放信号量

```c
BaseType_t xSemaphoreGiveFromISR(
    SemaphoreHandle_t xSemaphore,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

### 3.6 xSemaphoreTakeFromISR - 从中断获取信号量

```c
BaseType_t xSemaphoreTakeFromISR(
    SemaphoreHandle_t xSemaphore,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

---

## 4. 互斥锁管理

### 4.1 xSemaphoreCreateMutex - 创建互斥锁

```c
SemaphoreHandle_t xSemaphoreCreateMutex(void);
```

**示例：保护共享资源**

```c
SemaphoreHandle_t UART_Mutex;

void Init(void)
{
    UART_Mutex = xSemaphoreCreateMutex();
}

void UART_Print(const char *str)
{
    // 获取互斥锁
    if (xSemaphoreTake(UART_Mutex, pdMS_TO_TICKS(1000)) == pdPASS)
    {
        // 安全访问 UART
        printf("%s", str);

        // 释放互斥锁
        xSemaphoreGive(UART_Mutex);
    }
}

// 多个任务可以安全调用 UART_Print
void Task1(void *pvParameters)
{
    while (1)
    {
        UART_Print("Task1 message\r\n");
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void Task2(void *pvParameters)
{
    while (1)
    {
        UART_Print("Task2 message\r\n");
        vTaskDelay(pdMS_TO_TICKS(150));
    }
}
```

### 4.2 xSemaphoreCreateRecursiveMutex - 创建递归互斥锁

```c
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void);
```

**示例：递归调用保护**

```c
SemaphoreHandle_t RecursiveMutex;

void Init(void)
{
    RecursiveMutex = xSemaphoreCreateRecursiveMutex();
}

void Function_A(void)
{
    xSemaphoreTakeRecursive(RecursiveMutex, portMAX_DELAY);

    // 可以安全调用 Function_B
    Function_B();

    xSemaphoreGiveRecursive(RecursiveMutex);
}

void Function_B(void)
{
    xSemaphoreTakeRecursive(RecursiveMutex, portMAX_DELAY);

    // 递归获取成功，不会死锁
    Do_Something();

    xSemaphoreGiveRecursive(RecursiveMutex);
} //同一个任务可以多次获得同一把锁，只要释放的次数和获取的次数相同就行。
```

### 4.3 xSemaphoreTakeRecursive - 获取递归互斥锁

```c
BaseType_t xSemaphoreTakeRecursive(
    SemaphoreHandle_t xMutex,
    TickType_t xTicksToWait
);
```

### 4.4 xSemaphoreGiveRecursive - 释放递归互斥锁

```c
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t xMutex);
```

---

## 5. 事件组管理

### 5.1 xEventGroupCreate - 创建事件组

```c
EventGroupHandle_t xEventGroupCreate(void);
```

**示例：多事件同步**

```c
// 定义事件位
#define EVENT_SENSOR_READY    (1 << 0)
#define EVENT_NETWORK_OK      (1 << 1)
#define EVENT_STORAGE_OK      (1 << 2)
#define EVENT_ALL_READY       (EVENT_SENSOR_READY | EVENT_NETWORK_OK | EVENT_STORAGE_OK)

EventGroupHandle_t SystemEvents;

void Init(void)
{
    SystemEvents = xEventGroupCreate();
}

void Sensor_Task(void *pvParameters)
{
    // 初始化传感器
    Init_Sensor();

    // 设置事件位
    xEventGroupSetBits(SystemEvents, EVENT_SENSOR_READY);

    while (1)
    {
        // 正常工作
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void Network_Task(void *pvParameters)
{
    // 初始化网络
    Init_Network();

    // 设置事件位
    xEventGroupSetBits(SystemEvents, EVENT_NETWORK_OK);

    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void Main_Task(void *pvParameters)
{
    EventBits_t bits;

    // 等待所有事件都就绪
    bits = xEventGroupWaitBits(
        SystemEvents,
        EVENT_ALL_READY,
        pdTRUE,         // 清除事件位
        pdTRUE,         // 等待所有位
        portMAX_DELAY   // 永久等待
    );

    // 所有子系统就绪，并不会执行这一句，因为没有第三个标志位的函数
    printf("All systems ready!\r\n");

    while (1)
    {
        // 正常工作
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
```

### 5.2 xEventGroupSetBits - 设置事件位

```c
EventBits_t xEventGroupSetBits(
    EventGroupHandle_t xEventGroup,
    const EventBits_t uxBitsToSet
);
```

### 5.3 xEventGroupClearBits - 清除事件位

```c
EventBits_t xEventGroupClearBits(
    EventGroupHandle_t xEventGroup,
    const EventBits_t uxBitsToClear
);
```

### 5.4 xEventGroupWaitBits - 等待事件位

```c
EventBits_t xEventGroupWaitBits(
    EventGroupHandle_t xEventGroup,
    const EventBits_t uxBitsToWaitFor,
    const BaseType_t xClearOnExit,
    const BaseType_t xWaitForAllBits,
    TickType_t xTicksToWait
);
```

**参数说明：**

| 参数 | 说明 |
|------|------|
| `uxBitsToWaitFor` | 要等待的事件位 |
| `xClearOnExit` | pdTRUE = 退出时清除事件位 |
| `xWaitForAllBits` | pdTRUE = 等待所有位，pdFALSE = 等待任一位 |
| `xTicksToWait` | 超时时间 |

### 5.5 xEventGroupSetBitsFromISR - 从中断设置事件位

```c
BaseType_t xEventGroupSetBitsFromISR(
    EventGroupHandle_t xEventGroup,
    const EventBits_t uxBitsToSet,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

### 5.6 xEventGroupSync - 同步多个任务

```c
EventBits_t xEventGroupSync(
    EventGroupHandle_t xEventGroup,
    const EventBits_t uxBitsToSet,
    const EventBits_t uxBitsToWaitFor,
    TickType_t xTicksToWait
);
```

**示例：多任务同步点**

```c
#define SYNC_TASK1  (1 << 0)
#define SYNC_TASK2  (1 << 1)
#define SYNC_TASK3  (1 << 2)
#define SYNC_ALL    (SYNC_TASK1 | SYNC_TASK2 | SYNC_TASK3)

void Sync_Task1(void *pvParameters)
{
    // 执行一些工作
    Do_Work_1();

    // 同步点：等待所有任务完成
    xEventGroupSync(SyncEvents, SYNC_TASK1, SYNC_ALL, portMAX_DELAY);

    // 所有任务都到达同步点后继续
    Continue_Work();
}
```

---

## 6. 软件定时器

### 6.1 xTimerCreate - 创建软件定时器

```c
TimerHandle_t xTimerCreate(
    const char * const pcTimerName,
    const TickType_t xTimerPeriod,
    const UBaseType_t uxAutoReload,
    void * const pvTimerID,
    TimerCallbackFunction_t pxCallbackFunction
);
```

**示例：创建定时器**

```c
TimerHandle_t LED_Timer;
TimerHandle_t Sensor_Timer;

void LED_Timer_Callback(TimerHandle_t xTimer)
{
    // 定时器回调函数
    HAL_GPIO_TogglePin(GPIOA, GPIO_Pin_5);
}

void Sensor_Timer_Callback(TimerHandle_t xTimer)
{
    // 定时读取传感器
    Read_And_Send_Sensor_Data();
}

void Init(void)
{
    // 创建单次定时器（1秒后执行一次）
    LED_Timer = xTimerCreate(
        "LED_Timer",
        pdMS_TO_TICKS(1000),
        pdFALSE,           // 单次触发
        NULL,
        LED_Timer_Callback
    );

    // 创建自动重装载定时器（每 500ms 执行一次）
    Sensor_Timer = xTimerCreate(
        "Sensor_Timer",
        pdMS_TO_TICKS(500),
        pdTRUE,            // 自动重装载
        NULL,
        Sensor_Timer_Callback
    );
}
```

### 6.2 xTimerStart - 启动定时器

```c
BaseType_t xTimerStart(TimerHandle_t xTimer, TickType_t xTicksToWait);
```

**示例：启动定时器**

```c
void Start_Timers(void)
{
    xTimerStart(LED_Timer, 0);
    xTimerStart(Sensor_Timer, 0);
}
```

### 6.3 xTimerStop - 停止定时器

```c
BaseType_t xTimerStop(TimerHandle_t xTimer, TickType_t xTicksToWait);
```

### 6.4 xTimerReset - 重置定时器

```c
BaseType_t xTimerReset(TimerHandle_t xTimer, TickType_t xTicksToWait);
```

**示例：看门狗定时器**

```c
TimerHandle_t Watchdog_Timer;

void Watchdog_Callback(TimerHandle_t xTimer)
{
    // 超时，系统异常
    System_Error_Handler();
}

void Init(void)
{
    // 5秒超时的看门狗
    Watchdog_Timer = xTimerCreate(
        "Watchdog",
        pdMS_TO_TICKS(5000),
        pdFALSE,
        NULL,
        Watchdog_Callback
    );

    xTimerStart(Watchdog_Timer, 0);
}

void Feed_Watchdog(void)
{
    // 喂狗：重置定时器
    xTimerReset(Watchdog_Timer, 0);
}
```

### 6.5 xTimerChangePeriod - 修改定时器周期

```c
BaseType_t xTimerChangePeriod(
    TimerHandle_t xTimer,
    TickType_t xNewPeriod,
    TickType_t xTicksToWait
);
```

### 6.6 xTimerStartFromISR - 从中断启动定时器

```c
BaseType_t xTimerStartFromISR(
    TimerHandle_t xTimer,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

### 6.7 xTimerStopFromISR - 从中断停止定时器

```c
BaseType_t xTimerStopFromISR(
    TimerHandle_t xTimer,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

---

## 7. 任务通知

### 7.1 xTaskNotify - 发送任务通知

```c
BaseType_t xTaskNotify(
    TaskHandle_t xTaskToNotify,
    uint32_t ulValue,
    eNotifyAction eAction
);
```

**通知操作类型：**

| 类型 | 说明 |
|------|------|
| `eNoAction` | 仅更新通知状态，不发送值 |
| `eSetBits` | 设置通知值的指定位 |
| `eIncrement` | 通知值加 1 |
| `eSetValueWithOverwrite` | 覆盖通知值 |
| `eSetValueWithoutOverwrite` | 不覆盖（如果已有通知） |

**示例：任务间通知**

```c
TaskHandle_t Worker_Task_Handle;

void Worker_Task(void *pvParameters)
{
    uint32_t notificationValue;

    while (1)
    {
        // 等待通知
        if (xTaskNotifyWait(0, 0, &notificationValue, portMAX_DELAY) == pdPASS)
        {
            // 处理通知
            switch (notificationValue)
            {
                case 1:
                    Do_Action_1();
                    break;
                case 2:
                    Do_Action_2();
                    break;
                case 3:
                    Do_Action_3();
                    break;
            }
        }
    }
}

void Controller_Task(void *pvParameters)
{
    while (1)
    {
        if (Button_1_Pressed())
        {
            xTaskNotify(Worker_Task_Handle, 1, eSetValueWithOverwrite);
        }
        else if (Button_2_Pressed())
        {
            xTaskNotify(Worker_Task_Handle, 2, eSetValueWithOverwrite);
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
```

### 7.2 xTaskNotifyWait - 等待任务通知

```c
BaseType_t xTaskNotifyWait(
    uint32_t ulBitsToClearOnEntry,
    uint32_t ulBitsToClearOnExit,
    uint32_t *pulNotificationValue,
    TickType_t xTicksToWait
);
```

### 7.3 xTaskNotifyGive - 发送通知（简化版）

```c
void xTaskNotifyGive(TaskHandle_t xTaskToNotify);
```

**示例：二值信号量替代**

```c
TaskHandle_t ISR_Waiter_Handle;

void UART_ISR(void)
{
    // 中断中发送通知
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    vTaskNotifyGiveFromISR(ISR_Waiter_Handle, &xHigherPriorityTaskWoken);
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

void UART_Reader_Task(void *pvParameters)
{
    while (1)
    {
        // 等待通知（类似 xSemaphoreTake）
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        // 读取 UART 数据
        Read_UART_Data();
    }
}
```

### 7.4 ulTaskNotifyTake - 获取通知（简化版）

```c
uint32_t ulTaskNotifyTake(
    BaseType_t xClearCountOnExit,
    TickType_t xTicksToWait
);
```

### 7.5 xTaskNotifyFromISR - 从中断发送通知

```c
BaseType_t xTaskNotifyFromISR(
    TaskHandle_t xTaskToNotify,
    uint32_t ulValue,
    eNotifyAction eAction,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

### 7.6 xTaskNotifyGiveFromISR - 从中断发送通知（简化版）

```c
void vTaskNotifyGiveFromISR(
    TaskHandle_t xTaskToNotify,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

---

## 8. 内存管理

### 8.1 pvPortMalloc - 分配内存

```c
void *pvPortMalloc(size_t xSize);
```

**示例：动态分配缓冲区**

```c
void Create_Buffer(void)
{
    uint8_t *buffer;

    // 分配 1KB 缓冲区
    buffer = (uint8_t *)pvPortMalloc(1024);

    if (buffer != NULL)
    {
        // 使用缓冲区
        memset(buffer, 0, 1024);  //将buffer内容全部填充为0

        // ...

        // 使用完毕后释放
        vPortFree(buffer);
    }
}
```

### 8.2 vPortFree - 释放内存

```c
void vPortFree(void *pv);
```

### 8.3 xPortGetFreeHeapSize - 获取空闲堆大小

```c
size_t xPortGetFreeHeapSize(void);
```

**示例：监控内存使用**

```c
void Memory_Monitor_Task(void *pvParameters)
{
    size_t freeHeap;

    while (1)
    {
        freeHeap = xPortGetFreeHeapSize();

        printf("Free heap: %d bytes\r\n", freeHeap);

        if (freeHeap < 100)
        {
            printf("Warning: Low memory!\r\n");
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
```

### 8.4 xPortGetMinimumEverFreeHeapSize - 获取历史最小空闲堆大小

```c
size_t xPortGetMinimumEverFreeHeapSize(void);
```

### 8.5 pvPortRealloc - 重新分配内存

```c
void *pvPortRealloc(void *pv, size_t xSize);
```

---

## 9. 临界区与中断

### 9.1 taskENTER_CRITICAL - 进入临界区

```c
taskENTER_CRITICAL();
```

**示例：保护共享变量**

```c
volatile uint32_t shared_counter = 0;

void Task1(void *pvParameters)
{
    while (1)
    {
        taskENTER_CRITICAL();
        shared_counter++;
        taskEXIT_CRITICAL();

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void Task2(void *pvParameters)
{
    while (1)
    {
        taskENTER_CRITICAL();
        shared_counter += 2;
        taskEXIT_CRITICAL();

        vTaskDelay(pdMS_TO_TICKS(15));
    }
}
```

### 9.2 taskEXIT_CRITICAL - 退出临界区

```c
taskEXIT_CRITICAL();
```

### 9.3 taskDISABLE_INTERRUPTS - 禁用中断

```c
taskDISABLE_INTERRUPTS();
```

### 9.4 taskENABLE_INTERRUPTS - 使能中断

```c
taskENABLE_INTERRUPTS();
```

### 9.5 vPortEnterCritical / vPortExitCritical - 嵌套临界区

```c
void Nested_Critical_Section(void)
{
    vPortEnterCritical();  // 嵌套计数 +1

    // 可以再次进入
    vPortEnterCritical();  // 嵌套计数 +1

    // 临界区代码

    vPortExitCritical();   // 嵌套计数 -1
    vPortExitCritical();   // 嵌套计数 -1，此时才真正退出
}
```

---

## 10. 延时函数

### 10.1 vTaskDelay - 相对延时

```c
void vTaskDelay(const TickType_t xTicksToDelay);
```

**示例：**

```c
void Delay_Example(void)
{
    // 延时 100ms
    vTaskDelay(pdMS_TO_TICKS(100));

    // 延时 10 个 tick
    vTaskDelay(10);
}
```

### 10.2 vTaskDelayUntil - 绝对延时

```c
void vTaskDelayUntil(TickType_t * const pxPreviousWakeTime,
                     const TickType_t xTimeIncrement);
```

**示例：精确周期任务**

```c
void Precise_Loop(void)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();

    while (1)
    {
        // 执行工作
        Do_Work();

        // 精确延时 10ms
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(10));
    }
}
```

### 10.3 xTaskGetTickCount - 获取当前 tick 计数

```c
TickType_t xTaskGetTickCount(void);
```

### 10.4 xTaskGetTickCountFromISR - 从中断获取 tick 计数

```c
TickType_t xTaskGetTickCountFromISR(void); //时间片
```

### 10.5 pdMS_TO_TICKS - 毫秒转 tick

```c
#define pdMS_TO_TICKS(xTimeInMs) ((TickType_t)(((uint64_t)(xTimeInMs) * configTICK_RATE_HZ) / 1000U))
```

---

## 11. 队列集

### 11.1 xQueueCreateSet - 创建队列集

```c
QueueSetHandle_t xQueueCreateSet(const UBaseType_t uxEventQueueLength);
```

**示例：同时等待多个队列**

```c
QueueSetHandle_t QueueSet;
QueueHandle_t UART_Queue;
QueueHandle_t SPI_Queue;

void Init(void)
{
    // 创建队列
    UART_Queue = xQueueCreate(10, sizeof(uint8_t));
    SPI_Queue = xQueueCreate(10, sizeof(uint8_t));

    // 创建队列集
    QueueSet = xQueueCreateSet(20);

    // 将队列添加到队列集
    xQueueAddToSet(UART_Queue, QueueSet);
    xQueueAddToSet(SPI_Queue, QueueSet);
}

void Multi_Queue_Task(void *pvParameters)
{
    QueueSetMemberHandle_t activatedQueue;
    uint8_t data;

    while (1)
    {
        // 等待队列集中任意一个队列有数据
        activatedQueue = xQueueSelectFromSet(QueueSet, portMAX_DELAY);

        if (activatedQueue == UART_Queue)
        {
            xQueueReceive(UART_Queue, &data, 0);
            Process_UART_Data(data);
        }
        else if (activatedQueue == SPI_Queue)
        {
            xQueueReceive(SPI_Queue, &data, 0);
            Process_SPI_Data(data);
        }
    }
}
```

### 11.2 xQueueAddToSet - 将队列添加到队列集

```c
BaseType_t xQueueAddToSet(
    QueueSetMemberHandle_t xQueueOrSemaphore,
    QueueSetHandle_t xQueueSet
);
```

### 11.3 xQueueRemoveFromSet - 从队列集移除

```c
BaseType_t xQueueRemoveFromSet(
    QueueSetMemberHandle_t xQueueOrSemaphore,
    QueueSetHandle_t xQueueSet
);
```

### 11.4 xQueueSelectFromSet - 从队列集中选择

```c
QueueSetMemberHandle_t xQueueSelectFromSet(
    QueueSetHandle_t xQueueSet,
    const TickType_t xTicksToWait
);
```

---

## 12. 流缓冲区

### 12.1 xStreamBufferCreate - 创建流缓冲区

```c
StreamBufferHandle_t xStreamBufferCreate(
    size_t xBufferSizeBytes,
    size_t xTriggerLevelBytes
);
```

**示例：串口数据流**

```c
StreamBufferHandle_t UART_Stream;

void Init(void)
{
    // 创建 256 字节的流缓冲区，1 字节触发
    UART_Stream = xStreamBufferCreate(256, 1);
}

void UART_ISR(void)
{
    uint8_t data = UART_ReceiveData();

    // 中断中发送数据
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xStreamBufferSendFromISR(UART_Stream, &data, 1, &xHigherPriorityTaskWoken);
    portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
}

void UART_Process_Task(void *pvParameters)
{
    uint8_t buffer[32];
    size_t received;

    while (1)
    {
        // 接收数据
        received = xStreamBufferReceive(UART_Stream, buffer, sizeof(buffer), portMAX_DELAY);

        if (received > 0)
        {
            // 处理接收到的数据
            Process_UART_Data(buffer, received);
        }
    }
}
```

### 12.2 xStreamBufferSend - 发送数据到流缓冲区

```c
size_t xStreamBufferSend(
    StreamBufferHandle_t xStreamBuffer,
    const void *pvTxData,
    size_t xDataLengthBytes,
    TickType_t xTicksToWait
);
```

### 12.3 xStreamBufferReceive - 从流缓冲区接收数据

```c
size_t xStreamBufferReceive(
    StreamBufferHandle_t xStreamBuffer,
    void *pvRxData,
    size_t xBufferLengthBytes,
    TickType_t xTicksToWait
);
```

### 12.4 xStreamBufferSendFromISR - 从中断发送

```c
size_t xStreamBufferSendFromISR(
    StreamBufferHandle_t xStreamBuffer,
    const void *pvTxData,
    size_t xDataLengthBytes,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

### 12.5 xStreamBufferReceiveFromISR - 从中断接收

```c
size_t xStreamBufferReceiveFromISR(
    StreamBufferHandle_t xStreamBuffer,
    void *pvRxData,
    size_t xBufferLengthBytes,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

### 12.6 xStreamBufferBytesAvailable - 获取可用字节数

```c
size_t xStreamBufferBytesAvailable(StreamBufferHandle_t xStreamBuffer);
```

### 12.7 xStreamBufferIsEmpty - 检查是否为空

```c
BaseType_t xStreamBufferIsEmpty(StreamBufferHandle_t xStreamBuffer);
```

### 12.8 xStreamBufferIsFull - 检查是否已满

```c
BaseType_t xStreamBufferIsFull(StreamBufferHandle_t xStreamBuffer);
```

---

## 13. 消息缓冲区

### 13.1 xMessageBufferCreate - 创建消息缓冲区

```c
MessageBufferHandle_t xMessageBufferCreate(size_t xBufferSizeBytes);
```

**示例：定长消息传递**

```c
typedef struct {
    uint16_t id;
    uint8_t data[8];
    uint8_t length;
} CAN_Message_t;

MessageBufferHandle_t CAN_MsgBuffer;

void Init(void)
{
    CAN_MsgBuffer = xMessageBufferCreate(sizeof(CAN_Message_t) * 10);
}

void CAN_ISR(void)
{
    CAN_Message_t msg;

    // 读取 CAN 消息
    CAN_Receive_Message(&msg);

    // 发送到消息缓冲区
    xMessageBufferSendFromISR(CAN_MsgBuffer, &msg, sizeof(CAN_Message_t), NULL);
}

void CAN_Process_Task(void *pvParameters)
{
    CAN_Message_t msg;

    while (1)
    {
        // 接收消息
        if (xMessageBufferReceive(CAN_MsgBuffer, &msg, sizeof(CAN_Message_t), portMAX_DELAY) > 0)
        {
            // 处理 CAN 消息
            Process_CAN_Message(&msg);
        }
    }
}
```

### 13.2 xMessageBufferSend - 发送消息

```c
size_t xMessageBufferSend(
    MessageBufferHandle_t xMessageBuffer,
    const void *pvTxData,
    size_t xDataLengthBytes,
    TickType_t xTicksToWait
);
```

### 13.3 xMessageBufferReceive - 接收消息

```c
size_t xMessageBufferReceive(
    MessageBufferHandle_t xMessageBuffer,
    void *pvRxData,
    size_t xBufferLengthBytes,
    TickType_t xTicksToWait
);
```

### 13.4 xMessageBufferSendFromISR - 从中断发送

```c
size_t xMessageBufferSendFromISR(
    MessageBufferHandle_t xMessageBuffer,
    const void *pvTxData,
    size_t xDataLengthBytes,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

### 13.5 xMessageBufferReceiveFromISR - 从中断接收

```c
size_t xMessageBufferReceiveFromISR(
    MessageBufferHandle_t xMessageBuffer,
    void *pvRxData,
    size_t xBufferLengthBytes,
    BaseType_t *pxHigherPriorityTaskWoken
);
```

---

## 14. 常用配置宏

### 14.1 FreeRTOSConfig.h 常用配置

```c
/* 基本配置 */
#define configUSE_PREEMPTION                    1       // 使用抢占式调度
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 1       // 使用硬件优化的任务选择
#define configUSE_TICKLESS_IDLE                 0       // 不使用 tickless 空闲
#define configCPU_CLOCK_HZ                      72000000 // CPU 时钟频率
#define configTICK_RATE_HZ                      1000    // tick 频率（1KHz = 1ms）
#define configMAX_PRIORITIES                    5       // 最大优先级数
#define configMINIMAL_STACK_SIZE                128     // 最小堆栈大小（字）
#define configMAX_TASK_NAME_LEN                 16      // 任务名称最大长度
#define configUSE_16_BIT_TICKS                  0       // 使用 32 位 tick
#define configIDLE_SHOULD_YIELD                 1       // 空闲任务让出 CPU

/* 内存配置 */
#define configSUPPORT_STATIC_ALLOCATION         1       // 支持静态分配
#define configSUPPORT_DYNAMIC_ALLOCATION        1       // 支持动态分配
#define configTOTAL_HEAP_SIZE                   10240   // 堆大小（字节）

/* 同步配置 */
#define configUSE_MUTEXES                       1       // 使用互斥锁
#define configUSE_RECURSIVE_MUTEXES             1       // 使用递归互斥锁
#define configUSE_COUNTING_SEMAPHORES           1       // 使用计数信号量
#define configQUEUE_REGISTRY_SIZE               8       // 队列注册表大小

/* 软件定时器配置 */
#define configUSE_TIMERS                        1       // 使用软件定时器
#define configTIMER_TASK_PRIORITY               3       // 定时器任务优先级
#define configTIMER_QUEUE_LENGTH                10      // 定时器队列长度
#define configTIMER_TASK_STACK_DEPTH            256     // 定时器任务堆栈深度

/* 任务通知配置 */
#define configUSE_TASK_NOTIFICATIONS            1       // 使用任务通知
#define configTASK_NOTIFICATION_ARRAY_ENTRIES   1       // 通知数组大小

/* 统计配置 */
#define configGENERATE_RUN_TIME_STATS           0       // 不生成运行时间统计
#define configUSE_TRACE_FACILITY                1       // 使用追踪功能
#define configUSE_STATS_FORMATTING_FUNCTIONS    1       // 使用统计格式化函数

/* 协程配置（不常用） */
#define configUSE_CO_ROUTINES                   0       // 不使用协程
#define configMAX_CO_ROUTINE_PRIORITIES         2       // 协程最大优先级

/* 中断优先级配置 */
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY         15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY    5
#define configKERNEL_INTERRUPT_PRIORITY                 (configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY            (configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS))

/* 断言配置 */
#define configASSERT(x) if ((x) == 0) { taskDISABLE_INTERRUPTS(); for(;;); }

/* API 函数包含 */
#define INCLUDE_vTaskPrioritySet                1
#define INCLUDE_uxTaskPriorityGet               1
#define INCLUDE_vTaskDelete                     1
#define INCLUDE_vTaskSuspend                    1
#define INCLUDE_xResumeFromISR                  1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_xTaskGetCurrentTaskHandle       1
#define INCLUDE_uxTaskGetStackHighWaterMark     1
#define INCLUDE_eTaskGetState                   1
#define INCLUDE_xTimerPendFunctionCall          1
#define INCLUDE_xTaskAbortDelay                 1
#define INCLUDE_xTaskGetHandle                  1
```

### 14.2 内存分配方案

```c
/* heap_1.c - 最简单，只能分配不能释放 */
/* heap_2.c - 可以分配和释放，但不合并碎片 */
/* heap_3.c - 使用标准库 malloc/free */
/* heap_4.c - 可以合并相邻空闲块（推荐） */
/* heap_5.c - 支持多个不连续内存区域 */

/* 选择 heap_4 */
#define configUSE_HEAP4  1
```

---

## 附录：常用技巧

### 1. 任务优先级规划

```c
/*
 * 优先级规划建议：
 *
 * 优先级 0：空闲任务（系统自动创建）
 * 优先级 1：低优先级任务（日志、统计）
 * 优先级 2：普通任务（传感器读取）
 * 优先级 3：中等任务（数据处理）
 * 优先级 4：高优先级任务（通信）
 * 优先级 5：最高优先级（紧急处理）
 *
 * 注意：不要使用 configMAX_PRIORITIES - 1
 *       这个保留给系统任务
 */
```

### 2. 堆栈大小计算

```c
/*
 * 堆栈大小估算：
 *
 * 1. 任务函数局部变量大小
 * 2. 函数调用深度 × 每层栈帧大小
 * 3. 中断嵌套时的额外开销
 *
 * 建议：
 * - 先设置较大的值（如 256 字）
 * - 使用 uxTaskGetStackHighWaterMark() 监控
 * - 根据实际使用调整
 */
```

### 3. 常见错误

```c
/* 错误 1：在中断中使用阻塞 API */
void ISR_Handler(void)
{
    // 错误！不能在中断中阻塞
    xQueueSend(Queue, &data, portMAX_DELAY);

    // 正确！使用 FromISR 版本
    xQueueSendFromISR(Queue, &data, NULL);
}

/* 错误 2：忘记检查返回值 */
void Task(void *pvParameters)
{
    // 错误！不检查返回值
    xQueueReceive(Queue, &data, portMAX_DELAY);

    // 正确！检查返回值
    if (xQueueReceive(Queue, &data, portMAX_DELAY) == pdPASS)
    {
        // 处理数据
    }
}

/* 错误 3：临界区过长 */
void Task(void *pvParameters)
{
    taskENTER_CRITICAL();
    // 错误！临界区太长，影响实时性
    Long_Function();
    taskEXIT_CRITICAL();

    // 正确！只保护关键代码
    taskENTER_CRITICAL();
    shared_variable++;
    taskEXIT_CRITICAL();
}
```

---

*最后更新：2026-05-31*
