#!/bin/bash
# 修正合并后各 md 文档中的旧路径引用（只跑一次，重复运行会产生双重前缀；跑完可删除本脚本）
set -e
cd "$(dirname "$0")"

find . -name "*.md" -not -path "./.planning/*" -not -path "./README.md" -print0 | \
xargs -0 sed -i \
  -e 's|linux/linux-base/linux_base_knowledge.md|05_Linux基础与工具链/linux_base_knowledge.md|g' \
  -e 's|linux/gcc_and_g++.md|05_Linux基础与工具链/gcc_and_g++.md|g' \
  -e 's|linux/makefile.md|05_Linux基础与工具链/makefile.md|g' \
  -e 's|linux/linux_system_programming.md|06_Linux系统编程/linux_system_programming.md|g' \
  -e 's|linux/linux_kernel_build.md|07_Linux内核与驱动/linux_kernel_build.md|g' \
  -e 's|linux/linux_driver_basic.md|07_Linux内核与驱动/linux_driver_basic.md|g' \
  -e 's|linux/device_tree.md|07_Linux内核与驱动/device_tree.md|g' \
  -e 's|linux/uboot_bootloader.md|08_UBoot与系统构建/uboot_bootloader.md|g' \
  -e 's|linux/rootfs_build.md|08_UBoot与系统构建/rootfs_build.md|g' \
  -e 's|linux/c_language_deep.md|01_C语言与CPP/c_language_deep.md|g' \
  -e 's|linux/embedded_linux_overview.md|05_Linux基础与工具链/embedded_linux_overview.md|g' \
  -e 's|linux/linux概述.md|05_Linux基础与工具链/linux概述.md|g' \
  -e 's|linux/text/text1.md|05_Linux基础与工具链/Linux综合自测卷.md|g' \
  -e 's|c++/C++知识大全.md|01_C语言与CPP/C++知识大全.md|g' \
  -e 's|c++/C++两周学习指南_嵌入式Linux应用方向.md|01_C语言与CPP/C++两周学习指南_嵌入式Linux应用方向.md|g' \
  -e 's|应用开发实例/|10_应用项目实战/|g' \
  -e 's|linux-text/|06_Linux系统编程/linux-text/|g' \
  -e 's|mcu/freertos_api.md|03_单片机与RTOS/freertos_api.md|g' \
  -e 's|mcu/stm32_standard_library.md|03_单片机与RTOS/stm32_standard_library.md|g' \
  -e 's|stm32sample/|03_单片机与RTOS/code/|g' \
  -e 's|嵌入式通信协议详解_I2C_SPI_UART.md|04_通信协议/嵌入式通信协议详解_I2C_SPI_UART.md|g' \
  -e 's|stm32_spi_flash.c|03_单片机与RTOS/code/stm32_spi_flash.c|g'

echo "=== 引用修正完成 ==="
