#!/bin/bash
# mimopro 仓库目录合并脚本（只跑一次；跑完可删除本脚本）
set -e
cd "$(dirname "$0")"

mkdir -p 01_C语言与CPP 02_算法 03_单片机与RTOS/code 04_通信协议 05_Linux基础与工具链 06_Linux系统编程 07_Linux内核与驱动 08_UBoot与系统构建 09_体系结构与调试 10_应用项目实战

# 01 C/C++
mv C_CPP_Pointers_Guide.md 01_C语言与CPP/
mv "c++/C++知识大全.md" "c++/C++两周学习指南_嵌入式Linux应用方向.md" 01_C语言与CPP/
mv linux/c_language_deep.md 01_C语言与CPP/
mv 补充/04_Cpp进阶/*.md 01_C语言与CPP/

# 02 算法
mv 算法/*.md 02_算法/

# 03 单片机与RTOS
mv mcu/*.md 嵌入式知识问答.md 03_单片机与RTOS/
mv freertos_event_counting.c freertos_led_timer.c freertos_uart_demo.c stm32_peripherals.c stm32_spi_flash.c pid_controller.c pid_controller.h pid_example.c 03_单片机与RTOS/code/
mv stm32sample/*.c 03_单片机与RTOS/code/

# 04 通信协议
mv CAN_Communication_Guide.md 嵌入式通信协议详解_I2C_SPI_UART.md 04_通信协议/
mv 通信协议/*.md 04_通信协议/
mv 补充/08_通信协议补充/*.md 04_通信协议/

# 05 Linux基础与工具链
mv linux/linux-base/linux_base_knowledge.md linux/linux概述.md linux/embedded_linux_overview.md linux/gcc_and_g++.md linux/makefile.md 05_Linux基础与工具链/
mv 嵌入式Linux开发指南.md 05_Linux基础与工具链/
mv linux/text/text1.md 05_Linux基础与工具链/Linux综合自测卷.md
mv 补充/05_工程化与调试/CMake与单元测试.md 05_Linux基础与工具链/

# 06 Linux系统编程
mv linux/linux_system_programming.md 06_Linux系统编程/
mv 补充/03_系统编程进阶/*.md 06_Linux系统编程/
mv linux-text 06_Linux系统编程/

# 07 内核与驱动
mv linux/linux_kernel_build.md linux/linux_driver_basic.md linux/device_tree.md 07_Linux内核与驱动/
mv 补充/01_内核原理/*.md 07_Linux内核与驱动/
mv 补充/02_驱动进阶/*.md 07_Linux内核与驱动/

# 08 UBoot与系统构建
mv linux/uboot_bootloader.md linux/rootfs_build.md 08_UBoot与系统构建/
mv 补充/07_底层与体系结构/UBoot与设备树进阶.md 08_UBoot与系统构建/
mv 补充/06_构建与系统集成/*.md 08_UBoot与系统构建/

# 09 体系结构与调试
mv 补充/07_底层与体系结构/ARM体系结构.md 09_体系结构与调试/
mv 补充/05_工程化与调试/调试实战_用户态与内核态.md 09_体系结构与调试/

# 10 应用项目实战
mv 应用开发实例/README.md 应用开发实例/01_temperature_monitor 10_应用项目实战/

# 会话规划文件归档
mv findings.md progress.md task_plan.md .planning/

# 旧的补充README已被新根README取代
rm 补充/README.md

# 清理空目录
rmdir "c++" mcu stm32sample 通信协议 算法 应用开发实例 linux/linux-base linux/text linux 补充/01_内核原理 补充/02_驱动进阶 补充/03_系统编程进阶 补充/04_Cpp进阶 补充/05_工程化与调试 补充/06_构建与系统集成 补充/07_底层与体系结构 补充/08_通信协议补充 补充

echo "=== 目录搬移完成 ==="
