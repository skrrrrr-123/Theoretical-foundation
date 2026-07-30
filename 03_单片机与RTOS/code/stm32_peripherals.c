/**
 * STM32 标准库 - 常用外设初始化与使用
 *
 * 功能：
 * - GPIO：控制LED、读取按键
 * - UART：串口收发（中断+DMA）
 * - I2C：读取温湿度传感器（SHT30）
 * - ADC：读取电池电压
 * - 定时器：PWM控制风扇转速
 * - DMA：串口接收数据自动搬运
 *
 * 芯片：STM32F103C8T6
 */

#include "stm32f10x.h"

/* ==================== 宏定义 ==================== */
#define LED_PIN         GPIO_Pin_13
#define LED_PORT        GPIOC

#define KEY_PIN         GPIO_Pin_0
#define KEY_PORT        GPIOA

#define SHT30_ADDR      0x44    // I2C传感器地址
#define ADC_CHANNEL     ADC_Channel_0   // PA0

#define PWM_TIM         TIM3
#define PWM_CHANNEL     TIM_Channel_1   // PA6

/* ==================== 全局变量 ==================== */
uint8_t uart_rx_buf[64];       // UART DMA接收缓冲区
volatile uint8_t uart_rx_flag = 0;  // 接收完成标志

/* ==================== 函数声明 ==================== */
void RCC_Configuration(void);
void GPIO_Configuration(void);
void UART_Configuration(void);
void I2C_Configuration(void);
void ADC_Configuration(void);
void TIM_PWM_Configuration(void);
void DMA_Configuration(void);
void NVIC_Configuration(void);

uint8_t SHT30_ReadData(float *temp, float *humi);
uint16_t ADC_ReadVoltage(void);
void UART_SendString(char *str);

/* ==================== 主函数 ==================== */
int main(void)
{
    float temperature, humidity;
    uint16_t voltage;
    char buf[64];

    /* 系统时钟初始化，72MHz */
    SystemInit();
    RCC_Configuration();

    /* 外设初始化 */
    GPIO_Configuration();
    UART_Configuration();
    I2C_Configuration();
    ADC_Configuration();
    TIM_PWM_Configuration();
    DMA_Configuration();
    NVIC_Configuration();

    UART_SendString("System Init OK!\r\n");

    while(1)
    {
        /* 读取温湿度 */
        if (SHT30_ReadData(&temperature, &humidity) == 0)
        {
            sprintf(buf, "Temp: %.1f C, Humi: %.1f %%\r\n",
                    temperature, humidity);
            UART_SendString(buf);

            /* 根据温度控制风扇转速 */
            if (temperature > 30.0f)
            {
                TIM_SetCompare1(PWM_TIM, 800);   // 高速
            }
            else if (temperature > 25.0f)
            {
                TIM_SetCompare1(PWM_TIM, 400);   // 中速
            }
            else
            {
                TIM_SetCompare1(PWM_TIM, 0);     // 停转
            }
        }

        /* 读取电池电压 */
        voltage = ADC_ReadVoltage();
        sprintf(buf, "Battery: %d mV\r\n", voltage);
        UART_SendString(buf);

        /* LED闪烁指示系统运行 */
        GPIO_WriteBit(LED_PORT, LED_PIN,
            (BitAction)(1 - GPIO_ReadOutputDataBit(LED_PORT, LED_PIN)));

        /* 检查UART DMA接收 */
        if (uart_rx_flag)
        {
            uart_rx_flag = 0;
            sprintf(buf, "Received: %s\r\n", uart_rx_buf);
            UART_SendString(buf);
        }

        Delay_ms(1000);
    }
}

/* ==================== 时钟配置 ==================== */

/**
 * 开启各外设时钟
 * STM32使用外设前必须先开时钟，否则外设不工作
 */
void RCC_Configuration(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);   // GPIOA
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);   // GPIOC
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);  // USART1
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1, ENABLE);    // ADC1
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_I2C1, ENABLE);    // I2C1
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);    // TIM3
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);      // DMA1
}

/* ==================== GPIO配置 ==================== */

/**
 * GPIO初始化
 * - PC13: LED输出（推挽）
 * - PA0:  按键输入（上拉）
 * - PA6:  TIM3_CH1 PWM输出（复用推挽）
 * - PB6/PB7: I2C1 SCL/SDA（开漏复用）
 */
void GPIO_Configuration(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    /* PC13 - LED输出 */
    GPIO_InitStruct.GPIO_Pin = LED_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;    // 推挽输出
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(LED_PORT, &GPIO_InitStruct);

    /* PA0 - 按键输入，内部上拉 */
    GPIO_InitStruct.GPIO_Pin = KEY_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;       // 上拉输入
    GPIO_Init(KEY_PORT, &GPIO_InitStruct);

    /* PA6 - TIM3_CH1 PWM输出 */
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_6;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;     // 复用推挽
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* PB6 - I2C1 SCL */
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_6;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_OD;     // 复用开漏
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* PB7 - I2C1 SDA */
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_7;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_OD;     // 复用开漏
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &GPIO_InitStruct);
}

/* ==================== UART配置 ==================== */

/**
 * USART1配置：115200波特率，8数据位，无校验，1停止位
 * 使用DMA接收，中断处理发送完成
 */
void UART_Configuration(void)
{
    USART_InitTypeDef USART_InitStruct;

    USART_InitStruct.USART_BaudRate = 115200;
    USART_InitStruct.USART_WordLength = USART_WordLength_8b;
    USART_InitStruct.USART_StopBits = USART_StopBits_1;
    USART_InitStruct.USART_Parity = USART_Parity_No;
    USART_InitStruct.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStruct.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
    USART_Init(USART1, &USART_InitStruct);

    /* 开启DMA接收 */
    USART_DMACmd(USART1, USART_DMAReq_Rx, ENABLE);

    /* 开启串口 */
    USART_Cmd(USART1, ENABLE);
}

/**
 * 发送一个字符串（阻塞方式）
 */
void UART_SendString(char *str)
{
    while(*str)
    {
        USART_SendData(USART1, *str++);
        while(USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
    }
}

/* ==================== I2C配置 ==================== */

/**
 * I2C1配置：标准模式100kHz
 * 用于连接SHT30温湿度传感器
 */
void I2C_Configuration(void)
{
    I2C_InitTypeDef I2C_InitStruct;

    I2C_InitStruct.I2C_Mode = I2C_Mode_I2C;
    I2C_InitStruct.I2C_DutyCycle = I2C_DutyCycle_2;
    I2C_InitStruct.I2C_OwnAddress1 = 0x00;
    I2C_InitStruct.I2C_Ack = I2C_Ack_Enable;
    I2C_InitStruct.I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit;
    I2C_InitStruct.I2C_ClockSpeed = 100000;  // 100kHz
    I2C_Init(I2C1, &I2C_InitStruct);

    I2C_Cmd(I2C1, ENABLE);
}

/**
 * 读取SHT30温湿度数据
 * 返回0表示成功，1表示失败
 */
uint8_t SHT30_ReadData(float *temp, float *humi)
{
    uint8_t data[6];
    uint16_t raw_temp, raw_humi;
    uint32_t timeout;

    /* 发送测量命令 0x2400（高精度单次测量） */
    I2C_GenerateSTART(I2C1, ENABLE);
    timeout = 10000;
    while(!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_MODE_SELECT) && timeout--);
    if(timeout == 0) return 1;

    I2C_Send7bitAddress(I2C1, SHT30_ADDR << 1, I2C_Direction_Transmitter);
    timeout = 10000;
    while(!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED) && timeout--);
    if(timeout == 0) return 1;

    I2C_SendData(I2C1, 0x24);   // 命令高字节
    timeout = 10000;
    while(!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_TRANSMITTED) && timeout--);
    if(timeout == 0) return 1;

    I2C_SendData(I2C1, 0x00);   // 命令低字节
    timeout = 10000;
    while(!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_TRANSMITTED) && timeout--);
    if(timeout == 0) return 1;

    I2C_GenerateSTOP(I2C1, ENABLE);

    /* 等待测量完成 */
    Delay_ms(50);

    /* 读取6字节数据 */
    I2C_GenerateSTART(I2C1, ENABLE);
    timeout = 10000;
    while(!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_MODE_SELECT) && timeout--);
    if(timeout == 0) return 1;

    I2C_Send7bitAddress(I2C1, SHT30_ADDR << 1, I2C_Direction_Receiver);
    timeout = 10000;
    while(!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED) && timeout--);
    if(timeout == 0) return 1;

    /* 读取6个字节 */
    for(int i = 0; i < 6; i++)
    {
        if(i == 5)
            I2C_AcknowledgeConfig(I2C1, DISABLE);  // 最后一个字节不ACK

        timeout = 10000;
        while(!I2C_CheckEvent(I2C1, I2C_EVENT_MASTER_BYTE_RECEIVED) && timeout--);
        if(timeout == 0) return 1;

        data[i] = I2C_ReceiveData(I2C1);
    }

    I2C_GenerateSTOP(I2C1, ENABLE);
    I2C_AcknowledgeConfig(I2C1, ENABLE);

    /* 转换数据 */
    raw_temp = (data[0] << 8) | data[1];
    raw_humi = (data[3] << 8) | data[4];

    *temp = -45.0f + 175.0f * raw_temp / 65535.0f;
    *humi = 100.0f * raw_humi / 65535.0f;

    return 0;
}

/* ==================== ADC配置 ==================== */

/**
 * ADC1配置：单通道单次转换
 * 用于读取电池电压（PA0）
 */
void ADC_Configuration(void)
{
    ADC_InitTypeDef ADC_InitStruct;

    ADC_InitStruct.ADC_Mode = ADC_Mode_Independent;
    ADC_InitStruct.ADC_ScanConvMode = DISABLE;
    ADC_InitStruct.ADC_ContinuousConvMode = DISABLE;
    ADC_InitStruct.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
    ADC_InitStruct.ADC_DataAlign = ADC_DataAlign_Right;
    ADC_InitStruct.ADC_NbrOfChannel = 1;
    ADC_Init(ADC1, &ADC_InitStruct);

    ADC_Cmd(ADC1, ENABLE);

    /* ADC校准，提高精度 */
    ADC_ResetCalibration(ADC1);
    while(ADC_GetResetCalibrationStatus(ADC1));
    ADC_StartCalibration(ADC1);
    while(ADC_GetCalibrationStatus(ADC1));
}

/**
 * 读取ADC电压值（毫伏）
 * 12位ADC，参考电压3.3V
 */
uint16_t ADC_ReadVoltage(void)
{
    uint16_t adc_value;

    ADC_RegularChannelConfig(ADC1, ADC_CHANNEL, 1, ADC_SampleTime_239Cycles5);
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);
    while(!ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC));

    adc_value = ADC_GetConversionValue(ADC1);

    /* 转换为毫伏：adc_value * 3300 / 4096 */
    return (uint16_t)((uint32_t)adc_value * 3300 / 4096);
}

/* ==================== 定时器PWM配置 ==================== */

/**
 * TIM3 CH1 PWM配置
 * 频率：1kHz
 * 占空比：0~1000对应0%~100%
 * 用于控制风扇转速
 */
void TIM_PWM_Configuration(void)
{
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStruct;
    TIM_OCInitTypeDef TIM_OCInitStruct;

    /* 时基配置：72MHz / 72 / 1000 = 1kHz */
    TIM_TimeBaseStruct.TIM_Prescaler = 72 - 1;
    TIM_TimeBaseStruct.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStruct.TIM_Period = 1000 - 1;
    TIM_TimeBaseStruct.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(PWM_TIM, &TIM_TimeBaseStruct);

    /* PWM模式配置 */
    TIM_OCInitStruct.TIM_OCMode = TIM_OCMode_PWM1;
    TIM_OCInitStruct.TIM_OutputState = TIM_OutputState_Enable;
    TIM_OCInitStruct.TIM_Pulse = 0;   // 初始占空比0%
    TIM_OCInitStruct.TIM_OCPolarity = TIM_OCPolarity_High;
    TIM_OC1Init(PWM_TIM, &TIM_OCInitStruct);

    /* 使能预装载 */
    TIM_OC1PreloadConfig(PWM_TIM, TIM_OCPreload_Enable);
    TIM_ARRPreloadConfig(PWM_TIM, ENABLE);

    /* 启动定时器 */
    TIM_Cmd(PWM_TIM, ENABLE);
}

/* ==================== DMA配置 ==================== */

/**
 * DMA1 Channel5配置
 * 用于USART1接收，自动把数据搬运到uart_rx_buf
 * 搬运64字节后触发传输完成中断
 */
void DMA_Configuration(void)
{
    DMA_InitTypeDef DMA_InitStruct;

    DMA_InitStruct.DMA_PeripheralBaseAddr = (uint32_t)&USART1->DR;
    DMA_InitStruct.DMA_MemoryBaseAddr = (uint32_t)uart_rx_buf;
    DMA_InitStruct.DMA_DIR = DMA_DIR_PeripheralSRC;
    DMA_InitStruct.DMA_BufferSize = 64;
    DMA_InitStruct.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
    DMA_InitStruct.DMA_MemoryInc = DMA_MemoryInc_Enable;
    DMA_InitStruct.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte;
    DMA_InitStruct.DMA_MemoryDataSize = DMA_MemoryDataSize_Byte;
    DMA_InitStruct.DMA_Mode = DMA_Mode_Circular;   // 循环模式，满了自动重来
    DMA_InitStruct.DMA_Priority = DMA_Priority_High;
    DMA_InitStruct.DMA_M2M = DMA_M2M_Disable;
    DMA_Init(DMA1_Channel5, &DMA_InitStruct);

    /* 使能DMA传输完成中断 */
    DMA_ITConfig(DMA1_Channel5, DMA_IT_TC, ENABLE);

    /* 启动DMA */
    DMA_Cmd(DMA1_Channel5, ENABLE);
}

/* ==================== NVIC配置 ==================== */

/**
 * 中断优先级配置
 */
void NVIC_Configuration(void)
{
    NVIC_InitTypeDef NVIC_InitStruct;

    /* DMA1 Channel5中断 */
    NVIC_InitStruct.NVIC_IRQChannel = DMA1_Channel5_IRQn;
    NVIC_InitStruct.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStruct.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStruct.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStruct);
}

/* ==================== 中断服务函数 ==================== */

/**
 * DMA1 Channel5中断：USART1接收完成
 * 64字节收满后触发
 */
void DMA1_Channel5_IRQHandler(void)
{
    if(DMA_GetITStatus(DMA1_IT_TC5) != RESET)
    {
        uart_rx_flag = 1;   // 设置接收完成标志
        DMA_ClearITPendingBit(DMA1_IT_TC5);
    }
}

/* ==================== 延时函数 ==================== */

/**
 * 简单延时（粗略，基于SysTick）
 */
void Delay_ms(uint32_t ms)
{
    uint32_t i;
    while(ms--)
    {
        i = 7200;
        while(i--);
    }
}
