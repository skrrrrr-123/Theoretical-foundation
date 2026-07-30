/**
 * @file    pid_controller.c
 * @brief   PID 控制器库 - 实现
 *
 * 公式：输出 = Kp×误差 + Ki×误差积分 + Kd×误差微分
 *
 * 你不需要改这个文件，直接调用就行
 */

#include "pid_controller.h"

/**
 * @brief  初始化 PID 控制器
 */
void PID_Init(PID_Controller *pid, float Kp, float Ki, float Kd,
              float out_min, float out_max)
{
    /* 设置三个核心参数 */
    pid->Kp = Kp;
    pid->Ki = Ki;
    pid->Kd = Kd;

    /* 内部状态清零 */
    pid->integral = 0.0f;       // 积分累积清零
    pid->prev_error = 0.0f;     // 上次误差清零

    /* 设置输出限幅 */
    pid->output_min = out_min;
    pid->output_max = out_max;

    /*
     * 积分限幅：一般设成输出限幅的 50%
     * 作用：防止误差一直累积太大，导致输出猛地过冲
     * 比如输出范围 0~999，积分限幅就设成 0~500
     */
    pid->integral_min = out_min * 0.5f;
    pid->integral_max = out_max * 0.5f;
}

/**
 * @brief  PID 核心计算
 *
 * 调用一次就算一步，返回当前的控制输出
 */
float PID_Compute(PID_Controller *pid, float target, float current)
{
    /*
     * 第一步：计算误差
     * 误差 = 目标值 - 当前值
     *   正值 → 当前值偏小，需要加大输出
     *   负值 → 当前值偏大，需要减小输出
     *   零   → 刚好达到目标
     */
    float error = target - current;

    /*
     * 第二步：计算 P 项（比例）
     *
     * P = Kp × 误差
     *
     * 作用：误差越大，输出越大；误差小了，输出就小
     * 直觉：差多少补多少
     *
     * Kp 太大：反应很快，但会在目标值附近来回震荡
     * Kp 太小：反应慢，迟迟到不了目标值
     */
    float P = pid->Kp * error;

    /*
     * 第三步：计算 I 项（积分）
     *
     * I = Ki × 误差的累积和
     *
     * 作用：如果误差一直存在（比如因为摩擦力，P 推不动），
     *       积分会越攒越大，最终把输出推到位
     * 直觉：一直偏就多推一点
     *
     * Ki 太大：累积太快，容易过冲然后来回振荡
     * Ki 太小：消除不了稳态误差（最终总差一点点）
     */
    pid->integral += error;

    /* 积分限幅：不让积分值无限累积 */
    if (pid->integral > pid->integral_max)
        pid->integral = pid->integral_max;
    if (pid->integral < pid->integral_min)
        pid->integral = pid->integral_min;

    float I = pid->Ki * pid->integral;

    /*
     * 第四步：计算 D 项（微分）
     *
     * D = Kd × (本次误差 - 上次误差)
     *
     * 作用：误差变化越快，D 项越大，起到"刹车"作用
     * 直觉：快到了就减速，别冲过头
     *
     * Kd 太大：对噪声很敏感，输出会抖动
     * Kd 太小：抑制不了过冲，到目标值时会冲过头再回来
     */
    float derivative = error - pid->prev_error;
    float D = pid->Kd * derivative;

    /*
     * 第五步：三项加起来就是最终输出
     *
     * 输出 = P + I + D
     *
     * 理想情况：
     *   - 刚开始：P 项主导（快速响应）
     *   - 中间：I 项慢慢补上来（消除偏差）
     *   - 快到时：D 项开始刹车（防止过冲）
     */
    float output = P + I + D;

    /*
     * 第六步：输出限幅
     *
     * 确保输出在合理范围内：
     *   - PWM 不能小于 0（电机不反转的话）
     *   - PWM 不能超过定时器最大值（比如 999）
     */
    if (output > pid->output_max)
        output = pid->output_max;
    if (output < pid->output_min)
        output = pid->output_min;

    /* 保存本次误差，下次算微分用 */
    pid->prev_error = error;

    return output;
}

/**
 * @brief  重置 PID 内部状态
 */
void PID_Reset(PID_Controller *pid)
{
    pid->integral = 0.0f;
    pid->prev_error = 0.0f;
}

/**
 * @brief  运行时修改 PID 参数
 */
void PID_SetParams(PID_Controller *pid, float Kp, float Ki, float Kd)
{
    pid->Kp = Kp;
    pid->Ki = Ki;
    pid->Kd = Kd;
}
