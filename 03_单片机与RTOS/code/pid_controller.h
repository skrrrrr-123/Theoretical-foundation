/**
 * @file    pid_controller.h
 * @brief   PID 控制器库 - 头文件
 *
 * 用法：
 *   1. 定义一个 PID_Controller 结构体变量
 *   2. 调用 PID_Init() 初始化
 *   3. 在控制循环里调用 PID_Compute() 得到输出
 *
 * 适用场景：电机速度控制、位置控制、温度控制等一切需要闭环控制的场合
 */

#ifndef __PID_CONTROLLER_H
#define __PID_CONTROLLER_H

#include "stdint.h"

/**
 * @brief PID 控制器结构体
 *
 * 你只需要关注前三项（Kp、Ki、Kd），其他都是内部用的
 */
typedef struct {
    /* ========== 需要你调的三个参数（重点！） ========== */

    float Kp;   // 比例系数 - 决定响应速度，越大反应越快，但太大了会震荡
    float Ki;   // 积分系数 - 消除稳态误差，太大会过冲和振荡
    float Kd;   // 微分系数 - 抑制过冲，对噪声敏感，不能太大

    /* ========== 以下都是内部状态，不用手动改 ========== */

    float integral;       // 积分累积值（误差的累加）
    float prev_error;     // 上一次的误差值（用来算微分）

    /* 输出限幅 - 防止 PID 输出超出合理范围 */
    float output_min;     // 输出下限（比如 PWM 最小值 0）
    float output_max;     // 输出上限（比如 PWM 最大值 999）

    /* 积分限幅 - 防止积分饱和（误差累积太大导致过冲） */
    float integral_min;   // 积分下限
    float integral_max;   // 积分上限
} PID_Controller;


/**
 * @brief  初始化 PID 控制器
 *
 * 在主函数开头调用一次就行，把所有参数和状态清零
 *
 * @param  pid      PID 控制器指针
 * @param  Kp       比例系数，建议从 1.0 开始试
 * @param  Ki       积分系数，建议从 0.1 开始试
 * @param  Kd       微分系数，建议从 0.05 开始试
 * @param  out_min  输出下限（一般是 0）
 * @param  out_max  输出上限（一般是 PWM 定时器的 ARR 值，比如 999）
 */
void PID_Init(PID_Controller *pid, float Kp, float Ki, float Kd,
              float out_min, float out_max);


/**
 * @brief  PID 计算（核心函数）
 *
 * 每个控制周期调用一次（比如每 10ms）
 *
 * 计算过程：
 *   1. 误差 = 目标值 - 当前值
 *   2. P = Kp × 误差            → 差多少补多少
 *   3. I = Ki × 误差累加         → 消除长期偏差
 *   4. D = Kd × (本次误差 - 上次误差) → 抑制过冲
 *   5. 输出 = P + I + D（再做限幅保护）
 *
 * @param  pid      PID 控制器指针
 * @param  target   目标值（比如目标转速 300 RPM）
 * @param  current  当前值（比如编码器测出的实际转速）
 *
 * @return PID 输出值（比如 PWM 占空比，范围在 output_min ~ output_max 之间）
 */
float PID_Compute(PID_Controller *pid, float target, float current);


/**
 * @brief  重置 PID 内部状态
 *
 * 什么时候用：切换目标值的时候调一下，避免上一轮的积分残留影响新一轮控制
 */
void PID_Reset(PID_Controller *pid);


/**
 * @brief  运行时修改 PID 参数
 *
 * 什么时候用：做上位机调参的时候，通过串口发新参数进来
 *
 * @param  pid  PID 控制器指针
 * @param  Kp   新的比例系数
 * @param  Ki   新的积分系数
 * @param  Kd   新的微分系数
 */
void PID_SetParams(PID_Controller *pid, float Kp, float Ki, float Kd);

#endif /* __PID_CONTROLLER_H */
