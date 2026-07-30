# STM32 标准库外设详解与示例代码

> 本文档涵盖 STM32 标准库所有常用外设，每个外设都有详细的配置说明和示例代码。
> 基于 STM32F103 系列，其他系列类似。

---

## 目录

1. [GPIO - 通用输入输出](#1-gpio---通用输入输出)
2. [USART - 串口通信](#2-usart---串口通信)
3. [TIM - 基本定时器](#3-tim---基本定时器)
4. [PWM - 脉冲宽度调制](#4-pwm---脉冲宽度调制)
5. [ADC - 模数转换](#5-adc---模数转换)
6. [DAC - 数模转换](#6-dac---数模转换)
7. [SPI - 串行外设接口](#7-spi---串行外设接口)
8. [I2C - 两线式串行总线](#8-i2c---两线式串行总线)
9. [CAN - 控制器局域网](#9-can---控制器局域网)
10. [DMA - 直接内存访问](#10-dma---直接内存访问)
11. [RTC - 实时时钟](#11-rtc---实时时钟)
12. [IWDG - 独立看门狗](#12-iwdg---独立看门狗)
13. [WWDG - 窗口看门狗](#13-wwdg---窗口看门狗)
14. [EXTI - 外部中断](#14-exti---外部中断)
15. [SysTick - 系统滴答定时器](#15-systick---系统滴答定时器)

---

## 1. GPIO - 通用输入输出

### 1.1 GPIO 模式说明

| 模式 | 说明 | 应用场景 |
|------|------|----------|
| `GPIO_Mode_AIN` | 模拟输入 | ADC 输入 |
| `GPIO_Mode_IN_FLOATING` | 浮空输入 | 外部信号输入 |
| `GPIO_Mode_IPD` | 下拉输入 | 按键检测（按下为高） |
| `GPIO_Mode_IPU` | 上拉输入 | 按键检测（按下为低） |
| `GPIO_Mode_Out_OD` | 开漏输出 | I2C、需要外部上拉 |
| `GPIO_Mode_Out_PP` | 推挽输出 | LED、继电器控制 |
| `GPIO_Mode_AF_OD` | 复用开漏 | I2C 复用功能 |
| `GPIO_Mode_AF_PP` | 复用推挽 | SPI、USART 复用功能 |

### 1.2 GPIO 输出示例（LED 控制）

```c
#include "stm32f10x.h"

#define LED_PIN     GPIO_Pin_5
#define LED_PORT    GPIOA

void LED_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    // 使能 GPIOA 时钟
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 GPIO
    GPIO_InitStruct.GPIO_Pin = LED_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;    // 推挽输出
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(LED_PORT, &GPIO_InitStruct);

    // 初始状态：LED 关闭
    GPIO_ResetBits(LED_PORT, LED_PIN);
}

void LED_On(void)
{
    GPIO_SetBits(LED_PORT, LED_PIN);
}

void LED_Off(void)
{
    GPIO_ResetBits(LED_PORT, LED_PIN);
}

void LED_Toggle(void)
{
    if (GPIO_ReadOutputDataBit(LED_PORT, LED_PIN))
    {
        GPIO_ResetBits(LED_PORT, LED_PIN);
    }
    else
    {
        GPIO_SetBits(LED_PORT, LED_PIN);
    }
}

int main(void)
{
    SystemInit();
    LED_Init();

    while (1)
    {
        LED_Toggle();
        Delay_ms(500);
    }
}
```

### 1.3 GPIO 输入示例（按键检测）

```c
#include "stm32f10x.h"

#define BUTTON_PIN     GPIO_Pin_0
#define BUTTON_PORT    GPIOA

void Button_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    GPIO_InitStruct.GPIO_Pin = BUTTON_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;    // 上拉输入
    GPIO_Init(BUTTON_PORT, &GPIO_InitStruct);
}

uint8_t Button_IsPressed(void)
{
    // 按键按下为低电平（因为上拉）
    if (GPIO_ReadInputDataBit(BUTTON_PORT, BUTTON_PIN) == Bit_RESET)
    {
        Delay_ms(20);  // 消抖
        if (GPIO_ReadInputDataBit(BUTTON_PORT, BUTTON_PIN) == Bit_RESET)
        {
            while (GPIO_ReadInputDataBit(BUTTON_PORT, BUTTON_PIN) == Bit_RESET);
            return 1;
        }
    }
    return 0;
}

int main(void)
{
    SystemInit();
    Button_Init();
    LED_Init();

    while (1)
    {
        if (Button_IsPressed())
        {
            LED_Toggle();
        }
    }
}
```

---

## 2. USART - 串口通信

### 2.1 USART 参数说明

| 参数 | 说明 | 常用值 |
|------|------|--------|
| 波特率 | 数据传输速率 | 9600, 115200 |
| 数据位 | 每帧数据位数 | 8, 9 |
| 停止位 | 停止位位数 | 1, 2 |
| 校验位 | 奇偶校验 | None, Even, Odd |

### 2.2 USART 初始化示例

```c
#include "stm32f10x.h"

void USART1_Init(uint32_t baudrate)
{
    GPIO_InitTypeDef GPIO_InitStruct;
    USART_InitTypeDef USART_InitStruct;

    // 使能时钟
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1 | RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 TX 引脚 (PA9)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_9;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;       // 复用推挽
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置 RX 引脚 (PA10)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_10;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IN_FLOATING; // 浮空输入
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置 USART 参数
    USART_InitStruct.USART_BaudRate = baudrate;
    USART_InitStruct.USART_WordLength = USART_WordLength_8b;    // 8 位数据
    USART_InitStruct.USART_StopBits = USART_StopBits_1;         // 1 位停止位
    USART_InitStruct.USART_Parity = USART_Parity_No;            // 无校验
    USART_InitStruct.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStruct.USART_Mode = USART_Mode_Tx | USART_Mode_Rx; // 收发模式
    USART_Init(USART1, &USART_InitStruct);

    // 使能 USART
    USART_Cmd(USART1, ENABLE);
}
```

### 2.3 USART 发送数据

```c
// 发送单个字符
void USART1_SendChar(char ch)
{
    USART_SendData(USART1, ch);
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET); //死循环等标志位
}

// 发送字符串
void USART1_SendString(char *str)
{
    while (*str)
    {
        USART1_SendChar(*str++);
    }
}

// 发送数字
void USART1_SendNumber(int32_t num)
{
    char buf[12];
    sprintf(buf, "%d", num);//将数字转化为字符串存放到buf内，然后发送字节
    USART1_SendString(buf);
}
```

### 2.4 USART 接收数据（中断方式）

```c
volatile char received_char;

void USART1_Init_Interrupt(uint32_t baudrate)
{
    NVIC_InitTypeDef NVIC_InitStruct;

    // ... USART 初始化代码 ...

    // 使能接收中断
    USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);

    // 配置 NVIC
    NVIC_InitStruct.NVIC_IRQChannel = USART1_IRQn;
    NVIC_InitStruct.NVIC_IRQChannelPreemptionPriority = 0;
    NVIC_InitStruct.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStruct.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStruct);
}

// 中断处理函数
void USART1_IRQHandler(void)
{
    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
    {
        received_char = USART_ReceiveData(USART1);

        // 回显接收到的数据
        USART_SendData(USART1, received_char);
    }
}
```

### 2.5 printf 重定向

```c
#include <stdio.h>

// 重定向 printf 到 USART1
int fputc(int ch, FILE *f)
{
    USART_SendData(USART1, (uint8_t)ch);
    while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
    return ch;
}

// 使用示例
int main(void)
{
    USART1_Init(115200);

    printf("Hello, STM32!\r\n");
    printf("Value: %d\r\n", 12345);

    while (1);
}
```

---

## 3. TIM - 基本定时器

### 3.1 定时器时钟配置

```c
void TIM2_Init(void)
{
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    NVIC_InitTypeDef NVIC_InitStructure;

    // 使能 TIM2 时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

    /*
     * 定时时间计算：
     * 定时器时钟 = 72MHz
     * 预分频器 = 72 - 1 = 71
     * 计数频率 = 72MHz / 72 = 1MHz (1us 计数一次)
     *
     * 自动重装载值 = 1000 - 1 = 999
     * 定时时间 = 1000 × 1us = 1ms
     */
    TIM_TimeBaseStructure.TIM_Prescaler = 71;
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = 999;
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(TIM2, &TIM_TimeBaseStructure);

    // 配置 NVIC
    NVIC_InitStructure.NVIC_IRQChannel = TIM2_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    // 使能更新中断
    TIM_ITConfig(TIM2, TIM_IT_Update, ENABLE);

    // 启动定时器
    TIM_Cmd(TIM2, ENABLE);
}

// 中断处理函数
void TIM2_IRQHandler(void)
{
    if (TIM_GetITStatus(TIM2, TIM_IT_Update) != RESET)
    {
        TIM_ClearITPendingBit(TIM2, TIM_IT_Update);

        // 定时任务（每 1ms 执行一次）
        // ...
    }
}
```

### 3.2 输入捕获示例

```c
void TIM3_InputCapture_Init(void)
{
    TIM_ICInitTypeDef TIM_ICInitStructure;
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    GPIO_InitTypeDef GPIO_InitStruct;
    NVIC_InitTypeDef NVIC_InitStructure;

    // 使能时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 GPIO (PA6)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_6;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 定时器基本配置
    TIM_TimeBaseStructure.TIM_Prescaler = 71;              // 1us 计数一次
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = 0xFFFF;             // 最大值
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM3, &TIM_TimeBaseStructure);

    // 输入捕获配置
    TIM_ICInitStructure.TIM_Channel = TIM_Channel_1;
    TIM_ICInitStructure.TIM_ICPolarity = TIM_ICPolarity_Rising;
    TIM_ICInitStructure.TIM_ICSelection = TIM_ICSelection_DirectTI;
    TIM_ICInitStructure.TIM_ICPrescaler = TIM_ICPSC_DIV1;
    TIM_ICInitStructure.TIM_ICFilter = 0;
    TIM_ICInit(TIM3, &TIM_ICInitStructure);

    // NVIC 配置
    NVIC_InitStructure.NVIC_IRQChannel = TIM3_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    // 使能捕获中断
    TIM_ITConfig(TIM3, TIM_IT_CC1, ENABLE);
    TIM_Cmd(TIM3, ENABLE);
}

volatile uint32_t capture_value = 0;

void TIM3_IRQHandler(void)
{
    if (TIM_GetITStatus(TIM3, TIM_IT_CC1) != RESET)
    {
        TIM_ClearITPendingBit(TIM3, TIM_IT_CC1);
        capture_value = TIM_GetCapture1(TIM3);
        TIM_SetCounter(TIM3, 0);
    }
}
```

---

## 4. PWM - 脉冲宽度调制

### 4.1 PWM 初始化

```c
void TIM3_PWM_Init(void)
{
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    TIM_OCInitTypeDef TIM_OCInitStructure;
    GPIO_InitTypeDef GPIO_InitStruct;

    // 使能时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 GPIO (PA6 - TIM3_CH1)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_6;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 定时器基本配置
    /*
     * PWM 频率 = 72MHz / (71+1) / (999+1) = 1KHz
     */
    TIM_TimeBaseStructure.TIM_Prescaler = 71;
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = 999;
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM3, &TIM_TimeBaseStructure);

    // PWM 模式配置
    TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
    TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
    TIM_OCInitStructure.TIM_Pulse = 0;                    // 初始占空比 0%
    TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
    TIM_OC1Init(TIM3, &TIM_OCInitStructure);

    // 使能预装载
    TIM_OC1PreloadConfig(TIM3, TIM_OCPreload_Enable);
    TIM_ARRPreloadConfig(TIM3, ENABLE);

    // 启动定时器
    TIM_Cmd(TIM3, ENABLE);
}

// 设置占空比（0~999）
void PWM_SetDutyCycle(uint16_t duty)
{
    if (duty > 999) duty = 999;
    TIM_SetCompare1(TIM3, duty);
}
```

### 4.2 呼吸灯示例

```c
int main(void)
{
    SystemInit();
    TIM3_PWM_Init();

    uint16_t brightness = 0;
    int8_t direction = 1;

    while (1)
    {
        brightness += direction * 5;

        if (brightness >= 999)
        {
            brightness = 999;
            direction = -1;
        }
        else if (brightness == 0)
        {
            direction = 1;
        }

        PWM_SetDutyCycle(brightness);
        Delay_ms(10);
    }
}
```

### 4.3 舵机控制示例

```c
/*
 * 舵机需要 50Hz PWM（周期 20ms）
 * - 0°：脉宽 0.5ms，CCR = 999
 * - 90°：脉宽 1.5ms，CCR = 2999
 * - 180°：脉宽 2.5ms，CCR = 4999
 */

void Servo_Init(void)
{
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    TIM_OCInitTypeDef TIM_OCInitStructure;
    GPIO_InitTypeDef GPIO_InitStruct;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_6;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 50Hz PWM
    TIM_TimeBaseStructure.TIM_Prescaler = 71;
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = 19999;  // 20ms
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM3, &TIM_TimeBaseStructure);

    TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
    TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
    TIM_OCInitStructure.TIM_Pulse = 2999;  // 90°
    TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
    TIM_OC1Init(TIM3, &TIM_OCInitStructure);

    TIM_OC1PreloadConfig(TIM3, TIM_OCPreload_Enable);
    TIM_ARRPreloadConfig(TIM3, ENABLE);
    TIM_Cmd(TIM3, ENABLE);
}

// 设置舵机角度（0~180°）
void Servo_SetAngle(uint8_t angle)
{
    // 将角度映射到 CCR 值
    uint16_t ccr = 999 + (angle * 4000 / 180);
    TIM_SetCompare1(TIM3, ccr);
}
```

---

## 5. ADC - 模数转换

### 5.1 单通道 ADC 初始化

```c
void ADC1_Init(void)
{
    ADC_InitTypeDef ADC_InitStruct;
    GPIO_InitTypeDef GPIO_InitStruct;

    // 使能时钟
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1 | RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 ADC 时钟（不能超过 14MHz）
    RCC_ADCCLKConfig(RCC_PCLK2_Div6);  // 72MHz / 6 = 12MHz

    // 配置 GPIO (PA0 - ADC1_CH0)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_0;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AIN;  // 模拟输入
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // ADC 配置
    ADC_InitStruct.ADC_Mode = ADC_Mode_Independent;
    ADC_InitStruct.ADC_ScanConvMode = DISABLE;
    ADC_InitStruct.ADC_ContinuousConvMode = DISABLE;
    ADC_InitStruct.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
    ADC_InitStruct.ADC_DataAlign = ADC_DataAlign_Right;
    ADC_InitStruct.ADC_NbrOfChannel = 1;
    ADC_Init(ADC1, &ADC_InitStruct);

    // 使能 ADC
    ADC_Cmd(ADC1, ENABLE);

    // ADC 校准（重要！）
    ADC_ResetCalibration(ADC1);
    while (ADC_GetResetCalibrationStatus(ADC1));
    ADC_StartCalibration(ADC1);
    while (ADC_GetCalibrationStatus(ADC1));
}

// 读取 ADC 值
uint16_t ADC1_Read(uint8_t channel)
{
    // 配置通道
    ADC_RegularChannelConfig(ADC1, channel, 1, ADC_SampleTime_239Cycles5);

    // 开始转换
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);

    // 等待转换完成
    while (!ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC));

    // 返回结果
    return ADC_GetConversionValue(ADC1);
}

// 读取电压值（单位：mV）
uint16_t ADC1_ReadVoltage(uint8_t channel)
{
    uint16_t adc_value = ADC1_Read(channel);
    return (adc_value * 3300) / 4096;  // 12位ADC，3.3V参考
}
```

### 5.2 多通道 ADC 扫描

```c
#define ADC_CHANNELS  3

volatile uint16_t adc_buffer[ADC_CHANNELS];

void ADC1_Scan_Init(void)
{
    ADC_InitTypeDef ADC_InitStruct;
    DMA_InitTypeDef DMA_InitStruct;
    GPIO_InitTypeDef GPIO_InitStruct;

    // 使能时钟
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1 | RCC_APB2Periph_GPIOA, ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);

    // 配置 GPIO (PA0, PA1, PA2)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_2;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置 DMA，adc一般搭配dma
    DMA_InitStruct.DMA_PeripheralBaseAddr = (uint32_t)&ADC1->DR;
    DMA_InitStruct.DMA_MemoryBaseAddr = (uint32_t)adc_buffer;
    DMA_InitStruct.DMA_DIR = DMA_DIR_PeripheralSRC;
    DMA_InitStruct.DMA_BufferSize = ADC_CHANNELS;
    DMA_InitStruct.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
    DMA_InitStruct.DMA_MemoryInc = DMA_MemoryInc_Enable;
    DMA_InitStruct.DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord;
    DMA_InitStruct.DMA_MemoryDataSize = DMA_MemoryDataSize_HalfWord;
    DMA_InitStruct.DMA_Mode = DMA_Mode_Circular;
    DMA_InitStruct.DMA_Priority = DMA_Priority_High;
    DMA_InitStruct.DMA_M2M = DMA_M2M_Disable;
    DMA_Init(DMA1_Channel1, &DMA_InitStruct);
    DMA_Cmd(DMA1_Channel1, ENABLE);

    // ADC 配置
    ADC_InitStruct.ADC_Mode = ADC_Mode_Independent;
    ADC_InitStruct.ADC_ScanConvMode = ENABLE;
    ADC_InitStruct.ADC_ContinuousConvMode = ENABLE;
    ADC_InitStruct.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
    ADC_InitStruct.ADC_DataAlign = ADC_DataAlign_Right;
    ADC_InitStruct.ADC_NbrOfChannel = ADC_CHANNELS;
    ADC_Init(ADC1, &ADC_InitStruct);

    // 配置通道顺序
    ADC_RegularChannelConfig(ADC1, ADC_Channel_0, 1, ADC_SampleTime_239Cycles5);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_1, 2, ADC_SampleTime_239Cycles5);
    ADC_RegularChannelConfig(ADC1, ADC_Channel_2, 3, ADC_SampleTime_239Cycles5);

    // 使能 DMA
    ADC_DMACmd(ADC1, ENABLE);

    // 使能 ADC
    ADC_Cmd(ADC1, ENABLE);

    // 校准
    ADC_ResetCalibration(ADC1);
    while (ADC_GetResetCalibrationStatus(ADC1));
    ADC_StartCalibration(ADC1);
    while (ADC_GetCalibrationStatus(ADC1));

    // 开始连续转换
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);
}
```

---

## 6. DAC - 数模转换

### 6.1 DAC 初始化

```c
void DAC1_Init(void)
{
    DAC_InitTypeDef DAC_InitStruct;
    GPIO_InitTypeDef GPIO_InitStruct;

    // 使能时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_DAC, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 GPIO (PA4 - DAC_OUT1)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_4;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // DAC 配置
    DAC_InitStruct.DAC_Trigger = DAC_Trigger_None;  // 无触发，软件触发
    DAC_InitStruct.DAC_WaveGeneration = DAC_WaveGeneration_None;
    DAC_InitStruct.DAC_LFSRUnmask_TriangleAmplitude = DAC_LFSRUnmask_Bit0;
    DAC_InitStruct.DAC_OutputBuffer = DAC_OutputBuffer_Enable;
    DAC_Init(DAC_Channel_1, &DAC_InitStruct);

    // 使能 DAC
    DAC_Cmd(DAC_Channel_1, ENABLE);
}

// 设置 DAC 输出值（0~4095）
void DAC1_SetValue(uint16_t value)
{
    if (value > 4095) value = 4095;
    DAC_SetChannel1Data(DAC_Align_12b_R, value);
}

// 设置 DAC 输出电压（单位：mV）
void DAC1_SetVoltage(uint16_t voltage_mv)
{
    uint16_t value = (voltage_mv * 4096) / 3300;
    DAC1_SetValue(value);
}
```

### 6.2 生成正弦波

```c
// 正弦波表（256 个点）
const uint16_t sine_wave[256] = {
    2048, 2098, 2148, 2198, 2248, 2298, 2348, 2398,
    2447, 2496, 2545, 2594, 2642, 2690, 2737, 2784,
    2831, 2877, 2923, 2968, 3013, 3057, 3100, 3143,
    3185, 3226, 3267, 3307, 3346, 3385, 3423, 3459,
    3495, 3530, 3564, 3597, 3629, 3660, 3690, 3719,
    3747, 3773, 3799, 3823, 3846, 3868, 3889, 3908,
    3926, 3943, 3959, 3973, 3986, 3998, 4008, 4017,
    4025, 4031, 4036, 4040, 4043, 4044, 4044, 4043,
    4040, 4036, 4031, 4025, 4017, 4008, 3998, 3986,
    3973, 3959, 3943, 3926, 3908, 3889, 3868, 3846,
    3823, 3799, 3773, 3747, 3719, 3690, 3660, 3629,
    3597, 3564, 3530, 3495, 3459, 3423, 3385, 3346,
    3307, 3267, 3226, 3185, 3143, 3100, 3057, 3013,
    2968, 2923, 2877, 2831, 2784, 2737, 2690, 2642,
    2594, 2545, 2496, 2447, 2398, 2348, 2298, 2248,
    2198, 2148, 2098, 2048, 1997, 1947, 1897, 1847,
    1797, 1747, 1697, 1648, 1599, 1550, 1501, 1453,
    1405, 1358, 1311, 1264, 1218, 1172, 1128, 1082,
    1038, 995, 952, 910, 869, 828, 788, 749,
    710, 672, 636, 600, 565, 531, 498, 466,
    435, 405, 376, 348, 322, 297, 272, 249,
    227, 206, 186, 167, 149, 132, 116, 101,
    87, 74, 62, 51, 41, 32, 24, 17,
    11, 6, 2, 0, 0, 1, 3, 6,
    11, 17, 24, 32, 41, 51, 62, 74,
    87, 101, 116, 132, 149, 167, 186, 206,
    227, 249, 272, 297, 322, 348, 376, 405,
    435, 466, 498, 531, 565, 600, 636, 672,
    710, 749, 788, 828, 869, 910, 952, 995,
    1038, 1082, 1128, 1172, 1218, 1264, 1311, 1358,
    1405, 1453, 1501, 1550, 1599, 1648, 1697, 1747,
    1797, 1847, 1897, 1947, 1997, 2048
};

void DAC_GenerateSineWave(void)
{
    static uint16_t index = 0;

    DAC1_SetValue(sine_wave[index]);
    index = (index + 1) % 256;
}
```

---

## 7. SPI - 串行外设接口

### 7.1 SPI 初始化

```c
void SPI1_Init(void)
{
    SPI_InitTypeDef SPI_InitStruct;
    GPIO_InitTypeDef GPIO_InitStruct;

    // 使能时钟
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_SPI1 | RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 SCK (PA5) 和 MOSI (PA7) - 复用推挽
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_5 | GPIO_Pin_7;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置 MISO (PA6) - 浮空输入
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_6;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置 NSS (PA4) - 推挽输出（软件管理）
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_4;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // SPI 配置
    SPI_InitStruct.SPI_Direction = SPI_Direction_2Lines_FullDuplex;
    SPI_InitStruct.SPI_Mode = SPI_Mode_Master;
    SPI_InitStruct.SPI_DataSize = SPI_DataSize_8b;
    SPI_InitStruct.SPI_CPOL = SPI_CPOL_High;
    SPI_InitStruct.SPI_CPHA = SPI_CPHA_2Edge;
    SPI_InitStruct.SPI_NSS = SPI_NSS_Soft;
    SPI_InitStruct.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_256;
    SPI_InitStruct.SPI_FirstBit = SPI_FirstBit_MSB;
    SPI_InitStruct.SPI_CRCPolynomial = 7;
    SPI_Init(SPI1, &SPI_InitStruct);

    // 使能 SPI
    SPI_Cmd(SPI1, ENABLE);
}

// SPI 发送接收单字节
uint8_t SPI1_ReadWriteByte(uint8_t data)
{
    // 等待发送缓冲区空
    while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_TXE) == RESET);

    // 发送数据
    SPI_I2S_SendData(SPI1, data);

    // 等待接收缓冲区非空
    while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_RXNE) == RESET);

    // 返回接收到的数据
    return SPI_I2S_ReceiveData(SPI1);
}

// SPI 发送数据
void SPI1_SendData(uint8_t *data, uint16_t len)
{
    uint16_t i;
    for (i = 0; i < len; i++)
    {
        SPI1_ReadWriteByte(data[i]);
    }
}

// SPI 接收数据
void SPI1_ReceiveData(uint8_t *data, uint16_t len)
{
    uint16_t i;
    for (i = 0; i < len; i++)
    {
        data[i] = SPI1_ReadWriteByte(0xFF);
    }
}
```

---

## 8. I2C - 两线式串行总线

### 8.1 I2C 初始化

```c
void I2C1_Init(void)
{
    I2C_InitTypeDef I2C_InitStruct;
    GPIO_InitTypeDef GPIO_InitStruct;

    // 使能时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_I2C1, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    // 配置 SCL (PB6) 和 SDA (PB7) - 复用开漏
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_7;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_OD;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStruct);

    // I2C 配置
    I2C_InitStruct.I2C_Mode = I2C_Mode_I2C;
    I2C_InitStruct.I2C_DutyCycle = I2C_DutyCycle_2;
    I2C_InitStruct.I2C_OwnAddress1 = 0x00;
    I2C_InitStruct.I2C_Ack = I2C_Ack_Enable;
    I2C_InitStruct.I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit;
    I2C_InitStruct.I2C_ClockSpeed = 100000;  // 100KHz
    I2C_Init(I2C1, &I2C_InitStruct);

    // 使能 I2C
    I2C_Cmd(I2C1, ENABLE);
}
```

### 8.2 I2C 读写操作

```c
// I2C 写单字节
void I2C1_WriteByte(uint8_t addr, uint8_t reg, uint8_t data)
{
    // 等待总线空闲
    while (I2C_GetFlagStatus(I2C1, I2C_FLAG_BUSY));

    // 发送起始信号
    I2C_GenerateSTART(I2C1, ENABLE);
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_MODE_SELECT));

    // 发送设备地址
    I2C_Send7bitAddress(I2C1, addr, I2C_Direction_Transmitter);
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED));

    // 发送寄存器地址
    I2C_SendData(I2C1, reg);
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_TRANSMITTED));

    // 发送数据
    I2C_SendData(I2C1, data);
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_TRANSMITTED));

    // 发送停止信号
    I2C_GenerateSTOP(I2C1, ENABLE);
}

// I2C 读单字节
uint8_t I2C1_ReadByte(uint8_t addr, uint8_t reg)
{
    uint8_t data;

    // 等待总线空闲
    while (I2C_GetFlagStatus(I2C1, I2C_FLAG_BUSY));

    // 发送起始信号
    I2C_GenerateSTART(I2C1, ENABLE);
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_MODE_SELECT));

    // 发送设备地址（写）
    I2C_Send7bitAddress(I2C1, addr, I2C_Direction_Transmitter);
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED));

    // 发送寄存器地址
    I2C_SendData(I2C1, reg);
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_TRANSMITTED));

    // 重新发送起始信号
    I2C_GenerateSTART(I2C1, ENABLE);
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_MODE_SELECT));

    // 发送设备地址（读）
    I2C_Send7bitAddress(I2C1, addr, I2C_Direction_Receiver);
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED));

    // 禁用应答（最后一字节）
    I2C_AcknowledgeConfig(I2C1, DISABLE);

    // 等待数据
    while (!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_RECEIVED));

    // 读取数据
    data = I2C_ReceiveData(I2C1);

    // 发送停止信号
    I2C_GenerateSTOP(I2C1, ENABLE);

    // 重新使能应答
    I2C_AcknowledgeConfig(I2C1, ENABLE);

    return data;
}//iic一般用作软件配置，spi用作硬件配置
```

---

## 9. CAN - 控制器局域网

### 9.1 CAN 初始化

```c
void CAN1_Init(void)
{
    CAN_InitTypeDef CAN_InitStruct;
    CAN_FilterInitTypeDef CAN_FilterInitStruct;
    GPIO_InitTypeDef GPIO_InitStruct;
    NVIC_InitTypeDef NVIC_InitStruct;

    // 使能时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_CAN1, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 RX (PA11) - 上拉输入
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_11;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置 TX (PA12) - 复用推挽
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_12;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // CAN 配置
    CAN_InitStruct.CAN_TTCM = DISABLE;
    CAN_InitStruct.CAN_ABOM = DISABLE;
    CAN_InitStruct.CAN_AWUM = DISABLE;
    CAN_InitStruct.CAN_NART = DISABLE;
    CAN_InitStruct.CAN_RFLM = DISABLE;
    CAN_InitStruct.CAN_TXFP = DISABLE;
    CAN_InitStruct.CAN_Mode = CAN_Mode_Normal;
    CAN_InitStruct.CAN_SJW = CAN_SJW_1tq;
    CAN_InitStruct.CAN_BS1 = CAN_BS1_3tq;
    CAN_InitStruct.CAN_BS2 = CAN_BS2_2tq;
    CAN_InitStruct.CAN_Prescaler = 12;  // 72MHz / 12 / (1+3+2) = 1Mbps
    CAN_Init(CAN1, &CAN_InitStruct);

    // 过滤器配置（接收所有消息）
    CAN_FilterInitStruct.CAN_FilterNumber = 0;
    CAN_FilterInitStruct.CAN_FilterMode = CAN_FilterMode_IdMask;
    CAN_FilterInitStruct.CAN_FilterScale = CAN_FilterScale_32bit;
    CAN_FilterInitStruct.CAN_FilterIdHigh = 0x0000;
    CAN_FilterInitStruct.CAN_FilterIdLow = 0x0000;
    CAN_FilterInitStruct.CAN_FilterMaskIdHigh = 0x0000;
    CAN_FilterInitStruct.CAN_FilterMaskIdLow = 0x0000;
    CAN_FilterInitStruct.CAN_FilterFIFOAssignment = CAN_Filter_FIFO0;
    CAN_FilterInitStruct.CAN_FilterActivation = ENABLE;
    CAN_FilterInit(&CAN_FilterInitStruct);

    // 配置 NVIC
    NVIC_InitStruct.NVIC_IRQChannel = USB_LP_CAN1_RX0_IRQn;
    NVIC_InitStruct.NVIC_IRQChannelPreemptionPriority = 0;
    NVIC_InitStruct.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStruct.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStruct);

    // 使能接收中断
    CAN_ITConfig(CAN1, CAN_IT_FMP0, ENABLE);
}
```

### 9.2 CAN 发送接收

```c
// CAN 发送消息
uint8_t CAN1_SendMessage(uint32_t id, uint8_t *data, uint8_t len)
{
    CanTxMsg TxMessage;
    uint8_t mailbox;

    TxMessage.StdId = id;
    TxMessage.ExtId = 0x00;
    TxMessage.RTR = CAN_RTR_DATA;
    TxMessage.IDE = CAN_ID_STD;
    TxMessage.DLC = len;

    memcpy(TxMessage.Data, data, len);

    mailbox = CAN_Transmit(CAN1, &TxMessage);

    // 等待发送完成
    uint32_t timeout = 0;
    while (CAN_TransmitStatus(CAN1, mailbox) != CAN_TxStatus_Ok)
    {
        timeout++;
        if (timeout > 0xFFFF) return 1;  // 超时
    }

    return 0;  // 成功
}

// CAN 接收中断处理
void USB_LP_CAN1_RX0_IRQHandler(void)
{
    CanRxMsg RxMessage;

    if (CAN_GetITStatus(CAN1, CAN_IT_FMP0) != RESET)
    {
        CAN_Receive(CAN1, CAN_FIFO0, &RxMessage);

        // 处理接收到的消息
        // RxMessage.StdId - ID
        // RxMessage.Data[] - 数据
        // RxMessage.DLC - 数据长度

        CAN_ClearITPendingBit(CAN1, CAN_IT_FMP0);
    }
}
```

---

## 10. DMA - 直接内存访问

### 10.1 DMA 初始化（内存到内存）

```c
void DMA_MemToMem_Init(void)
{
    DMA_InitTypeDef DMA_InitStruct;

    // 使能 DMA1 时钟
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);

    // DMA 配置
    DMA_InitStruct.DMA_PeripheralBaseAddr = (uint32_t)source_buffer;
    DMA_InitStruct.DMA_MemoryBaseAddr = (uint32_t)dest_buffer;
    DMA_InitStruct.DMA_DIR = DMA_DIR_PeripheralSRC;
    DMA_InitStruct.DMA_BufferSize = 100;
    DMA_InitStruct.DMA_PeripheralInc = DMA_PeripheralInc_Enable;
    DMA_InitStruct.DMA_MemoryInc = DMA_MemoryInc_Enable;
    DMA_InitStruct.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Word;
    DMA_InitStruct.DMA_MemoryDataSize = DMA_MemoryDataSize_Word;
    DMA_InitStruct.DMA_Mode = DMA_Mode_Normal;
    DMA_InitStruct.DMA_Priority = DMA_Priority_High;
    DMA_InitStruct.DMA_M2M = DMA_M2M_Enable;
    DMA_Init(DMA1_Channel1, &DMA_InitStruct);

    // 使能 DMA
    DMA_Cmd(DMA1_Channel1, ENABLE);
}
```

### 10.2 DMA + USART 发送

```c
void USART1_DMA_Init(void)
{
    DMA_InitTypeDef DMA_InitStruct;

    // 使能 DMA1 时钟
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);

    // DMA 配置（USART1_TX = DMA1_Channel4）
    DMA_InitStruct.DMA_PeripheralBaseAddr = (uint32_t)&USART1->DR;
    DMA_InitStruct.DMA_MemoryBaseAddr = (uint32_t)tx_buffer;
    DMA_InitStruct.DMA_DIR = DMA_DIR_PeripheralDST;
    DMA_InitStruct.DMA_BufferSize = tx_length;
    DMA_InitStruct.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
    DMA_InitStruct.DMA_MemoryInc = DMA_MemoryInc_Enable;
    DMA_InitStruct.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;
    DMA_InitStruct.DMA_MemoryDataSize = DMA_MemoryDataSize_Byte;
    DMA_InitStruct.DMA_Mode = DMA_Mode_Normal;
    DMA_InitStruct.DMA_Priority = DMA_Priority_Medium;
    DMA_InitStruct.DMA_M2M = DMA_M2M_Disable;
    DMA_Init(DMA1_Channel4, &DMA_InitStruct);

    // 使能 USART DMA 发送
    USART_DMACmd(USART1, USART_DMAReq_Tx, ENABLE);
}

// 使用 DMA 发送
void USART1_SendData_DMA(uint8_t *data, uint16_t len)
{
    // 等待上次发送完成
    while (DMA_GetCurrDataCounter(DMA1_Channel4));

    // 重新配置
    DMA_Cmd(DMA1_Channel4, DISABLE);
    DMA_SetCurrDataCounter(DMA1_Channel4, len);
    DMA1_Channel4->CMAR = (uint32_t)data;
    DMA_Cmd(DMA1_Channel4, ENABLE);
}
```

---

## 11. RTC - 实时时钟

### 11.1 RTC 初始化

```c
void RTC_Init(void)
{
    // 使能 PWR 和 BKP 时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);

    // 允许访问备份寄存器
    PWR_BackupAccessCmd(ENABLE);

    // 检查是否是第一次配置
    if (BKP_ReadBackupRegister(BKP_DR1) != 0xA5A5)
    {
        // 使能 LSE（外部低速晶振）
        RCC_LSEConfig(RCC_LSE_ON);
        while (RCC_GetFlagStatus(RCC_FLAG_LSERDY) == RESET);

        // 选择 LSE 作为 RTC 时钟
        RCC_RTCCLKConfig(RCC_RTCCLKSource_LSE);

        // 使能 RTC 时钟
        RCC_RTCCLKCmd(ENABLE);

        // 等待同步
        RTC_WaitForSynchro();
        RTC_WaitForLastTask();

        // 设置预分频器（32768Hz / 32768 = 1Hz）
        RTC_SetPrescaler(32767);
        RTC_WaitForLastTask();

        // 设置初始时间
        RTC_SetCounter(0);
        RTC_WaitForLastTask();

        // 标记已配置
        BKP_WriteBackupRegister(BKP_DR1, 0xA5A5);
    }
    else
    {
        // RTC 已配置，等待同步
        RTC_WaitForSynchro();
        RTC_WaitForLastTask();
    }
}
```

### 11.2 RTC 时间操作

```c
// 设置时间（时:分:秒）
void RTC_SetTime(uint8_t hour, uint8_t min, uint8_t sec)
{
    uint32_t counter = hour * 3600 + min * 60 + sec;
    RTC_SetCounter(counter);
    RTC_WaitForLastTask();
}

// 获取时间
void RTC_GetTime(uint8_t *hour, uint8_t *min, uint8_t *sec)
{
    uint32_t counter = RTC_GetCounter();

    *hour = counter / 3600;
    *min = (counter % 3600) / 60;
    *sec = counter % 60;
}
```

---

## 12. IWDG - 独立看门狗

### 12.1 IWDG 初始化

```c
void IWDG_Init(uint16_t timeout_ms)
{
    /*
     * 看门狗超时时间计算：
     * LSI 时钟 = 40KHz
     * 超时时间 = (reload + 1) × prescaler / 40000
     *
     * 例如：timeout_ms = 1000ms
     * prescaler = 64 (IWDG_Prescaler_64)
     * reload = (timeout_ms × 40000 / 1000 / 64) - 1 = 624
     */

    uint16_t reload;

    // 使能 IWDG
    IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);

    // 设置预分频器
    IWDG_SetPrescaler(IWDG_Prescaler_64);

    // 计算重装载值
    reload = (timeout_ms * 40000 / 1000 / 64) - 1;
    if (reload > 0xFFF) reload = 0xFFF;

    IWDG_SetReload(reload);

    // 重载看门狗计数器
    IWDG_ReloadCounter();

    // 使能看门狗
    IWDG_Enable();
}

// 喂狗（必须在超时前调用）
void IWDG_Feed(void)
{
    IWDG_ReloadCounter();
}
```

### 12.2 使用示例

```c
int main(void)
{
    SystemInit();

    // 初始化看门狗（1秒超时）
    IWDG_Init(1000);

    while (1)
    {
        // 正常任务
        DoSomething();

        // 喂狗
        IWDG_Feed();

        Delay_ms(500);
    }
}
```

---

## 13. WWDG - 窗口看门狗

### 13.1 WWDG 初始化

```c
void WWDG_Init(void)
{
    /*
     * 窗口看门狗特点：
     * - 必须在窗口期内喂狗（不能太早也不能太晚）
     * - 超时时间 = (0x7F - window) × PCLK1 / 4096 / 1
     * - 窗口时间 = (0x7F - counter) × PCLK1 / 4096 / 1
     *
     * 例如：PCLK1 = 36MHz
     * 超时时间 ≈ 26.6ms (counter = 0x7F)
     * 窗口时间 ≈ 13.3ms (window = 0x5F)
     */

    // 使能 WWDG 时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_WWDG, ENABLE);

    // 设置预分频器
    WWDG_SetPrescaler(WWDG_Prescaler_8);

    // 设置窗口值
    WWDG_SetWindowValue(0x5F);

    // 设置计数器并使能
    WWDG_Enable(0x7F);

    // 清除提前唤醒标志
    WWDG_ClearFlag();
}

// 喂狗（必须在窗口期内调用）
void WWDG_Feed(void)
{
    WWDG_SetCounter(0x7F);
}
```

---

## 14. EXTI - 外部中断

### 14.1 EXTI 初始化

```c
void EXTI_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;
    EXTI_InitTypeDef EXTI_InitStruct;
    NVIC_InitTypeDef NVIC_InitStruct;

    // 使能时钟
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO, ENABLE);

    // 配置 GPIO (PA0)
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_0;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置 EXTI 线路
    GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource0);

    // EXTI 配置
    EXTI_InitStruct.EXTI_Line = EXTI_Line0;
    EXTI_InitStruct.EXTI_Mode = EXTI_Mode_Interrupt;
    EXTI_InitStruct.EXTI_Trigger = EXTI_Trigger_Falling;  // 下降沿触发
    EXTI_InitStruct.EXTI_LineCmd = ENABLE;
    EXTI_Init(&EXTI_InitStruct);

    // NVIC 配置
    NVIC_InitStruct.NVIC_IRQChannel = EXTI0_IRQn;
    NVIC_InitStruct.NVIC_IRQChannelPreemptionPriority = 0;
    NVIC_InitStruct.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStruct.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStruct);
}

// 中断处理函数
void EXTI0_IRQHandler(void)
{
    if (EXTI_GetITStatus(EXTI_Line0) != RESET)
    {
        // 处理中断
        // ...

        EXTI_ClearITPendingBit(EXTI_Line0);
    }
}
```

---

## 15. SysTick - 系统滴答定时器

### 15.1 SysTick 初始化

```c
static __IO uint32_t sys_tick_counter = 0;

void SysTick_Init(void)
{
    // 配置 SysTick 为 1ms 中断
    if (SysTick_Config(SystemCoreClock / 1000))
    {
        // 配置失败
        while (1);
    }
}

// SysTick 中断处理函数
void SysTick_Handler(void)
{
    sys_tick_counter++;
}

// 获取系统时间（ms）
uint32_t GetTickCount(void)
{
    return sys_tick_counter;
}

// 毫秒延时
void Delay_ms(uint32_t ms)
{
    uint32_t start = GetTickCount();
    while ((GetTickCount() - start) < ms);
}

// 微秒延时（近似）
void Delay_us(uint32_t us)
{
    uint32_t i;
    while (us--)
    {
        i = 72;  // 约 1us (72MHz)
        while (i--);
    }
}
```

---

## 附录：常用宏定义

```c
// 位操作宏
#define SET_BIT(REG, BIT)     ((REG) |= (BIT))
#define CLEAR_BIT(REG, BIT)   ((REG) &= ~(BIT))
#define READ_BIT(REG, BIT)    ((REG) & (BIT))
#define TOGGLE_BIT(REG, BIT)  ((REG) ^= (BIT))

// GPIO 快速操作
#define LED_ON()    GPIO_SetBits(GPIOA, GPIO_Pin_5)
#define LED_OFF()   GPIO_ResetBits(GPIOA, GPIO_Pin_5)
#define LED_TOGGLE() GPIOA->ODR ^= GPIO_Pin_5

// 时钟使能宏
#define ENABLE_GPIOA() RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE)
#define ENABLE_USART1() RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE)
#define ENABLE_TIM2() RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE)
```

---

## 注意事项

1. **时钟使能**：使用任何外设前必须先使能时钟
2. **GPIO 复用**：外设功能引脚需要配置为复用模式
3. **中断优先级**：合理配置抢占优先级和子优先级
4. **消抖处理**：按键检测需要软件消抖
5. **ADC 校准**：使用 ADC 前必须进行校准
6. **看门狗喂狗**：必须在超时前喂狗，否则系统复位
7. **DMA 传输**：注意源地址和目标地址的对齐

---

*最后更新：2026-05-31*
