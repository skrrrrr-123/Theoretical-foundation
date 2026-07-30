/**
 * STM32 PWM 示例代码（标准库版本）
 *
 * 功能：使用 PWM 控制 LED 亮度（呼吸灯效果）
 * 硬件：LED 接在 PA6（TIM3 通道1）
 *
 * 学习要点：
 * 1. 定时器的 PWM 模式配置
 * 2. PWM 占空比的概念
 * 3. 如何控制 LED 亮度
 *
 * PWM 原理：
 * ┌─────────────────────────────────────────────┐
 * │  占空比 = 高电平时间 / 周期 × 100%          │
 * │                                             │
 * │  10% 占空比：___|‾|___________________  暗  │
 * │  50% 占空比：___|‾‾‾‾‾|_______________  中  │
 * │  90% 占空比：___|‾‾‾‾‾‾‾‾‾|___________  亮  │
 * └─────────────────────────────────────────────┘
 */

#include "stm32f10x.h"

// 定义引脚和定时器
#define PWM_PIN        GPIO_Pin_6
#define PWM_PORT       GPIOA
#define PWM_TIM        TIM3
#define PWM_CHANNEL    TIM_Channel_1

// PWM 参数
#define PWM_FREQUENCY  1000    // PWM 频率 1KHz
#define PWM_RESOLUTION 1000    // 分辨率 1000 级

// 函数声明
void PWM_Init(void);
void PWM_SetDutyCycle(uint16_t duty);
void PWM_Start(void);
void PWM_Stop(void);

/**
 * PWM 初始化函数
 * 配置 TIM3 通道1 输出 PWM 信号
 */
void PWM_Init(void)
{
    TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
    TIM_OCInitTypeDef TIM_OCInitStructure;
    GPIO_InitTypeDef GPIO_InitStruct;

    // ========== 使能时钟 ==========
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // ========== 配置 GPIO ==========
    GPIO_InitStruct.GPIO_Pin = PWM_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;       // 复用推挽输出
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;     // 50MHz 速度
    GPIO_Init(PWM_PORT, &GPIO_InitStruct);

    // ========== 配置定时器基本参数 ==========
    /*
     * 定时器时钟频率计算：
     * 假设系统时钟 72MHz，APB1 预分频器为 2
     * 定时器时钟 = 72MHz
     *
     * PWM 频率 = 定时器时钟 / (Prescaler + 1) / (Period + 1)
     * 1000Hz = 72MHz / (72 - 1) / (1000 - 1)
     * 1000Hz ≈ 1000Hz
     */
    TIM_TimeBaseStructure.TIM_Prescaler = 71;              // 预分频器：72 分频
    TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;  // 向上计数
    TIM_TimeBaseStructure.TIM_Period = 999;                // 周期：1000 个计数
    TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
    TIM_TimeBaseStructure.TIM_RepetitionCounter = 0;
    TIM_TimeBaseInit(PWM_TIM, &TIM_TimeBaseStructure);

    // ========== 配置 PWM 通道 ==========
    TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;     // PWM 模式 1
    TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
    TIM_OCInitStructure.TIM_Pulse = 0;                    // 初始占空比 0%
    TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;  // 高电平有效
    TIM_OCInitStructure.TIM_OCIdleState = TIM_OCIdleState_Reset;
    TIM_OC1Init(PWM_TIM, &TIM_OCInitStructure);

    // 使能预装载寄存器
    TIM_OC1PreloadConfig(PWM_TIM, TIM_OCPreload_Enable);

    // 使能自动重装载预装载
    TIM_ARRPreloadConfig(PWM_TIM, ENABLE);
}

/**
 * 设置 PWM 占空比
 * @param duty: 占空比值（0 ~ PWM_RESOLUTION）
 *
 * 计算公式：
 * 实际占空比 = duty / PWM_RESOLUTION × 100%
 * 例如：duty = 500 → 50% 占空比
 */
void PWM_SetDutyCycle(uint16_t duty)
{
    // 限制范围
    if (duty > PWM_RESOLUTION)
    {
        duty = PWM_RESOLUTION;
    }

    // 设置比较值（CCR）
    TIM_SetCompare1(PWM_TIM, duty);
}

/**
 * 启动 PWM 输出
 */
void PWM_Start(void)
{
    // 使能定时器
    TIM_Cmd(PWM_TIM, ENABLE);
}

/**
 * 停止 PWM 输出
 */
void PWM_Stop(void)
{
    // 禁用定时器
    TIM_Cmd(PWM_TIM, DISABLE);
}

/**
 * 呼吸灯效果函数
 * 让 LED 亮度逐渐增加再逐渐减小
 */
void BreathingLight(void)
{
    static uint16_t brightness = 0;
    static int8_t direction = 1;  // 1 = 增加，-1 = 减少

    // 更新亮度
    brightness += direction * 5;

    // 改变方向
    if (brightness >= PWM_RESOLUTION)
    {
        brightness = PWM_RESOLUTION;
        direction = -1;
    }
    else if (brightness == 0)
    {
        direction = 1;
    }

    // 设置新的占空比
    PWM_SetDutyCycle(brightness);

    // 延时，控制呼吸速度
    Delay_ms(10);
}

/**
 * 简单延时函数
 */
void Delay_ms(uint32_t ms)
{
    uint32_t i;
    while (ms--)
    {
        i = 7200;
        while (i--);
    }
}

/**
 * 主函数
 */
int main(void)
{
    // 系统初始化
    SystemInit();

    // PWM 初始化
    PWM_Init();
    PWM_Start();

    while (1)
    {
        // 呼吸灯效果
        BreathingLight();
    }
}

/*
 * ========================================
 * PWM 参数计算（重要）
 * ========================================
 *
 * 1. PWM 频率 = 定时器时钟 / (Prescaler + 1) / (Period + 1)
 *
 * 2. 占空比 = CCR / (ARR + 1) × 100%
 *    - CCR：比较寄存器值（我们设置的 duty）
 *    - ARR：自动重装载值（Period）
 *
 * 3. 分辨率 = (ARR + 1) 级
 *    - 例如 ARR=999，则有 1000 级亮度调节
 *
 * ========================================
 * 常用 PWM 应用
 * ========================================
 *
 * 1. LED 亮度调节
 * 2. 电机速度控制（直流电机、无刷电机）
 * 3. 舵机角度控制（50Hz PWM，0.5ms~2.5ms 脉宽）
 * 4. 音频输出（蜂鸣器）
 * 5. DAC 输出（需要滤波）
 *
 * ========================================
 * 舵机控制示例
 * ========================================
 *
 * 舵机需要 50Hz PWM（周期 20ms）
 * - 0°：脉宽 0.5ms，占空比 2.5%
 * - 90°：脉宽 1.5ms，占空比 7.5%
 * - 180°：脉宽 2.5ms，占空比 12.5%
 *
 * 配置：
 * - Prescaler = 71
 * - Period = 19999  (20ms)
 * - 0°: CCR = 999   (0.5ms)
 * - 90°: CCR = 2999  (1.5ms)
 * - 180°: CCR = 4999 (2.5ms)
 */
