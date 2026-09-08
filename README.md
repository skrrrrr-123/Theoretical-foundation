# 嵌入式 Linux 开发工程师学习仓库

本仓库按"从 MCU 到嵌入式 Linux"的学习路线组织，编号即建议的学习顺序（已掌握的板块可跳过）。原有笔记与后来编写的补充文档已按主题合并——每篇补充文档开头都有"本文定位"，说明它承接哪份原有笔记、只讲原笔记没讲的部分。

## 目录总览

### 00_环境与测试指南
| 文档 | 说明 |
|---|---|
| WSL与虚拟机测试指南 | 每类实验在哪测（WSL2 / Ubuntu 虚拟机 / QEMU / 真板）的对照表与完整搭建步骤 |

### 01_C语言与CPP
| 文档 | 说明 |
|---|---|
| C_CPP_Pointers_Guide.md | C/C++ 指针入门：指针算术、函数指针、常见陷阱 |
| c_language_deep.md | C 深入：内存四区、位操作、container_of、volatile、环形缓冲、状态机 |
| C++知识大全.md | C++ 语法全览：OOP、模板、STL、智能指针、移动语义、多线程 |
| C++两周学习指南_嵌入式Linux应用方向.md | 嵌入式定向 C++ 工程实践：UniqueFd、所有权、BlockingQueue、Sanitizer |
| Cpp对象模型与虚函数表.md | 【补充】vptr/vtable 布局、多继承、RTTI 开销、嵌入式禁用虚函数的取舍 |
| 内存序与无锁编程.md | 【补充】六种 memory_order、ARM 弱内存模型、CAS、SPSC 无锁环形缓冲 |

### 02_算法

[LeetCode Hot 100 精讲](02_算法/README.md)：按官网 17 类覆盖全部 100 题，每类包含必要理论，每题包含解题推导、正确性说明、手算过程、C++17 实现、复杂度与易错点。配套本地测试直接编译文档代码，详见目录内的实践指南。

### 03_单片机与RTOS
| 内容 | 说明 |
|---|---|
| freertos_api.md / stm32_standard_library.md | FreeRTOS 与 STM32 标准库 API 速查手册 |
| STM32标准库之后的HAL学习建议.md | 标准库到 Cube HAL/LL 的迁移重点、API 对照与 7 天练习路线 |
| 嵌入式知识问答.md | STM32/FreeRTOS 面试八股 23 题 |
| esp32/ | ESP32 + ESP-IDF 6.0 系统教程、学习路线与 6 个可独立编译示例 |
| code/ | FreeRTOS 示例、STM32 外设示例、SPI Flash、PID 控制器（教学示例，未上板验证） |

### 04_通信协议

| 文档 | 说明 |
|---|---|
| 嵌入式通信协议详解_I2C_SPI_UART.md | 三大板级协议：时序、帧格式、HAL 代码 |
| CAN_Communication_Guide.md | CAN 全景：物理层、帧格式、仲裁、CANopen/J1939/UDS |
| CAN总线学习笔记_江协科技课程复盘.md | bxCAN 寄存器级配置、位时序计算、过滤器 |
| RS485_ModbusRTU_MQTT.md | 【补充】RS-485 方向控制、Modbus RTU 主站完整实现、MQTT 客户端实战 |
| TLS与OpenSSL实操.md | 【补充·应用向】自建 PKI、OpenSSL C API、MQTT over TLS、mbedTLS 选型、证书运维坑 |

### 05_Linux基础与工具链
| 文档 | 说明 |
|---|---|
| linux概述.md / embedded_linux_overview.md | Linux 与嵌入式 Linux 全景 |
| linux_base_knowledge.md | 前置基础：命令、用户态/内核态、MMU/Cache 概念、网络原理 |
| 嵌入式Linux开发指南.md | 从命令行到驱动入门的完整路线图 |
| gcc_and_g++.md | 编译四阶段、静/动态库、交叉编译、ELF 工具、体积优化 |
| makefile.md | Makefile 规则、函数、自动依赖、交叉编译模板 |
| CMake与单元测试.md | 【补充】现代 CMake、toolchain 文件、temperature_monitor 迁移实战、Unity+CTest、CI |
| 第三方库集成与交叉编译.md | 【补充·应用向】cJSON/libcurl/libmodbus 实战、Autotools/CMake/pkg-config 交叉编译、部署与排错 |
| git工作流.md | 【补充·应用向】对象模型与三棵树、分支/merge/rebase、bisect、团队协作与提交规范 |
| 静态分析与代码规范.md | 【补充·应用向】clang-format/clang-tidy/cppcheck、编译器警告进阶、Doxygen、pre-commit/CI 集成 |
| Linux综合自测卷.md | 带批改的综合自测卷（原 linux/text/text1.md） |

### 06_Linux系统编程

| 内容 | 说明 |
|---|---|
| linux_system_programming.md | 系统编程总纲：文件IO、进程线程、IPC、socket、termios |
| linux-text/ | 12 个可编译练习（hello→fileio→process→thread→epoll→shm→tcp→udp→serial→inotify→unix socket→supervisor），每例带详解文档，另有 82 题自测卷 |
| epoll并发服务器与TCP分帧.md | 【补充】非阻塞 IO、LT/ET、长度前缀分帧、完整多客户端心跳服务器、Reactor 演进 |
| 信号深度_daemon化_systemd集成.md | 【补充】async-signal-safe、SIGCHLD、信号线程、supervisor 缺陷修复版、双 fork、systemd unit |
| sqlite3数据存储与掉电安全.md | 【补充·应用向】C API、WAL/事务、多线程访问、fsync 与原子写入、断网续传设计 |
| 线程池与应用架构.md | 【补充·应用向】线程池完整实现、面向对象的 C、事件总线、表驱动状态机、错误码体系 |

### 07_Linux内核与驱动
| 文档 | 说明 |
|---|---|
| 进程调度与内存管理.md | 【补充】CFS/实时调度、伙伴系统/slab、kmalloc vs vmalloc、页表缺页、系统调用路径 |
| 内核同步机制与中断上下文.md | 【补充】spinlock 三变体、RCU、原子操作与屏障、lockdep、与 pthread 对照 |
| linux_kernel_build.md | 内核配置编译、模块机制、外部模块 Makefile |
| linux_driver_basic.md | 字符设备完整框架、ioctl、platform_driver |
| device_tree.md | 设备树语法、compatible 匹配、pinctrl/GPIO/中断属性、排查方法 |
| 中断驱动_底半部_内核定时器.md | 【补充】request_irq、等待队列、tasklet/workqueue/threaded_irq、定时器消抖、按键驱动三件套 |
| I2C_SPI设备驱动实战.md | 【补充】i2c_driver SHT30 完整案例、regmap、spi_driver、i2c-dev/spidev、IIO |
| misc_sysfs_input_poll_mmap.md | 【补充】misc 设备、DEVICE_ATTR、input 子系统、驱动侧 poll/mmap 实现 |

建议顺序：先读两篇内核原理 → kernel_build → driver_basic → device_tree → 三篇驱动进阶。

### 08_UBoot与系统构建
| 文档 | 说明 |
|---|---|
| uboot_bootloader.md | U-Boot 命令、环境变量、三种启动方式、排错 |
| UBoot与设备树进阶.md | 【补充】DM 驱动模型、SPL、env 存储、fdt 命令、FIT 签名、clocks/resets 属性、overlay |
| rootfs_build.md | BusyBox 手工 rootfs、NFS 根、镜像制作、Buildroot |
| Yocto_systemd_udev_OTA.md | 【补充】Yocto layer/recipe、systemd 深入、udev 规则、initramfs、A/B 分区 OTA |

### 09_体系结构与调试
| 文档 | 说明 |
|---|---|
| ARM体系结构.md | 【补充】EL0~EL3、ATF 启动信任链、AAPCS64、GIC、MMU/Cache/DMA 一致性、与 Cortex-M 对照 |
| 调试实战_用户态与内核态.md | 【补充】gdb/coredump/gdbserver、valgrind/ASan/TSan、oops 解读、ftrace、perf |
| 网络抓包分析_tcpdump与Wireshark.md | 【补充·应用向】BPF 过滤器、TCP 重传/RST/零窗口识别、抓自己服务器与 MQTT 流量、诊断决策树 |

### 10_应用项目实战
temperature_monitor：多模块 C 工程（配置解析、传感器抽象、日志、信号处理、交叉编译 Makefile）。升级方向见下面"实践清单"。

### 11_可选方向
| 文档 | 说明 |
|---|---|
| GUI与多媒体方向概览.md | 【补充·应用向】Qt vs LVGL 选型对比与最小上手、V4L2/ALSA 概览、各方向岗位画像——选定方向后可要求展开成完整教程 |

## 建议学习路线（应用开发方向为主线）

主线（按顺序推进，全部可在 WSL 中动手，环境搭建看 00）：

1. **系统编程实战**：06 的 epoll 并发服务器篇 —— 把完整的多客户端服务器敲出来跑通，这是应用岗最核心的能力跃迁。
2. **服务化与架构**：06 的信号/daemon/systemd 篇 + 线程池与应用架构篇 —— 会写"长期运行、可被 systemd 管理、结构清晰"的服务程序。
3. **工程化**：05 的 git工作流篇（立刻 `git init` 本仓库）→ CMake 篇（迁移 temperature_monitor 练手）→ 静态分析与代码规范篇。
4. **调试能力**：09 调试实战的用户态部分 + 网络抓包篇，配合自己写的服务器实练。
5. **数据与接入**：05 第三方库集成篇 → 06 sqlite3 篇 → 04 的 MQTT/Modbus 篇 → 04 TLS 篇 —— 应用岗的存储、上云与安全三件套。
6. **项目落地**：10 —— 按下面"实践清单"把以上能力组合成作品集项目。
7. **可选方向**：读 11 的概览决定是否走 GUI/多媒体线。

面试八股（碎片时间反复过自测题）：07 两篇内核原理（应用岗面试也必问调度/内存）+ 01 两篇 C++ 进阶。

学有余力再学（驱动/BSP 线，不阻塞主线）：07 的驱动三篇、08 U-Boot/Yocto、09 ARM 体系结构 —— 应用岗了解即可，转 BSP/驱动岗时再深入。

## 实践清单（文档替代不了、只能亲手完成的）

按建议顺序排列，完成一项勾一项。这些是"会了"与"能干活"的分界线，也是简历素材的唯一来源。

- [ ] **git 管起来**：`git init` 本仓库，之后每完成一个练习/项目就提交一次（落地方法见 05 的 git工作流篇最后一节）
- [ ] **epoll 服务器亲手实现**：照 06 的文档把多客户端心跳服务器写出来，多终端测试，并用 09 抓包篇的方法在 wire 上验证自己的分帧
- [ ] **温度监控 2.0（毕业项目）**：把 10 的项目重构为 epoll+timerfd 事件驱动、多线程采集、sqlite 本地存储、MQTT(TLS) 上报、systemd 托管、CMake 构建、Unity 单元测试、clang-format/clang-tidy 全绿 —— 一个项目把所有应用向文档串起来
- [ ] **Modbus 数据网关（第二作品）**：串口 Modbus 主站轮询 → sqlite 缓存与断网续传 → MQTT 上云、JSON 配置热加载
- [ ] **上板闭环（应用岗版）**：用厂商 SDK 交叉编译自己的程序 → 部署上板（LQ560 或任意 ARM 板）→ gdbserver 远程调试 → systemd 开机自启，全程留记录
- [ ] **24 小时长稳测试**：让自己的服务连跑 24h+，valgrind 确认无泄漏、记录内存曲线 —— 面试时的"稳定性故事"
- [ ] **读一个开源项目源码**：推荐 libmodbus 或 mosquitto（与本仓库技术栈重合），留阅读笔记
- [ ] **算法刷题留记录**：按 [Hot 100 学习导航](02_算法/README.md) 完成 100 题；先独立思考，再阅读精讲、运行测试，并在复习表中记录错因与二刷结果
- [ ] **系统级上板闭环（学有余力/转 BSP 岗才必须）**：U-Boot → 内核 → dts → rootfs 在真板上完整跑通

## 历史结构说明

2026-07 将原 `补充/` 文件夹（15 篇缺口文档）与原有目录（c++、linux、linux-text、mcu、stm32sample、通信协议、算法、应用开发实例及根目录散落文件）按主题合并为现在的编号结构；会话规划文件（findings/progress/task_plan）归档至 `.planning/`。所有文档内容原样保留，仅移动位置并修正了文档间的路径引用。随后确定以应用开发为主线，追加 8 篇应用向文档（标注【补充·应用向】：第三方库集成、sqlite3、线程池架构、TLS、抓包分析、git 工作流、静态分析、GUI/多媒体概览）。
