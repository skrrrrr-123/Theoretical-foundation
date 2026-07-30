/**
 * STM32 GPIO 示例代码（标准库版本）
 *
 * 功能：控制 LED 闪烁，检测按键输入
 * 硬件：假设 LED 接在 PA5，按键接在 PA0
 *
 * 学习要点：
 * 1. GPIO 输出模式（推挽输出）
 * 2. GPIO 输入模式（上拉输入）
 * 3. GPIO 读写操作
 */

#include "stm32f10x.h"

// 定义引脚
#define LED_PIN        GPIO_Pin_5
#define LED_PORT       GPIOA
#define BUTTON_PIN     GPIO_Pin_0
#define BUTTON_PORT    GPIOA

// 函数声明
void GPIO_Init_Config(void);
void LED_On(void);
void LED_Off(void);
void LED_Toggle(void);
uint8_t Button_IsPressed(void);
void Delay_ms(uint32_t ms);

/**
 * GPIO 初始化函数
 * 配置 LED 引脚为输出，按键引脚为输入
 */
void GPIO_Init_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStruct;

    // 使能 GPIOA 时钟
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    // ========== 配置 LED 引脚 (PA5) ==========
    GPIO_InitStruct.GPIO_Pin = LED_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;    // 推挽输出模式
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;   // 50MHz 速度
    GPIO_Init(LED_PORT, &GPIO_InitStruct);

    // ========== 配置按键引脚 (PA0) ==========
    GPIO_InitStruct.GPIO_Pin = BUTTON_PIN;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IPU;       // 上拉输入
    GPIO_Init(BUTTON_PORT, &GPIO_InitStruct);

    // 初始状态：LED 关闭
    GPIO_ResetBits(LED_PORT, LED_PIN);
}

/**
 * 点亮 LED
 * 设置 PA5 为高电平
 */
void LED_On(void)
{
    GPIO_SetBits(LED_PORT, LED_PIN);
}

/**
 * 关闭 LED
 * 设置 PA5 为低电平
 */
void LED_Off(void)
{
    GPIO_ResetBits(LED_PORT, LED_PIN);
}

/**
 * 翻转 LED 状态
 * 如果当前是亮的，就关闭；如果是关的，就点亮
 */
void LED_Toggle(void)
{
    // 读取当前状态并翻转
    if (GPIO_ReadOutputDataBit(LED_PORT, LED_PIN))
    {
        GPIO_ResetBits(LED_PORT, LED_PIN);
    }
    else
    {
        GPIO_SetBits(LED_PORT, LED_PIN);
    }
}

/**
 * 检测按键是否按下
 * 返回值：1 = 按下，0 = 未按下
 *
 * 注意：因为按键接了上拉电阻，按下时为低电平
 */
uint8_t Button_IsPressed(void)
{
    // 读取引脚电平，低电平表示按下
    if (GPIO_ReadInputDataBit(BUTTON_PORT, BUTTON_PIN) == Bit_RESET)
    {
        // 简单消抖：延时 20ms 后再检测
        Delay_ms(20);
        if (GPIO_ReadInputDataBit(BUTTON_PORT, BUTTON_PIN) == Bit_RESET)
        {
            return 1;  // 确认按下
        }
    }
    return 0;  // 未按下
}

/**
 * 简单延时函数（毫秒）
 * 基于 SysTick 定时器实现
 */
void Delay_ms(uint32_t ms)
{
    uint32_t i;
    while (ms--)
    {
        i = 7200;  // 约 1ms (72MHz 时钟)
        while (i--);
    }
}

/**
 * 主函数 - 程序入口
 * 功能：按键控制 LED 闪烁速度
 */
int main(void)
{
    // 配置系统时钟（通常由启动代码完成）
    SystemInit();

    // GPIO 初始化
    GPIO_Init_Config();

    uint32_t blink_delay = 500;  // 默认闪烁间隔 500ms

    while (1)
    {
        // 检测按键
        if (Button_IsPressed())
        {
            // 按键按下，切换闪烁速度
            if (blink_delay == 500)
            {
                blink_delay = 200;   // 快闪
            }
            else if (blink_delay == 200)
            {
                blink_delay = 1000;  // 慢闪
            }
            else
            {
                blink_delay = 500;   // 恢复默认
            }

            // 等待按键释放
            while (Button_IsPressed());
        }

        // 翻转 LED
        LED_Toggle();

        // 延时
        Delay_ms(blink_delay);
    }
}

/*
 * ========================================
 * GPIO 模式说明（重要概念）
 * ========================================
 *
 * 输入模式：
 *   GPIO_Mode_AIN         - 模拟输入（用于 ADC）
 *   GPIO_Mode_IN_FLOATING - 浮空输入
 *   GPIO_Mode_IPD         - 下拉输入（默认低电平）
 *   GPIO_Mode_IPU         - 上拉输入（默认高电平）
 *
 * 输出模式：
 *   GPIO_Mode_Out_OD      - 开漏输出（只能拉低，需要外部上拉）
 *   GPIO_Mode_Out_PP      - 推挽输出（可以输出高低电平）
 *   GPIO_Mode_AF_OD       - 复用开漏（用于外设功能）
 *   GPIO_Mode_AF_PP       - 复用推挽（用于外设功能）
 *
 * ========================================
 * 常用函数
 * ========================================
 *
 * GPIO_SetBits(port, pin)          - 设置引脚为高电平
 * GPIO_ResetBits(port, pin)        - 设置引脚为低电平
 * GPIO_WriteBit(port, pin, state)  - 设置引脚状态
 * GPIO_ReadInputDataBit(port, pin) - 读取输入引脚
 * GPIO_ReadOutputDataBit(port, pin)- 读取输出引脚
 *
 * ========================================
 * 时钟使能（重要！）
 * ========================================
 *
 * 使用任何外设前必须先使能时钟：
 * RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOx, ENABLE);
 *
 * GPIOA~GPIOG 在 APB2 总线上
 * 时钟频率 72MHz
 */
