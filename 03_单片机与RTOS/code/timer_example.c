/**
 * STM32 定时器示例代码（标准库版本）
 *
 * 功能：
 * 1. 基本定时器中断（定时执行任务）
 * 2. 输入捕获（测量脉冲宽度）
 * 3. 输出比较（精确延时）
 *
 * 学习要点：
 * 1. 定时器的工作原理
 * 2. 中断的使用方法
 * 3. 定时器的各种模式
 *
 * 定时器原理：
 * ┌─────────────────────────────────────────────────────┐
 * │  时钟源 → 预分频器 → 计数器 → 自动重装载 → 中断   │
 * │    ↓         ↓         ↓         ↓         ↓      │
 * │  72MHz    ÷72      0~999    溢出清零    执行任务   │
 * │           =1MHz    计数      产生中断              │
 * │                                                     │
 * │  定时时间 = (Prescaler + 1) × (Period + 1) / 时钟  │
 * │  例如：72 × 1000 / 72MHz = 1ms                     │
 * └─────────────────────────────────────────────────────┘
 */

#include "stm32f10x.h"

// 定义定时器
#define BASIC_TIM        TIM2
#define BASIC_TIM_IRQn   TIM2_IRQn

// 函数声明
void Timer_Basic_Init(void);
void Timer_InputCapture_Init(void);
void Timer_OutputCompare_Init(void);

// 全局变量
volatile uint32_t timer_count = 0;      // 定时器计数
volatile uint32_t capture_value = 0;    // 捕获值
volatile uint8_t timer_flag = 0;        // 定时标志

/**
 * 基本定时器初始化
 * 配置 TIM2 产生 1ms 定时中断
 */
void Timer_Basic_Init(void)
{
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    NVIC_InitTypeDef NVIC_InitStructure;

    // 使能 TIM2 时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

    // ========== 配置定时器基本参数 ==========
    /*
     * 定时时间计算：
     * 定时器时钟 = 72MHz (假设)
     * 预分频器 = 72 - 1 = 71
     * 计数频率 = 72MHz / 72 = 1MHz (1us 计数一次)
     *
     * 自动重装载值 = 1000 - 1 = 999
     * 定时时间 = 1000 × 1us = 1ms
     */
    TIM_TimeBaseStructure.TIM_Prescaler = 71;                    // 预分频器
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;  // 向上计数
    TIM_TimeBaseStructure.TIM_Period = 999;                      // 自动重装载值
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(BASIC_TIM, &TIM_TimeBaseStructure);

    // ========== 配置 NVIC 中断 ==========
    NVIC_InitStructure.NVIC_IRQChannel = BASIC_TIM_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;  // 抢占优先级
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;         // 子优先级
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    // 使能定时器更新中断
    TIM_ITConfig(BASIC_TIM, TIM_IT_Update, ENABLE);
}

/**
 * 启动定时器
 */
void Timer_Start(void)
{
    TIM_Cmd(BASIC_TIM, ENABLE);
}

/**
 * 停止定时器
 */
void Timer_Stop(void)
{
    TIM_Cmd(BASIC_TIM, DISABLE);
}

/**
 * TIM2 中断处理函数
 * 注意：这个函数名是固定的，不能改
 */
void TIM2_IRQHandler(void)
{
    // 检查是否是更新中断
    if (TIM_GetITStatus(BASIC_TIM, TIM_IT_Update) != RESET)
    {
        // 清除中断标志
        TIM_ClearITPendingBit(BASIC_TIM, TIM_IT_Update);

        // 中断处理代码
        timer_count++;

        // 每 1000ms（1秒）设置标志
        if (timer_count >= 1000)
        {
            timer_count = 0;
            timer_flag = 1;
        }
    }
}

/**
 * 输入捕获初始化
 * 配置 TIM3 通道1 为输入捕获模式
 * 用于测量外部脉冲宽度
 */
void Timer_InputCapture_Init(void)
{
    TIM_ICInitTypeDef TIM_ICInitStructure;
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    GPIO_InitTypeDef GPIO_InitStruct;
    NVIC_InitTypeDef NVIC_InitStructure;

    // 使能时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 GPIO
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_6;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;       // 上拉输入
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置定时器基本参数
    TIM_TimeBaseStructure.TIM_Prescaler = 71;              // 1us 计数一次
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = 0xFFFF;             // 最大值
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM3, &TIM_TimeBaseStructure);

    // 配置输入捕获通道
    TIM_ICInitStructure.TIM_Channel = TIM_Channel_1;
    TIM_ICInitStructure.TIM_ICPolarity = TIM_ICPolarity_Rising;  // 上升沿捕获
    TIM_ICInitStructure.TIM_ICSelection = TIM_ICSelection_DirectTI;  // 直连输入
    TIM_ICInitStructure.TIM_ICPrescaler = TIM_ICPSC_DIV1;          // 不分频
    TIM_ICInitStructure.TIM_ICFilter = 0;                           // 无滤波
    TIM_ICInit(TIM3, &TIM_ICInitStructure);

    // 配置 NVIC
    NVIC_InitStructure.NVIC_IRQChannel = TIM3_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
    NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    // 使能捕获中断
    TIM_ITConfig(TIM3, TIM_IT_CC1, ENABLE);
}

/**
 * 启动输入捕获
 */
void Timer_InputCapture_Start(void)
{
    TIM_Cmd(TIM3, ENABLE);
}

/**
 * TIM3 中断处理函数
 */
void TIM3_IRQHandler(void)
{
    // 检查捕获中断
    if (TIM_GetITStatus(TIM3, TIM_IT_CC1) != RESET)
    {
        // 清除中断标志
        TIM_ClearITPendingBit(TIM3, TIM_IT_CC1);

        // 读取捕获值
        capture_value = TIM_GetCapture1(TIM3);

        // 重新开始计数
        TIM_SetCounter(TIM3, 0);
    }
}

/**
 * 输出比较初始化
 * 配置 TIM3 通道2 为输出比较模式
 * 用于产生精确的延时或脉冲
 */
void Timer_OutputCompare_Init(void)
{
    TIM_OCInitTypeDef TIM_OCInitStructure;
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    GPIO_InitTypeDef GPIO_InitStruct;

    // 使能时钟
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // 配置 GPIO
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_7;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;       // 复用推挽
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    // 配置定时器基本参数
    TIM_TimeBaseStructure.TIM_Prescaler = 71;
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseStructure.TIM_Period = 0xFFFF;
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseInit(TIM3, &TIM_TimeBaseStructure);

    // 配置输出比较通道
    TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_Toggle;         // 翻转模式
    TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
    TIM_OCInitStructure.TIM_Pulse = 1000;                       // 比较值
    TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
    TIM_OCInitStructure.TIM_OCIdleState = TIM_OCIdleState_Reset;
    TIM_OC2Init(TIM3, &TIM_OCInitStructure);

    // 使能预装载
    TIM_OC2PreloadConfig(TIM3, TIM_OCPreload_Disable);
}

/**
 * 主函数
 */
int main(void)
{
    // 系统初始化
    SystemInit();

    // 初始化基本定时器
    Timer_Basic_Init();

    // 启动定时器中断
    Timer_Start();

    uint32_t led_toggle_time = 0;

    while (1)
    {
        // 使用定时器标志控制任务
        if (timer_flag)
        {
            timer_flag = 0;

            // 每秒执行一次
            // 这里可以放需要定时执行的任务
            // 例如：读取传感器、发送数据等
        }

        // 非阻塞式 LED 闪烁
        if (GetTickCount() - led_toggle_time >= 500)
        {
            led_toggle_time = GetTickCount();
            // 翻转 LED
            GPIO_WriteBit(GPIOA, GPIO_Pin_5,
                (BitAction)(1 - GPIO_ReadOutputDataBit(GPIOA, GPIO_Pin_5)));
        }
    }
}

/*
 * ========================================
 * 定时器模式说明（重要）
 * ========================================
 *
 * 1. 基本定时（Timer Base）
 *    - 产生定时中断
 *    - 用于周期性任务
 *
 * 2. 输出比较（Output Compare）
 *    - 在指定计数值时翻转引脚
 *    - 用于产生精确脉冲
 *
 * 3. 输入捕获（Input Capture）
 *    - 测量外部信号的脉冲宽度
 *    - 用于测量频率、占空比
 *
 * 4. PWM 输出
 *    - 产生 PWM 信号
 *    - 用于控制 LED、电机
 *
 * 5. 编码器模式
 *    - 读取编码器信号
 *    - 用于电机测速
 *
 * ========================================
 * 定时器时钟配置（重要）
 * ========================================
 *
 * STM32F103 时钟树：
 *
 * HSE (8MHz) → PLL (×9) → SYSCLK (72MHz)
 *                           ↓
 *                    AHB 预分频 (÷1)
 *                           ↓
 *                    HCLK (72MHz)
 *                      ↓         ↓
 *              APB1 预分频(÷2)  APB2 预分频(÷1)
 *                      ↓              ↓
 *              PCLK1 (36MHz)    PCLK2 (72MHz)
 *                  ↓                  ↓
 *           TIM2,3,4,5,6,7     TIM1,8,9,10,11
 *           (×2 = 72MHz)       (72MHz)
 *
 * ========================================
 * 中断优先级说明
 * ========================================
 *
 * STM32 使用 NVIC 管理中断
 * 优先级数值越小，优先级越高
 *
 * NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 0;  // 抢占优先级
 * NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;         // 子优先级
 *
 * 高抢占优先级可以打断低抢占优先级的中断
 * 同抢占优先级的中断不能互相打断
 */
