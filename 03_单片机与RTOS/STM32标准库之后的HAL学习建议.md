# STM32 标准库之后的 HAL 学习建议

## 先说结论

**需要学，但不需要再像学标准库那样从头背一遍。**

如果你已经能用 STM32 标准库独立配置 GPIO、UART、TIM、ADC、I2C/SPI、中断和 DMA，那么底层原理基础已经有了。接下来学 HAL 的目标应是：

1. 能接手 STM32CubeMX/CubeIDE 生成的工程。
2. 能使用 HAL 的轮询、中断、DMA 三种模型。
3. 能看懂 handle、回调、MSP 初始化和 IRQ 调用链。
4. HAL 出问题时能下钻到寄存器、参考手册或 LL，而不是只会重新生成代码。

不需要追求“记住所有 `HAL_xxx` API”。工作时查芯片系列对应的 HAL 手册和源码很正常。

## 为什么标准库会了还要学 HAL

标准库让你理解了外设本质，但当前 STM32Cube 生态、官方中间件和大量团队工程主要围绕 HAL/LL 组织。HAL 的实际价值不只是函数换名字：

| 能力 | 标准库经验 | HAL 需要补的部分 |
|---|---|---|
| GPIO/时钟/外设原理 | 已经具备 | 学会 Cube 生成结构和 HAL API |
| 外设状态 | 多由自己维护 | handle 中保存实例、配置、状态、DMA 等 |
| 异步操作 | IRQ 中自己处理 | `HAL_xxx_IRQHandler()` + callback |
| DMA | 自己串联各外设配置 | peripheral handle 与 DMA handle 关联 |
| 工程生成 | 手工模板 | CubeMX `.ioc`、生成代码与 USER CODE 区 |
| 跨系列迁移 | 改标准库和寄存器差异 | HAL 公共 API 较统一，但仍要核对系列特性 |
| 性能和细粒度控制 | 可直接靠近寄存器 | 必要处使用 LL/寄存器，不能盲信封装 |

ST 官方把 HAL 定位为偏可移植、功能导向的高层驱动，把 LL 定位为更靠近寄存器、轻量且适合精细控制的驱动。二者不是互相淘汰，而是不同层次。

## 一个 GPIO 对照

标准外设库：

```c
RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);

GPIO_InitTypeDef gpio;
gpio.GPIO_Pin = GPIO_Pin_13;
gpio.GPIO_Mode = GPIO_Mode_Out_PP;
gpio.GPIO_Speed = GPIO_Speed_2MHz;
GPIO_Init(GPIOC, &gpio);

GPIO_ResetBits(GPIOC, GPIO_Pin_13);
```

Cube HAL（以常见 HAL1 风格为例）：

```c
__HAL_RCC_GPIOC_CLK_ENABLE();

GPIO_InitTypeDef gpio = {0};
gpio.Pin = GPIO_PIN_13;
gpio.Mode = GPIO_MODE_OUTPUT_PP;
gpio.Pull = GPIO_NOPULL;
gpio.Speed = GPIO_SPEED_FREQ_LOW;
HAL_GPIO_Init(GPIOC, &gpio);

HAL_GPIO_WritePin(GPIOC, GPIO_PIN_13, GPIO_PIN_RESET);
```

变化的是接口形式，不变的是：

- 必须先有外设时钟。
- 必须选引脚、模式、上下拉和速度。
- 最终仍是配置寄存器。
- LED 的有效电平由电路决定。

因此你不是“重学 GPIO”，而是把已有概念映射到新工程体系。

## 真正要掌握的 6 件事

### 1. handle

典型对象：

```c
UART_HandleTypeDef huart1;
ADC_HandleTypeDef hadc1;
TIM_HandleTypeDef htim2;
```

handle 不只是外设基地址，还保存状态、锁、错误码、DMA 关联和传输信息。调试 `HAL_BUSY`、回调不触发或 DMA 不工作时，handle 是重要证据。

### 2. 初始化与 MSP

CubeMX 常把初始化拆成：

```text
MX_USART1_UART_Init()
  → HAL_UART_Init(&huart1)
      → HAL_UART_MspInit(&huart1)
          → 时钟、GPIO、DMA、NVIC 等底层资源
```

看到 UART 初始化函数时，不要误以为 GPIO/NVIC 都在同一个文件。要会沿调用链找到 `stm32xx_hal_msp.c`。

### 3. 轮询、中断和 DMA

以 UART 为例：

```c
HAL_UART_Transmit(&huart1, data, len, timeout);       // 轮询
HAL_UART_Transmit_IT(&huart1, data, len);             // 中断
HAL_UART_Transmit_DMA(&huart1, data, len);            // DMA
```

学习顺序应该是：先用轮询验证硬件，再切中断理解异步状态，最后用 DMA 做连续或大块数据。

异步接口启动成功只代表“传输已开始”，完成结果通过 callback 或状态通知到达。传输完成前，缓冲区不能失效或被随意修改。

### 4. IRQHandler 与 callback

常见 UART 中断链：

```c
void USART1_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart1);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1) {
        // 只做短小处理，或通知 RTOS 任务
    }
}
```

如果只开了 NVIC 却没有在 IRQHandler 中调用正确的 HAL handler，callback 不会凭空执行。

### 5. CubeMX 再生成规则

- 保存 `.ioc`，它是硬件配置的重要源文件。
- 自己的代码写在 `USER CODE BEGIN/END` 区，或放到独立模块。
- 生成后用版本控制检查 diff，不能不看就覆盖。
- 业务逻辑不要全部写进 `main.c` 和 callback。
- CubeMX 能生成初始化，不会替你完成并发、协议、错误恢复和产品架构。

### 6. HAL 与 FreeRTOS

- 中断 callback 仍在中断上下文，通知任务要用 `FromISR` API。
- RTOS 启动后，业务任务不要用 `HAL_Delay()` 做长期阻塞设计，优先用 `vTaskDelay()`/`vTaskDelayUntil()`。
- 规划 HAL timebase 与 RTOS tick，避免优先级或时基配置不当导致超时异常。
- 同一个外设 handle 被多个任务使用时，要明确 owner 或使用互斥锁保护完整事务。

## HAL、LL 和寄存器怎么选

| 场景 | 首选 |
|---|---|
| 快速初始化、普通 UART/I2C/SPI/ADC、官方中间件 | HAL |
| 高频 GPIO、严格时序、代码尺寸敏感、细粒度寄存器控制 | LL 或寄存器 |
| 学习外设原理、排查 HAL 行为 | 参考手册 + 寄存器视图 + HAL/LL 源码 |
| 团队通用业务驱动 | HAL 为主，在明确边界内局部优化 |

不要为了“高级”而把所有 HAL 改成 LL。优化必须有测量证据。

也不要在同一个外设实例的同一运行流程里随意混用 HAL 状态机和 LL 操作。LL 直接改寄存器后，HAL handle 的内部状态可能并不知道，随后出现 `HAL_BUSY`、丢回调或状态错乱。若必须混用，要清楚划定初始化、控制和中断的所有权，并查对应系列的官方限制。

## 7 天够用路线

### 第 1 天：CubeMX 工程骨架

- 新建一个与你手上芯片完全匹配的工程。
- 配置时钟、SWD、GPIO LED 和按键 EXTI。
- 找到 `main.c`、`gpio.c`、`stm32xx_it.c`、`stm32xx_hal_msp.c`、`.ioc` 各自职责。

完成标准：能解释一次按键 callback 的完整调用链。

### 第 2 天：UART 三种模型

- 轮询发送/接收。
- 中断接收并重新挂接。
- DMA 接收；支持的系列优先练 `ReceiveToIdle` 思路。

完成标准：能处理变长帧，而不是默认一次接收就是一帧。

### 第 3 天：TIM/PWM

- 基本定时中断。
- PWM 输出与动态占空比。
- 输入捕获或编码器接口二选一。

完成标准：能手算定时频率，并和 Cube 配置、逻辑分析仪结果一致。

### 第 4 天：ADC + DMA

- 单次 ADC。
- 定时器触发 ADC + DMA 环形采样。
- 半满/全满回调把数据交给处理任务。

完成标准：采样频率由硬件定时器决定，CPU 不靠循环延时采样。

### 第 5 天：I2C/SPI 传感器

- 读器件 ID。
- 把总线读写和器件协议拆成两层。
- 主动制造 NACK/超时，记录错误恢复行为。

完成标准：拔掉模块后程序不会卡死。

### 第 6 天：FreeRTOS 集成

- ISR/callback → queue/notification → task。
- 外设 owner task。
- 互斥量、超时、任务栈水位。

完成标准：没有在 ISR 里做阻塞收发或复杂日志。

### 第 7 天：不依赖 CubeMX 排错

- 故意删掉一个 GPIO 时钟、NVIC 配置或 DMA link。
- 用调用链、handle 状态、寄存器和波形定位。
- 阅读一个 HAL 函数的源码，确认它何时返回 `HAL_BUSY`/`HAL_TIMEOUT`。

完成标准：出错时不是第一反应“重新生成整个工程”。

## 学到什么程度可以停

能独立完成下面这条链路，就够进入项目，不必继续背 API：

```text
CubeMX 创建工程
  → HAL 初始化 GPIO/UART/TIM/ADC/I2C/SPI
  → 至少一个 DMA 数据通路
  → 中断只通知 FreeRTOS 任务
  → 任务完成协议/滤波/控制
  → 能读 handle、错误码、寄存器和波形排错
```

之后遇到 USB、以太网、FDCAN、SDMMC 等新外设，再按项目需要学习。

## 针对本仓库的优先级

本仓库主线偏嵌入式 Linux 应用开发，因此建议：

1. 用约 1 周补到“能接手 HAL 工程”的程度。
2. 不花数周重写 `stm32_standard_library.md` 的全部例子。
3. 把更多时间投入 ESP-IDF/FreeRTOS 联网闭环，以及 Linux 系统编程项目。
4. 如果目标岗位是 STM32 BSP、控制、电机或仪器设备，再深入 HAL DMA、LL、Cache 一致性和具体高级定时器。

## 官方资料

- [STM32Cube MCU/MPU Packages](https://www.st.com/en/embedded-software/stm32cube-mcu-mpu-packages.html)
- [ST：HAL 与 LL 概览](https://dev.st.com/stm32cube-docs/stm32c5xx-hal-drivers/2.0.0/en/docs/overview/hal_ll_drivers_overview.html)
- [ST：LL 驱动与 HAL/LL 混用注意事项](https://dev.st.com/stm32cube-docs/stm32c5xx-hal-drivers/2.1.0/en/docs/overview/ll_drivers.html)

> 注意：不同 STM32 系列、Cube 软件包和 HAL 代际的结构与 API 会有差别。真正写项目时，应以目标芯片对应的软件包文档、示例和源码为准。
