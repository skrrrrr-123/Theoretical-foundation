/**
 * @file    pid_example.c
 * @brief   PID 电机速度控制 - 完整使用示例
 *
 * ============================================================
 * 硬件连接说明（你未来需要接的线）：
 * ============================================================
 *
 *   STM32          TB6612           电机
 *   -----          ------           ----
 *   PA0 (PWM)  →  PWMA         →   电机正极（通过 TB6612 输出）
 *   PA1 (GPIO) →  AIN1         →   控制正反转
 *   PA2 (GPIO) →  AIN2         →   控制正反转
 *   GND        →  GND          →   公共地
 *              VM  ← 12V 电源
 *              VCC ← 3.3V 或 5V
 *
 *   电机编码器    STM32
 *   ----------    -----
 *   A 相       →  PA6 (TIM3_CH1，定时器编码器模式)
 *   B 相       →  PA7 (TIM3_CH2，定时器编码器模式)
 *   VCC        →  3.3V
 *   GND        →  GND
 *
 * ============================================================
 * 本文件包含的函数（已经写好，直接用）：
 * ============================================================
 *   1. Read_Encoder()     → 读编码器计数值，返回当前转速
 *   2. Set_Motor_PWM()    → 设置 PWM 输出，控制电机转速
 *   3. Motor_PID_Init()   → 初始化，main() 里调一次
 *   4. Motor_PID_Loop()   → 主循环逻辑，while(1) 里调用
 *   5. Motor_SetTargetSpeed() → 设置目标转速
 *
 * 直接复制到你的工程里就能用，只需要改编码器参数
 */

#include "pid_controller.h"
#include "main.h"        // STM32 HAL 库头文件（你工程里应该有）

/* ========== 外部变量（来自你的 STM32 工程） ========== */

extern TIM_HandleTypeDef htim2;   // PWM 输出定时器（控制电机转速）
extern TIM_HandleTypeDef htim3;   // 编码器输入定时器（读编码器脉冲）

/* ========== 全局变量 ========== */

PID_Controller motor_pid;         // PID 控制器实例

float target_speed = 0.0f;        // 目标转速（RPM），你可以随时改这个值

/*
 * 编码器相关参数（根据你的电机实际参数改）
 *
 * 比如 N20 编码器电机：
 *   - 减速比 1:34
 *   - 编码器线数 13（每转一圈编码器输出 13 个脉冲）
 *   - 四倍频后：每转一圈 = 13 × 4 = 52 个脉冲
 *   - 减速后：每转一圈 = 52 × 34 = 1768 个脉冲
 */
#define ENCODER_PPR         52     // 编码器每转脉冲数（四倍频后）
#define MOTOR_GEAR_RATIO    34     // 减速比
#define PULSES_PER_REV      (ENCODER_PPR * MOTOR_GEAR_RATIO)  // 每转一圈的总脉冲数
#define CONTROL_PERIOD_MS   10     // PID 控制周期（毫秒）


/**
 * @brief  PID 和电机初始化
 *
 * 在 main() 函数里，HAL 初始化之后调用一次
 */
void Motor_PID_Init(void)
{
    /*
     * 初始化 PID 控制器
     *
     * 参数说明：
     *   Kp = 2.0     比例系数
     *     → 先设 1.0，如果响应太慢就加大，有震荡就减小
     *
     *   Ki = 0.5     积分系数
     *     → 先设 0.1，如果最终总差一点点就加大，有过冲就减小
     *
     *   Kd = 0.1     微分系数
     *     → 先设 0.05，如果到目标时冲过头就加大，输出抖动就减小
     *
     *   out_min = 0       PWM 最小值（电机不反转的话就是 0）
     *   out_max = 999     PWM 最大值（看你定时器 ARR 设置的值）
     *
     * ===== 调参顺序 =====
     * 1. 先把 Ki 和 Kd 设为 0，只调 Kp
     * 2. Kp 从小到大，直到电机能快速响应但有点振荡
     * 3. 保持 Kp 不变，慢慢加 Ki，消除稳态误差
     * 4. 最后加一点 Kd，抑制过冲
     */
    PID_Init(&motor_pid, 2.0f, 0.5f, 0.1f, 0, 999);

    /*
     * 启动 PWM 输出
     * 你用的是 TIM2 的 Channel 1，HAL 库启动 PWM
     */
    HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);

    /*
     * 启动编码器模式
     * TIM3 配置成编码器模式后，硬件自动计数，不用中断
     */
    HAL_TIM_Encoder_Start(&htim3, TIM_CHANNEL_ALL);

    /* 设置初始目标转速为 0（电机不动） */
    target_speed = 0.0f;
}


/**
 * @brief  读取编码器，计算当前转速（RPM）
 *
 * 原理：
 *   1. 读定时器计数值（编码器转了多少脉冲）
 *   2. 清零计数器，为下一次做准备
 *   3. 把脉冲数换算成 RPM（转/分钟）
 *
 * 换算公式：
 *   RPM = (脉冲数 / 每转脉冲数) × (60000 / 控制周期ms)
 *       = (脉冲数 / 1768) × (60000 / 10)
 *       = (脉冲数 / 1768) × 6000
 *
 * @return 当前转速（RPM），正数正转，负数反转
 */
float Read_Encoder(void)
{
    /* 读取编码器计数值（有符号，正转正数，反转负数） */
    int16_t pulse_count = (int16_t)__HAL_TIM_GET_COUNTER(&htim3);

    /* 清零计数器，下次重新计数 */
    __HAL_TIM_SET_COUNTER(&htim3, 0);

    /* 把脉冲数换算成 RPM */
    float rpm = ((float)pulse_count / PULSES_PER_REV)
                * (60000.0f / CONTROL_PERIOD_MS);

    return rpm;
}


/**
 * @brief  设置电机 PWM 输出
 *
 * 原理：
 *   TB6612 的 AIN1 和 AIN2 控制方向：
 *     AIN1=1, AIN2=0 → 正转
 *     AIN1=0, AIN2=1 → 反转
 *     AIN1=0, AIN2=0 → 停止（刹车）
 *
 *   PWMA 引脚接收 PWM 信号，控制转速
 *     PWM 值越大 → 转越快
 *
 * @param  pwm  PWM 值，范围 0 ~ 999
 *               正数正转，负数反转
 */
void Set_Motor_PWM(int pwm)
{
    /* 限制范围，防止溢出 */
    if (pwm > 999)  pwm = 999;
    if (pwm < -999) pwm = -999;

    if (pwm >= 0)
    {
        /* 正转：AIN1=1, AIN2=0 */
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, GPIO_PIN_RESET);

        /* 设置 PWM 占空比 */
        __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, (uint32_t)pwm);
    }
    else
    {
        /* 反转：AIN1=0, AIN2=1 */
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_2, GPIO_PIN_SET);

        /* PWM 取反（负数变正数） */
        __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, (uint32_t)(-pwm));
    }
}


/**
 * @brief  PID 控制主循环
 *
 * 在 main() 的 while(1) 里调用
 * 每 CONTROL_PERIOD_MS 毫秒执行一次
 *
 * 调用流程：
 *   读编码器 → 得到当前转速
 *   PID 计算 → 得到 PWM 输出
 *   输出 PWM → 电机转动
 *
 * 代码示例（放到你的 main.c 的 while(1) 里）：
 *
 *   while (1)
 *   {
 *       Motor_PID_Loop();
 *       HAL_Delay(CONTROL_PERIOD_MS);
 *   }
 */
void Motor_PID_Loop(void)
{
    /* 第一步：读编码器，得到当前实际转速（RPM） */
    float current_speed = Read_Encoder();

    /* 第二步：PID 计算，输入目标和实际，输出 PWM 值 */
    float pwm_output = PID_Compute(&motor_pid, target_speed, current_speed);

    /* 第三步：把 PWM 输出到电机 */
    Set_Motor_PWM((int)pwm_output);

    /*
     * 如果你有 OLED 或串口，可以在这里打印调试信息：
     *
     * printf("target=%.1f  current=%.1f  pwm=%.1f\r\n",
     *        target_speed, current_speed, pwm_output);
     *
     * 这样你能看到 PID 的实时工作状态，方便调参
     */
}


/**
 * @brief  通过串口修改目标转速（可选功能）
 *
 * 你可以在串口回调函数里调用这个，实现上位机控制
 * 比如串口发 "300\n" 就把目标转速设成 300 RPM
 *
 * @param  speed  新的目标转速（RPM）
 */
void Motor_SetTargetSpeed(float speed)
{
    target_speed = speed;
}


/**
 * ============================================================
 * main.c 里怎么用（复制这段到你的工程里）
 * ============================================================
 *
 * #include "pid_controller.h"
 *
 * // 声明外部函数
 * extern void Motor_PID_Init(void);
 * extern void Motor_PID_Loop(void);
 * extern void Motor_SetTargetSpeed(float speed);
 *
 * int main(void)
 * {
 *     HAL_Init();
 *     SystemClock_Config();
 *     MX_GPIO_Init();
 *     MX_TIM2_Init();    // PWM 输出定时器
 *     MX_TIM3_Init();    // 编码器输入定时器
 *     MX_USART1_UART_Init(); // 串口（调试用）
 *
 *     // PID 初始化
 *     Motor_PID_Init();
 *
 *     // 设定目标转速 300 RPM
 *     Motor_SetTargetSpeed(300.0f);
 *
 *     while (1)
 *     {
 *         // 每 10ms 执行一次 PID 控制
 *         Motor_PID_Loop();
 *         HAL_Delay(10);
 *     }
 * }
 *
 * ============================================================
 * 调参步骤（非常重要，按顺序来）：
 * ============================================================
 *
 * 第一步：只开 P
 *   - 把 Ki 和 Kd 设为 0
 *   - Kp 从 1.0 开始，慢慢加大
 *   - 观察：电机能快速响应目标变化，但会在目标值附近来回抖动
 *   - 这时候 Kp 就够大了，记下这个值
 *
 * 第二步：加 I
 *   - 保持 Kp 不变
 *   - Ki 从 0.1 开始，慢慢加大
 *   - 观察：之前稳态的误差消失了，电机能精确到达目标
 *   - 如果出现过冲（超过目标再回来），Ki 就太大了，减小一点
 *
 * 第三步：加 D
 *   - 保持 Kp 和 Ki 不变
 *   - Kd 从 0.05 开始，慢慢加大
 *   - 观察：到目标值时不再冲过头了
 *   - 如果电机开始抖动（对噪声敏感），Kd 就太大了，减小一点
 *
 * 常见问题：
 *   Q: 电机完全不动？
 *   A: 检查 PWM 输出和 TB6612 接线，先不开 PID 直接给 PWM 试试
 *
 *   Q: 电机一直往一个方向猛转？
 *   A: 编码器方向反了，把 A 相和 B 相的线交换一下
 *
 *   Q: 电机来回震荡停不下来？
 *   A: Kp 太大了，减小一半试试
 *
 *   Q: 最终总差一点点到不了目标？
 *   A: Ki 太小了，加大一点
 */
