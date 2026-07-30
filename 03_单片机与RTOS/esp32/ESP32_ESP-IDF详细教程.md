# ESP32 与 ESP-IDF 6.0 详细教程

> 本文定位：承接本仓库的 `stm32_standard_library.md` 和 `freertos_api.md`，重点讲 ESP32 平台新增的工程模型、芯片差异、联网能力、系统组件和量产意识。本文不是 API 全量抄录；遇到具体字段仍应查当前芯片对应的官方文档。
>
> 基线：2026-07 的 ESP-IDF stable v6.0.2。示例以经典 ESP32 为默认目标，并使用 IDF 6.0 推荐的新 I2C、ADC 驱动。

## 目录

1. [ESP32 到底是什么](#1-esp32-到底是什么)
2. [选芯片与选框架](#2-选芯片与选框架)
3. [Windows 环境搭建](#3-windows-环境搭建)
4. [ESP-IDF 工程结构](#4-esp-idf-工程结构)
5. [编译、烧录与配置](#5-编译烧录与配置)
6. [程序入口与 FreeRTOS 运行模型](#6-程序入口与-freertos-运行模型)
7. [日志、错误处理和内存](#7-日志错误处理和内存)
8. [GPIO 与中断](#8-gpio-与中断)
9. [UART、I2C 与 SPI](#9-uarti2c-与-spi)
10. [PWM、ADC、定时器与常用外设](#10-pwmadc定时器与常用外设)
11. [NVS、分区表与文件系统](#11-nvs分区表与文件系统)
12. [Wi-Fi、事件循环与网络编程](#12-wi-fi事件循环与网络编程)
13. [HTTP、MQTT 与 TLS](#13-httpmqtt-与-tls)
14. [低功耗、看门狗与稳定性](#14-低功耗看门狗与稳定性)
15. [OTA 与安全启动](#15-ota-与安全启动)
16. [调试和常见故障](#16-调试和常见故障)
17. [从 STM32 迁移时的概念映射](#17-从-stm32-迁移时的概念映射)
18. [推荐学习路线与项目](#18-推荐学习路线与项目)

---

## 1. ESP32 到底是什么

ESP32 不是“一块固定开发板”，而是一系列 SoC。芯片集成 MCU、无线射频、RAM/ROM、外设控制器和安全模块；开发板又在芯片外围增加 Flash、USB 转串口、稳压、按键和天线。写代码前必须分清三件事：

1. **芯片型号**：ESP32、ESP32-C3、ESP32-S3、ESP32-C6 等。
2. **模组型号**：例如 WROOM、WROVER，决定 Flash、PSRAM、天线方式。
3. **开发板型号和版本**：决定 LED、按键、USB、引脚排布。

因此，“ESP32 的 LED 是几号引脚”没有通用答案。先看开发板原理图，再配置示例中的 GPIO。

### 1.1 ESP32 与 STM32 的主要差异

| 维度 | 常见 STM32 学习板 | ESP32 系列 |
|---|---|---|
| 主要优势 | 实时控制、外设丰富、系列跨度大 | Wi-Fi/蓝牙、IoT 软件栈、较高集成度 |
| 软件入口 | 裸机、标准库、HAL、RTOS | ESP-IDF，默认集成 FreeRTOS |
| 工程配置 | CubeMX/IDE 工程设置 | CMake + Kconfig + `idf.py` |
| 异步模型 | 中断、RTOS 对象 | 中断、任务、事件循环、回调 |
| 网络 | 通常外接模块或网口 | Wi-Fi 与 TCP/IP 栈深度集成 |
| 持久化 | 自己规划内部 Flash | NVS、分区表、文件系统、OTA 组件 |

ESP32 不会替代 STM32。精密控制、丰富定时器或确定性很强的场景，STM32 往往更顺手；无线联网、快速做 IoT 产品时，ESP32 通常开发效率更高。实际产品中也常见“STM32 做实时控制 + ESP32 做联网”的双 MCU 架构。

## 2. 选芯片与选框架

### 2.1 常见芯片的方向

| 型号 | 内核方向 | 适合入门的典型用途 |
|---|---|---|
| 经典 ESP32 | 双核 Xtensa，Wi-Fi + 经典蓝牙/低功耗蓝牙 | 资料最多，通用 IoT、已有存量项目 |
| ESP32-C3 | 单核 RISC-V，Wi-Fi + BLE | 成本敏感、RISC-V 入门、简单联网终端 |
| ESP32-S3 | 双核 Xtensa，增强向量能力和 USB 能力 | USB、显示、语音/视觉前处理、较复杂 UI |
| ESP32-C6 | RISC-V，Wi-Fi 6、BLE、802.15.4 | Matter/Thread/Zigbee 方向的新项目 |

选型时继续核对 GPIO 数量、ADC、USB、PSRAM、Flash、封装、温度等级和供货，而不是只看 CPU 主频。

### 2.2 Arduino Core 还是 ESP-IDF

| 需求 | 建议 |
|---|---|
| 一小时验证传感器、现成库优先 | Arduino Core |
| 系统学习、求职、量产项目、OTA/安全/性能调优 | ESP-IDF |
| 想先快后稳 | 可先 Arduino 验证器件，再迁移 ESP-IDF |

本仓库选择 ESP-IDF。Arduino Core for ESP32 底层仍建立在 ESP-IDF 能力之上，但其封装会隐藏任务、事件、错误码和资源生命周期，不适合作为唯一知识层。

## 3. Windows 环境搭建

### 3.1 推荐方式

1. 从官方入口安装 **ESP-IDF Installation Manager（EIM）**。
2. 安装 stable 版本，并让安装器管理 Python、Git、CMake、Ninja 和交叉工具链。
3. 从 EIM 打开 **IDF Terminal**，执行：

```powershell
idf.py --version
echo $env:IDF_PATH
```

4. VS Code 安装 Espressif 官方 ESP-IDF 扩展，并选择 EIM 已安装的 IDF。

不要把系统里任意 Python、MinGW CMake 和 Ninja 拼成一个 ESP-IDF 环境。能单独运行这些命令，不代表版本组合受 IDF 支持。

官方入口：

- [ESP-IDF stable：Get Started](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/)
- [Windows 命令行开始工程](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/windows-start-project.html)

### 3.2 串口检查

开发板接上数据线后，在设备管理器中确认 COM 口。常见故障：

- 只有供电没有串口：线材可能是“充电线”。
- 没有 COM 口：安装板载 USB-UART 芯片驱动，或确认原生 USB 模式。
- 烧录时一直等待：按住 BOOT，再点一下 EN/RESET；排查 GPIO0 的下载启动状态。
- 串口被占用：关闭其他串口助手和旧的 `idf.py monitor`。

## 4. ESP-IDF 工程结构

最小工程：

```text
my_project/
├── CMakeLists.txt
├── sdkconfig                 # menuconfig 生成，不建议跨工程复制
├── partitions.csv           # 可选：自定义分区表
├── main/
│   ├── CMakeLists.txt
│   ├── Kconfig.projbuild     # 可选：项目自己的配置项
│   └── main.c
└── components/              # 可选：可复用组件
    └── sensor/
        ├── CMakeLists.txt
        ├── include/sensor.h
        └── sensor.c
```

顶层 `CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(my_project)
```

`main/CMakeLists.txt`：

```cmake
idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio
)
```

要点：

- 一个 IDF 应用由多个 **component** 组成，`main` 只是特殊的应用组件。
- `REQUIRES` 会向依赖者传播头文件等使用要求；`PRIV_REQUIRES` 仅当前组件内部使用。
- 业务变大后，不要让所有文件都堆在 `main/`；按 driver/service/app 分组件。
- 外部组件优先用 IDF Component Manager 固定版本，并把依赖清单纳入版本控制。

## 5. 编译、烧录与配置

常用命令：

```powershell
idf.py set-target esp32
idf.py menuconfig
idf.py build
idf.py -p COM5 flash
idf.py -p COM5 monitor
idf.py -p COM5 flash monitor
idf.py size
idf.py size-components
idf.py fullclean
```

### 5.1 命令的含义

- `set-target`：选择芯片并重建目标相关配置。
- `menuconfig`：修改 Kconfig，结果写入 `sdkconfig`。
- `build`：CMake 配置、编译、链接并生成 bootloader、partition table 和 app 镜像。
- `flash`：按分区地址写入多个镜像。
- `monitor`：查看日志并解析异常回溯。
- `fullclean`：删除构建产物；升级 IDF、换目标或缓存异常时使用。

### 5.2 Kconfig 与代码配置

项目自己的 `Kconfig.projbuild`：

```kconfig
menu "My application"

config APP_LED_GPIO
    int "LED GPIO"
    range 0 48
    default 2

endmenu
```

代码使用：

```c
gpio_set_level((gpio_num_t)CONFIG_APP_LED_GPIO, 1);
```

Kconfig 适合编译期选择；NVS 适合运行期保存。Wi-Fi 密码写入 `sdkconfig` 只适合学习和受控开发，量产应使用配网、安全存储和 Flash Encryption 等机制。

## 6. 程序入口与 FreeRTOS 运行模型

ESP-IDF 的应用入口是：

```c
void app_main(void)
{
    // 系统启动任务会调用这里
}
```

它不是传统裸机的 `main()`。启动代码已经初始化运行时和 FreeRTOS 调度器，再调用 `app_main()`。

### 6.1 任务设计原则

- 任务应长期阻塞等待队列、通知、事件或定时，而不是空转轮询。
- 周期任务用 `vTaskDelayUntil()` 减少周期漂移。
- ISR 只做清标志、取最小数据、唤醒任务；解析、日志和耗时 I/O 放到任务。
- ISR 使用带 `FromISR` 后缀的 API，并处理 `portYIELD_FROM_ISR()`。
- 高频一对一唤醒优先考虑 task notification；传结构化数据使用 queue。
- 共享外设由单一 owner task 管理，或用 mutex 保护完整事务。

示例：

```c
static void sample_task(void *arg)
{
    TickType_t last_wake = xTaskGetTickCount();

    for (;;) {
        read_sensor();
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(1000));
    }
}
```

### 6.2 双核不是“任务自动快两倍”

经典 ESP32、S3 等部分型号有双核，但不是所有 ESP32 都双核。任务并行会带来共享数据、Cache、锁竞争和外设归属问题。先写正确的阻塞式任务模型，确有必要再研究任务亲和性和核心分配。

### 6.3 栈大小单位

不要把标准 FreeRTOS 或其他移植层的经验直接套用：在 ESP-IDF 的 FreeRTOS 移植中，`xTaskCreate()` 的栈深度参数以**字节**为单位，`uxTaskGetStackHighWaterMark()` 返回的最小剩余栈同样以**字节**为单位，而标准 FreeRTOS 文档常以 `StackType_t` 的字为单位。用高水位实测余量，打开栈溢出检查，避免凭感觉给每个任务分配巨大栈。

## 7. 日志、错误处理和内存

### 7.1 日志

```c
static const char *TAG = "sensor";

ESP_LOGI(TAG, "started");
ESP_LOGW(TAG, "sample delayed by %lu ms", (unsigned long)delay_ms);
ESP_LOGE(TAG, "read failed: %s", esp_err_to_name(err));
```

使用 `ESP_LOGx` 而不是到处 `printf`，因为它提供级别、tag、时间戳和统一过滤。不要打印密码、token、私钥和完整设备凭据。

### 7.2 错误处理

```c
esp_err_t err = sensor_read();
if (err != ESP_OK) {
    ESP_LOGE(TAG, "sensor_read failed: %s", esp_err_to_name(err));
    // 根据错误决定重试、降级、重置外设或退出当前流程
}
```

`ESP_ERROR_CHECK()` 适合“失败后程序无法继续”的初始化，也适合教学示例快速暴露错误；对网络断线、NACK、超时等运行期正常异常，应显式处理，不能动不动 abort。

### 7.3 动态内存

联网协议栈、TLS 和 JSON 会制造明显的瞬时内存峰值。至少关注：

```c
ESP_LOGI(TAG, "free heap=%u, min ever=%u",
         (unsigned)esp_get_free_heap_size(),
         (unsigned)esp_get_minimum_free_heap_size());
```

项目规则：

- 检查每次分配结果，明确所有权和释放位置。
- 高频路径优先复用固定缓冲区。
- 区分内部 RAM、DMA 能访问的内存和 PSRAM。
- TLS 握手前后记录历史最低堆，不能只看空闲堆平均值。
- 长稳测试中观察堆是否呈单调下降。

## 8. GPIO 与中断

GPIO 基本配置：

```c
gpio_config_t cfg = {
    .pin_bit_mask = 1ULL << CONFIG_APP_LED_GPIO,
    .mode = GPIO_MODE_OUTPUT,
    .pull_up_en = GPIO_PULLUP_DISABLE,
    .pull_down_en = GPIO_PULLDOWN_DISABLE,
    .intr_type = GPIO_INTR_DISABLE,
};
ESP_ERROR_CHECK(gpio_config(&cfg));
```

输入中断的正确结构是：

```text
GPIO 边沿 → 很短的 ISR → Queue/Notification → 普通任务消抖和处理
```

注意：

- GPIO 中断服务通过 `gpio_install_isr_service()` 安装，再用 `gpio_isr_handler_add()` 注册单引脚处理。
- 使用普通中断分配标志时，单引脚 ISR 不必机械地加 `IRAM_ATTR`；若分配了 `ESP_INTR_FLAG_IRAM`，ISR 及其访问的数据和函数必须满足 IRAM/DRAM 约束。
- 机械按键会抖动。仅设置边沿中断不等于完成按键驱动。
- 经典 ESP32 的部分脚是输入专用、Flash 占用脚或 strapping 脚；其他系列规则又不同。始终查目标芯片和开发板原理图。

完整示例见 [02_button_queue](examples/02_button_queue/README.md)。

## 9. UART、I2C 与 SPI

### 9.1 UART

典型初始化顺序：

1. `uart_param_config()` 设置波特率、数据位、停止位和校验。
2. `uart_set_pin()` 选择 TX/RX/RTS/CTS。
3. `uart_driver_install()` 安装驱动和接收缓冲区。
4. `uart_read_bytes()` / `uart_write_bytes()` 收发。

不要用 UART0 同时做控制台日志和二进制协议，否则日志会混入协议帧。调试口和业务口尽量分开。

串口协议必须处理“半包、粘包、校验失败、超时和缓冲区溢出”。一次 `uart_read_bytes()` 返回多少字节由当前缓冲和超时决定，不等于天然收到一个完整业务帧。

完整示例见 [03_uart_echo](examples/03_uart_echo/README.md)。

### 9.2 I2C

ESP-IDF 6.0 应使用新主机驱动：

```c
#include "driver/i2c_master.h"

i2c_master_bus_config_t bus_cfg = {
    .clk_source = I2C_CLK_SRC_DEFAULT,
    .i2c_port = I2C_NUM_0,
    .scl_io_num = GPIO_NUM_22,
    .sda_io_num = GPIO_NUM_21,
    .glitch_ignore_cnt = 7,
    .flags.enable_internal_pullup = true,
};

i2c_master_bus_handle_t bus;
ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus));
```

真实硬件建议使用合适的外部上拉。内部上拉适合低速、短线和初步验证，不是所有电容负载下都可靠。

添加设备后进行寄存器读写：

```c
i2c_device_config_t dev_cfg = {
    .dev_addr_length = I2C_ADDR_BIT_LEN_7,
    .device_address = 0x44,
    .scl_speed_hz = 100000,
};

i2c_master_dev_handle_t dev;
ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &dev_cfg, &dev));

uint8_t reg = 0x00;
uint8_t data[2];
ESP_ERROR_CHECK(i2c_master_transmit_receive(
    dev, &reg, sizeof(reg), data, sizeof(data), 100));
```

排错顺序：供电和共地 → 地址是否为 7 位 → SDA/SCL 是否接反 → 上拉 → 逻辑分析仪看 START/地址/ACK → 降低时钟 → 按数据手册检查时序。

完整扫描示例见 [04_i2c_scanner](examples/04_i2c_scanner/README.md)。

### 9.3 SPI

SPI 主机一般分两层：

1. 初始化总线：MOSI/MISO/SCLK、DMA 等。
2. 添加设备：CS、频率、mode、队列深度。

同一总线可以挂多个设备，每个设备可以有不同 CS 和时序参数。不要在多个任务中不加协调地交叉提交一个逻辑事务；需要时使用总线锁或建立 SPI owner task。

SPI 无 ACK。屏幕不亮或 Flash ID 错误时，应核对：

- CPOL/CPHA 对应的 mode。
- bit order、命令/地址/数据宽度。
- CS 建立保持时间。
- 供电电平和最大频率。
- DMA 缓冲区能力与生命周期。

## 10. PWM、ADC、定时器与常用外设

### 10.1 LEDC PWM

LEDC 适合 LED 调光、蜂鸣器和一般 PWM：

```c
ledc_timer_config_t timer = {
    .speed_mode = LEDC_LOW_SPEED_MODE,
    .duty_resolution = LEDC_TIMER_10_BIT,
    .timer_num = LEDC_TIMER_0,
    .freq_hz = 5000,
    .clk_cfg = LEDC_AUTO_CLK,
};
ESP_ERROR_CHECK(ledc_timer_config(&timer));

ledc_channel_config_t channel = {
    .gpio_num = CONFIG_APP_PWM_GPIO,
    .speed_mode = LEDC_LOW_SPEED_MODE,
    .channel = LEDC_CHANNEL_0,
    .timer_sel = LEDC_TIMER_0,
    .duty = 0,
    .hpoint = 0,
};
ESP_ERROR_CHECK(ledc_channel_config(&channel));
```

频率与分辨率互相制约：计数频率固定时，更高 PWM 频率意味着更低占空比分辨率。更新占空比通常先 `ledc_set_duty()`，再 `ledc_update_duty()`。

电机控制和互补 PWM/死区优先研究 MCPWM，而不是强行用 LEDC 拼。

### 10.2 ADC

ESP-IDF 6.0 使用 `esp_adc/adc_oneshot.h` 或连续采样驱动，不要再写 `driver/adc.h`：

```c
adc_oneshot_unit_handle_t adc;
adc_oneshot_unit_init_cfg_t unit_cfg = {
    .unit_id = ADC_UNIT_1,
};
ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc));

adc_oneshot_chan_cfg_t chan_cfg = {
    .atten = ADC_ATTEN_DB_12,
    .bitwidth = ADC_BITWIDTH_DEFAULT,
};
ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, ADC_CHANNEL_6, &chan_cfg));

int raw;
ESP_ERROR_CHECK(adc_oneshot_read(adc, ADC_CHANNEL_6, &raw));
```

原始码值不是精确电压。实际项目还要做 ADC 校准、多次采样、滤波、输入范围和源阻抗设计。不同芯片的 ADC 通道与 GPIO 映射不同。

### 10.3 定时器选择

| 需求 | 选择 |
|---|---|
| 任务级几十毫秒以上延时 | FreeRTOS delay / software timer |
| 微秒级一次或周期回调 | `esp_timer` |
| 精确计数、捕获、硬件告警 | GPTimer |
| 波形发送/接收 | RMT |
| 脉冲计数 | PCNT |
| 电机 PWM | MCPWM |

回调里不要做阻塞操作。精度需求越高，越应让硬件外设完成计数和波形，而不是让普通任务“睡眠后翻转 GPIO”。

### 10.4 TWAI（兼容 CAN 2.0）

经典 ESP32 上的控制器在 ESP-IDF 中称 TWAI。它仍需要外部 CAN 收发器，不能把 TX/RX GPIO 直接接 CANH/CANL。终端电阻、位时序、总线拓扑和接地与本仓库 CAN 文档相同。

## 11. NVS、分区表与文件系统

### 11.1 NVS

NVS 适合保存少量键值配置，例如设备名、校准参数、配网状态：

```c
nvs_handle_t handle;
ESP_ERROR_CHECK(nvs_open("app", NVS_READWRITE, &handle));
ESP_ERROR_CHECK(nvs_set_i32(handle, "offset", offset));
ESP_ERROR_CHECK(nvs_commit(handle));
nvs_close(handle);
```

注意：

- 写入后要 `nvs_commit()`。
- 高频采样数据不要每次写 NVS，会带来磨损和性能问题。
- `namespace + key` 是数据接口的一部分，升级固件时要考虑迁移和默认值。
- 机密数据不能因为“在 NVS 里”就自动安全；需要 NVS Encryption/Flash Encryption 和密钥管理。

### 11.2 分区表

典型分区包括：

- `nvs`：键值数据。
- `phy_init`：无线校准相关数据。
- `factory` 或 `ota_0`/`ota_1`：应用镜像。
- `otadata`：OTA 启动选择。
- SPIFFS/LittleFS/FAT：文件数据。

如果要 OTA，至少预留两个可切换应用槽，并保证新固件大小不超过槽位。先用 `idf.py size` 观察增长，不要到项目末期才发现分区不足。

### 11.3 文件系统

- 少量配置：NVS。
- 有目录/文件语义、日志或网页资源：LittleFS/FAT 等。
- 大量连续采集：评估外部 Flash/SD 卡、数据库或循环日志格式。

文件系统不能替代掉电一致性设计。关键更新使用临时文件 + flush/fsync + 原子重命名或双副本策略，并做真实断电测试。

## 12. Wi-Fi、事件循环与网络编程

### 12.1 初始化链路

Wi-Fi STA 的典型顺序：

```text
NVS
  → esp_netif
  → 默认 event loop
  → 默认 Wi-Fi STA netif
  → esp_wifi_init
  → 注册 Wi-Fi/IP 事件
  → 设置模式与配置
  → esp_wifi_start
  → 连接 AP
  → DHCP 获得 IP
  → 启动依赖网络的业务
```

“连接到 AP”和“拿到 IP 地址”是两个阶段。HTTP/MQTT/socket 等依赖 IP 的业务，应在 `IP_EVENT_STA_GOT_IP` 后启动或由网络管理任务统一调度。

### 12.2 事件循环

ESP-IDF 的 event loop 让组件发布事件，由注册的 handler 处理。handler 应快速返回；耗时工作投递到业务任务。

断线处理至少要考虑：

- AP 暂时消失。
- 密码错误或认证方式不匹配。
- DHCP 失败。
- 信号差、路由器重启。
- 已有 socket 因网络变化失效。

学习示例可以限定重试次数；产品应采用状态机和退避策略，防止毫秒级无限重连耗电、刷日志和拥塞。

完整示例见 [06_wifi_station](examples/06_wifi_station/README.md)。

### 12.3 socket 与连接生命周期

TCP 是字节流，不保留消息边界。应用协议必须自己定义长度前缀、分隔符或固定帧，并处理半包和粘包。网络断开后，旧 socket 通常要关闭并重新建立，不能只等待 Wi-Fi 自动重连后继续使用原 fd。

## 13. HTTP、MQTT 与 TLS

### 13.1 HTTP

ESP-IDF 提供 HTTP client/server。客户端基本流程是配置 URL/超时/证书，创建 handle，执行请求，处理状态码与响应，再 cleanup。

产品代码要限制响应长度，处理重定向、超时、断点/重试和服务端错误。不要因为 HTTP 请求返回 `ESP_OK` 就忽略 HTTP 4xx/5xx。

### 13.2 MQTT

MQTT 适合遥测和命令下发。核心设计不在“连上 broker”，而在：

- topic 命名和设备身份。
- QoS 与幂等。
- retained message 是否会产生陈旧命令。
- 离线队列的容量和丢弃策略。
- 重连后订阅恢复。
- 命令鉴权、时间戳、防重放和参数校验。

MQTT 回调中不要做长时间传感器操作或 Flash 写入，应复制必要数据并投递到任务。

### 13.3 TLS

生产设备不要关闭证书校验。常见方案：

- 固定根 CA 或使用证书 bundle。
- 每设备唯一凭据，避免全批次共享一个私钥。
- 正确的系统时间，否则证书有效期校验会失败。
- 预留证书轮换和吊销方案。

TLS 握手内存峰值明显。需要结合 `esp_get_minimum_free_heap_size()` 做压力和长稳测试。

## 14. 低功耗、看门狗与稳定性

### 14.1 低功耗

功耗优化先测量再修改。常见层次：

- Wi-Fi modem sleep：CPU 继续运行，无线按协议节能。
- Light sleep：上下文保留，较快唤醒。
- Deep sleep：大部分数字域掉电，从唤醒原因重新走启动流程。

Deep sleep 前要决定哪些状态写入 RTC memory/NVS、哪些外设需要断电、唤醒源是否会悬空。频繁写 NVS 保存“每次睡前状态”也要考虑磨损。

### 14.2 看门狗

看门狗不是“定时喂一下就完成”：

- 任务看门狗用于发现任务长时间不让出 CPU。
- 中断看门狗用于发现中断关闭太久或 ISR 卡死。
- 只有系统完成关键健康检查后才应视为健康，不能由一个独立喂狗任务掩盖业务死锁。

### 14.3 稳定性清单

- 所有队列和缓冲区都有容量上限、超时和溢出策略。
- 网络和外设失败不会进入无延时死循环。
- 每个资源都有明确 owner 和释放路径。
- 断网、AP 重启、传感器拔插、I2C 卡低、Flash 写满都做故障注入。
- 连续运行 24～72 小时，记录最低堆、任务栈水位、重连次数和复位原因。

## 15. OTA 与安全启动

### 15.1 OTA 最小闭环

1. 设备通过 HTTPS 下载新固件。
2. 验证服务器证书和固件来源。
3. 写入非当前 OTA 槽位。
4. 设置新槽位为下次启动目标并重启。
5. 新固件完成自检后标记有效。
6. 自检失败或多次崩溃时回滚。

只做到“远程写入固件”不算可靠 OTA。版本策略、断电恢复、空间检查、回滚、自检和灰度发布同样重要。

### 15.2 Secure Boot 与 Flash Encryption

- Secure Boot：只启动被授权签名的固件。
- Flash Encryption：降低直接读取外部 Flash 内容的风险。
- eFuse：保存不可逆安全配置和密钥摘要等。

eFuse 和量产安全配置可能不可逆。必须先在专用测试板验证烧录、升级、返修和密钥备份流程，不能在唯一开发板上随意试验生产配置。

## 16. 调试和常见故障

### 16.1 首选证据

1. 完整启动日志和复位原因。
2. `esp_err_t` 的名称与调用位置。
3. 异常 backtrace 对应的源码行。
4. `idf.py size-components` 的内存/Flash 占用。
5. 任务栈水位和历史最低堆。
6. 示波器或逻辑分析仪看到的真实总线波形。
7. Wi-Fi RSSI、断线 reason code、DHCP 和 socket 日志。

### 16.2 常见错误对照

| 现象 | 优先检查 |
|---|---|
| `idf.py` 找不到 | 是否在 EIM 打开的 IDF Terminal，环境是否激活 |
| 烧录连接超时 | COM 口、占用、数据线、BOOT/EN、供电 |
| 不断 brownout reset | USB 供电、电缆压降、稳压能力、无线发射峰值 |
| 启动后立即重启 | 看 reset reason、panic 和 backtrace，不要只看最后一行 |
| `Guru Meditation` | 保存完整 backtrace，确认 ELF 对应同一次构建 |
| I2C 全部无设备 | 共地、地址、接线、上拉、逻辑分析仪 |
| Wi-Fi 已连接但请求失败 | 是否已拿 IP、DNS、路由、TLS 时间/证书、socket 是否重建 |
| 随机崩溃 | 栈溢出、越界、释放后使用、竞态、ISR 违规调用 |
| 链接不到符号 | `main/CMakeLists.txt` 是否声明正确组件依赖 |

### 16.3 不要用“加延时”掩盖竞态

加 `vTaskDelay()` 后问题消失，通常说明时序改变，不说明问题被修复。应明确资源的 ready 条件，用事件、队列、通知或锁建立同步关系。

## 17. 从 STM32 迁移时的概念映射

| STM32 常见概念 | ESP-IDF 对应思路 |
|---|---|
| `main()` + `while (1)` | `app_main()` 创建/启动任务，任务阻塞等待事件 |
| RCC 外设时钟使能 | 多数由驱动安装与资源管理封装，仍需理解时钟来源 |
| NVIC + 外设 IRQHandler | 驱动注册 ISR/回调，再通知任务 |
| HAL handle | IDF 中各种 bus/device/channel handle |
| CubeMX 配置 | Kconfig、代码配置结构体、开发板原理图 |
| `HAL_Delay()` | `vTaskDelay()` / `vTaskDelayUntil()`，高精度用硬件或 `esp_timer` |
| Flash 参数页 | NVS + 分区表 |
| LwIP 自己集成 | `esp_netif` + Wi-Fi + LwIP 已集成 |
| Bootloader 升级 | IDF OTA 分区、回滚、安全组件 |

最重要的迁移不是 API 改名，而是从“单循环控制所有东西”转向“组件 + 事件 + 任务 + 明确资源生命周期”。

## 18. 推荐学习路线与项目

### 18.1 四阶段路线

第一阶段，板级基础：

- 跑通 blink、按键中断、UART、I2C 扫描。
- 学会 menuconfig、日志、错误码和查看原理图。

第二阶段，RTOS 与组件化：

- 完成 producer → processor → logger 流水线。
- 把传感器封装成独立 component。
- 实测任务栈水位、队列满和超时策略。

第三阶段，联网闭环：

- Wi-Fi 状态机、断线重连。
- HTTP/MQTT over TLS。
- NVS 配置、时间同步、离线缓存。

第四阶段，产品化：

- 自定义分区、OTA 自检回滚。
- 看门狗、低功耗、24～72 小时长稳。
- Flash Encryption/Secure Boot 在专用板验证。

### 18.2 三个递进项目

1. **联网温湿度计**：I2C 传感器 → 滤波 → Wi-Fi → MQTT TLS，上报同时记录最低堆和断线次数。
2. **本地配置网关**：SoftAP 配网 → NVS 保存配置 → STA 联网 → HTTP 状态页 → 恢复出厂按键。
3. **可升级采集终端**：多传感器、离线环形缓存、MQTT 重传、OTA 自检回滚、看门狗、功耗测试。

每个项目都保留：原理图、README、版本锁定、配置说明、日志样例、故障注入记录、内存/栈数据和一次长稳报告。这样的项目才真正能成为简历证据。

## 官方资料

- [ESP-IDF v6.0.2 Programming Guide](https://docs.espressif.com/projects/esp-idf/en/v6.0.2/esp32/)
- [ESP-IDF stable Get Started](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/)
- [GPIO 驱动](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/gpio.html)
- [新 I2C 驱动](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/i2c.html)
- [Wi-Fi 编程模型](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/wifi.html)
- [Event Loop](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/esp_event.html)
- [ESP-IDF v6.0 迁移指南](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/migration-guides/release-6.x/6.0/index.html)
- [官方示例仓库](https://github.com/espressif/esp-idf/tree/v6.0.2/examples)
