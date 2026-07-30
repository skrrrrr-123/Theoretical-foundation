# ESP32 + ESP-IDF 学习入口

> 本目录面向已经学过 C、STM32 标准库和 FreeRTOS 基础，希望用 ESP32 做联网设备或 IoT 项目的学习者。
>
> 文档以 **ESP-IDF v6.0.x** 为基线，示例默认目标为经典 ESP32。ESP32-C3、S3、C6 等型号也可使用，但必须按开发板原理图修改 GPIO，并先执行相应的 `idf.py set-target`。

## 从这里开始

1. 阅读 [ESP32_ESP-IDF详细教程.md](ESP32_ESP-IDF详细教程.md) 的第 1～7 章，理解芯片选型、环境、工程结构和 FreeRTOS 运行模型。
2. 按顺序运行 `examples/01`～`06`，每个工程都独立包含 `CMakeLists.txt`。
3. 再回到教程查阅外设、联网、NVS、低功耗、OTA、安全与排错章节。
4. 不要只读代码：至少修改一次引脚、任务周期、队列长度、Wi-Fi 断线策略，并观察结果。

## 示例索引

| 示例 | 主要知识点 | 是否需要额外硬件 |
|---|---|---|
| [01_blink](examples/01_blink/README.md) | GPIO 输出、Kconfig、日志、周期任务 | 仅开发板 LED；也可外接 LED |
| [02_button_queue](examples/02_button_queue/README.md) | GPIO 中断、`FromISR` API、队列、消抖 | 按键或导线 |
| [03_uart_echo](examples/03_uart_echo/README.md) | UART1、阻塞接收、缓冲区、串口回显 | USB-TTL，或短接 TX/RX |
| [04_i2c_scanner](examples/04_i2c_scanner/README.md) | ESP-IDF 新 I2C 主机驱动、ACK/NACK、总线排错 | 一个 I2C 模块 |
| [05_freertos_pipeline](examples/05_freertos_pipeline/README.md) | 多任务、队列、数据流水线、栈水位 | 不需要 |
| [06_wifi_station](examples/06_wifi_station/README.md) | NVS、事件循环、Wi-Fi STA、DHCP、重连 | 2.4 GHz Wi-Fi |

## 通用运行方式

先使用 ESP-IDF Installation Manager 安装并打开 **IDF Terminal**，进入某个示例目录：

```powershell
cd E:\vscode-file\mimopro\03_单片机与RTOS\esp32\examples\01_blink
idf.py set-target esp32
idf.py menuconfig
idf.py build
idf.py -p COM5 flash monitor
```

- 把 `COM5` 换成设备管理器中实际的串口。
- 退出监视器：`Ctrl+]`。
- 更换芯片时执行一次 `idf.py fullclean`，再执行例如 `idf.py set-target esp32c3`。
- 不要复制别的示例生成的 `sdkconfig` 和 `build/`。

## 建议的完成标准

- [ ] 能从空目录解释 ESP-IDF 工程的三层 `CMakeLists.txt` 关系。
- [ ] 能分清任务上下文和 ISR 上下文，知道为什么 ISR 要使用 `xQueueSendFromISR()`。
- [ ] 能看着芯片手册或开发板原理图选择 GPIO，而不是照抄网上的引脚号。
- [ ] 能用 `ESP_ERROR_CHECK`、错误码、日志和串口监视器定位初始化失败。
- [ ] 能解释 Wi-Fi “关联成功”和“拿到 IP”为什么不是同一事件。
- [ ] 能让设备断网重连，并避免无限快速重试。
- [ ] 能把配置、运行状态和机密信息分别放到 Kconfig、NVS 和安全存储方案中。
- [ ] 能完成一个“采集 → 本地处理 → 联网上报 → 断网缓存”的小项目。

## 版本说明

ESP-IDF 会演进，教程刻意不使用已经弃用的 `driver/adc.h` 和旧 `driver/i2c.h`。升级 IDF 后如果编译失败，先阅读对应版本的迁移指南，不要靠关闭弃用警告长期维持旧接口。

- [ESP-IDF stable 文档](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/)
- [ESP-IDF v6.0 迁移指南](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/migration-guides/release-6.x/6.0/index.html)
- [ESP-IDF 官方示例](https://github.com/espressif/esp-idf/tree/v6.0.2/examples)
