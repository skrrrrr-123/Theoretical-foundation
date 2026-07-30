# I2C 与 SPI 设备驱动实战（Linux 内核侧）

> **本文定位**：本仓库已有《04_通信协议/嵌入式通信协议详解_I2C_SPI_UART.md》讲透了 I2C/SPI 的电气特性、时序与 STM32 HAL 层用法（含 SHT30 裸机读取、W25Q Flash JEDEC ID 读取），`07_Linux内核与驱动/device_tree.md` 第十一、十二章讲了 I2C/SPI 设备树子节点写法。**这两块内容本文不再重复**。本文承接它们，专讲空白部分——Linux 内核里的 I2C/SPI 子系统：驱动模型分层、内核 API、regmap、完整可编译的驱动案例、用户态直接访问路径、IIO 子系统与实战调试。读者应已具备 C、Linux 系统编程、Makefile/交叉编译基础，并读过字符设备驱动框架，本文直接进入深水区。

## 目录

1. [Linux I2C 子系统分层架构](#1-linux-i2c-子系统分层架构)
2. [I2C 内核 API：i2c_transfer 与 SMBus 家族](#2-i2c-内核-apii2c_transfer-与-smbus-家族)
3. [完整案例一：SHT30 温湿度传感器 i2c_driver](#3-完整案例一sht30-温湿度传感器-i2c_driver)
4. [regmap：寄存器访问的统一抽象](#4-regmap寄存器访问的统一抽象)
5. [Linux SPI 子系统](#5-linux-spi-子系统)
6. [完整案例二：W25Q64 SPI 驱动骨架](#6-完整案例二w25q64-spi-驱动骨架)
7. [用户态路径：i2c-dev 与 spidev](#7-用户态路径i2c-dev-与-spidev)
8. [IIO 子系统：传感器驱动的标准归宿](#8-iio-子系统传感器驱动的标准归宿)
9. [调试手段：i2c-tools、逻辑分析仪与排查表](#9-调试手段i2c-tools逻辑分析仪与排查表)
10. [面试高频问答](#10-面试高频问答)
11. [自测题](#11-自测题)
12. [自测题参考答案](#12-自测题参考答案)

> **内核版本说明**：本文代码以 Linux 5.15 ~ 6.x 为基准。涉及版本差异的地方（probe 函数签名、remove 返回值等）会单独标注，方便你在 4.19/5.4/5.10 等常见 BSP 内核上移植。

---

## 1. Linux I2C 子系统分层架构

### 1.1 为什么要分层

在 STM32 裸机上（见仓库 `stm32_peripherals.c` 里的 `SHT30_ReadData()`），"控制器操作"和"设备逻辑"是揉在一起的：你直接操作 I2C1 的寄存器产生 START/STOP，再按 SHT30 手册拼命令。换一块板子（I2C 控制器不同）或换一个传感器，代码都要大改。

Linux 的解法是把 I2C 世界切成三个角色，两两解耦：

```text
┌─────────────────────────────────────────────────────────┐
│  i2c_driver（设备驱动层）                                 │
│  懂"芯片逻辑"：SHT30 的命令、EEPROM 的页写、RTC 的寄存器   │
│  不关心 START/STOP 怎么产生                               │
├─────────────────────────────────────────────────────────┤
│  i2c-core（核心层，drivers/i2c/i2c-core-*.c）             │
│  路由与匹配：把 driver 和 client 配对，把传输请求          │
│  转发给正确的 adapter                                     │
├─────────────────────────────────────────────────────────┤
│  i2c_adapter + i2c_algorithm（控制器/总线驱动层）          │
│  懂"波形怎么发"：操作 SoC 的 I2C 控制器寄存器，             │
│  或用 GPIO 模拟（i2c-gpio）                               │
└─────────────────────────────────────────────────────────┘
```

三个核心数据结构的关系：

| 结构体 | 代表什么 | 谁创建 | 关键成员 |
|--------|---------|--------|----------|
| `i2c_adapter` | **一条 I2C 总线**（一个控制器），对应 `/dev/i2c-N` 的 N | SoC 的 I2C 控制器驱动（如 `i2c-imx.c`）在 probe 时注册 | `algo`（怎么发波形）、`nr`（总线号）|
| `i2c_client` | **总线上的一个从设备**（一个 7 位地址） | i2c-core 解析设备树子节点时自动创建 | `addr`（从机地址）、`adapter`（挂在哪条总线）、`dev`（内嵌 device）|
| `i2c_driver` | **一类设备的驱动逻辑** | 你写的驱动模块注册 | `probe`/`remove`、`of_match_table`、`id_table` |

一句话记忆（面试可直接说）：**adapter 是"路"，client 是"路上的一户人家"（门牌号 = 从机地址），driver 是"会修某种电器的师傅"；i2c-core 负责按门牌和电器型号，把师傅派到对的人家。**

### 1.2 从设备树 compatible 到 probe 的完整流程（面试高频）

这是 I2C 驱动面试第一大题。完整链路如下，每一步都能在内核源码里找到对应函数：

```text
① U-Boot 把 dtb 传给内核
        │
② 内核启动早期 unflatten_device_tree()：dtb → device_node 树（内存中）
        │
③ of_platform_populate()：为 SoC 级节点（含 I2C 控制器节点，
   如 i2c@ff180000）创建 platform_device
        │
④ SoC 的 I2C 控制器驱动（platform_driver）compatible 匹配成功 → probe
   probe 里调用 i2c_add_adapter() / i2c_add_numbered_adapter()
        │
⑤ i2c_register_adapter() 内部调用 of_i2c_register_devices()：
   遍历该控制器节点下的所有子节点（如 sht30@44），
   读出 reg 属性作为从机地址，创建 i2c_client
   （client->name 取 compatible 去掉厂商前缀后的部分）
        │
⑥ i2c_client 注册进 i2c_bus_type 总线 → 触发总线匹配
        │
⑦ i2c_device_match()（drivers/i2c/i2c-core-base.c）按优先级尝试：
   a. of_driver_match_device()  → 比对 driver 的 of_match_table
      和节点的 compatible（这是设备树系统的主路径）
   b. ACPI 匹配（x86 平台）
   c. i2c_match_id()            → 比对 driver 的 id_table 和 client->name
        │
⑧ 匹配成功 → really_probe() → 你的 xxx_probe(client) 被调用
```

几个面试官爱追问的细节：

- **匹配优先级**：`of_match_table` > ACPI > `id_table`。同时提供两张表时，设备树系统走 of 表。
- **为什么还要写 id_table**：兼容旧的板级代码注册方式（`i2c_board_info`）和用户态 `new_device` 接口；而且部分内核版本中，如果没有 of 表，i2c-core 会**把 compatible 的厂商前缀剥掉**（`"sensirion,sht30"` → `"sht30"`）再去撞 id_table——这是 I2C 总线特有的兜底逻辑（`i2c_of_match_device_sysfs()`），platform 总线没有。
- **probe 什么时候不被调用**：节点 `status = "disabled"`；父控制器驱动没就绪（可能触发 `-EPROBE_DEFER` 延迟探测）；compatible 拼写不一致；驱动没编入/没 insmod。排查方法见 `07_Linux内核与驱动/device_tree.md` 第十七章。
- **probe 时设备真的在总线上吗**：不一定！i2c-core 创建 client 只依据设备树描述，**不做硬件探测**。设备没焊、地址错，也照样 probe。所以规范的驱动会在 probe 里读一次芯片 ID 或做一次通信验证（见第 3 章案例）。

### 1.3 不经设备树的三种建 client 方式（了解即可）

| 方式 | 场景 | 用法 |
|------|------|------|
| 用户态动态创建 | 调试神器 | `echo sht30 0x44 > /sys/bus/i2c/devices/i2c-1/new_device` |
| `i2c_board_info` 数组 | 无设备树的老平台 | `i2c_register_board_info()`，已很少用 |
| `detect` 回调 | 地址可枚举的老设备 | driver 提供 `.detect` + `.address_list`，core 自动扫描，现代驱动基本不用 |

### 1.4 常见坑与排错表

| 现象 | 可能原因 | 排查手段 |
|------|---------|----------|
| insmod 成功但 probe 不执行 | compatible 不匹配；节点 disabled；父控制器没 probe | `cat /sys/firmware/devicetree/.../compatible` 与驱动逐字符比对；`dmesg \| grep -i probe` |
| probe 执行但设备实际不存在 | i2c-core 不做硬件探测 | probe 里主动读芯片 ID 验证 |
| `/sys/bus/i2c/devices/` 下没有 1-0044 | 设备树子节点没写进控制器节点内部，或 reg 缺失 | 反编译 dtb 确认层级（见 device_tree.md 第二章）|
| probe 返回 -EPROBE_DEFER 后再也不来了 | 依赖的资源（供电/时钟/GPIO）永远拿不到 | `cat /sys/kernel/debug/devices_deferred` |
| 两个驱动抢同一个设备 | of 表和 id_table 撞名，或 spidev 类通配 | `ls -l /sys/bus/i2c/devices/1-0044/driver` 看实际绑定者 |

---

## 2. I2C 内核 API：i2c_transfer 与 SMBus 家族

### 2.1 最底层：i2c_transfer 与 i2c_msg

内核里一切 I2C 通信最终都落到 `i2c_transfer()`：

```c
struct i2c_msg {
    __u16 addr;    /* 7 位从机地址（不含读写位，和 STM32 HAL 左移一位的习惯不同！）*/
    __u16 flags;   /* 0 = 写；I2C_M_RD = 读；还有 I2C_M_TEN/I2C_M_NOSTART 等 */
    __u16 len;     /* buf 长度 */
    __u8 *buf;     /* 数据缓冲区 */
};

/* 一次调用发出 num 条消息：
 * 消息之间是 Repeated Start（不释放总线），最后一条结束后才发 STOP */
int i2c_transfer(struct i2c_adapter *adap, struct i2c_msg *msgs, int num);
```

**关键语义**（面试高频）：

1. **一次 `i2c_transfer` 调用 = 一次原子的总线事务**。多条 msg 之间用 Repeated Start 连接，中间不会被其他 client 的传输插队（adapter 内部有互斥锁）。典型用途：EEPROM 的"先写寄存器地址、Repeated Start、再读数据"必须放在同一次调用的两条 msg 里，拆成两次调用就可能被别的传输插在中间。
2. **可能睡眠**：底层控制器驱动通常用中断 + `wait_for_completion()` 等传输完成，因此 `i2c_transfer` **只能在进程上下文调用**，不能出现在中断处理函数、tasklet、持有自旋锁的临界区里。这也是为什么 I2C 设备的中断处理几乎都用 threaded irq（`request_threaded_irq`）。
3. `addr` 是 7 位裸地址。仓库 STM32 HAL 代码里 `0xA0 = 0x50 << 1` 的写法在这里对应 `addr = 0x50`，左移由 adapter 驱动完成。混淆这一点是"i2cdetect 扫得到、驱动读不通"的头号原因。

两个薄封装（内部就是单条 msg 的 `i2c_transfer`）：

```c
int i2c_master_send(const struct i2c_client *client, const char *buf, int count); /* 纯写 */
int i2c_master_recv(const struct i2c_client *client, char *buf, int count);       /* 纯读 */
/* 返回值：成功返回实际传输字节数，失败返回负错误码 */
```

### 2.2 SMBus API 族

SMBus 是 I2C 的一个严格子集（固定了几种事务格式、限制时钟拉伸时间、要求 35ms 超时）。内核为这些固定格式提供了便捷 API，**寄存器型设备优先用它们**：

| API | 总线事务 | 典型用途 |
|-----|---------|----------|
| `i2c_smbus_read_byte_data(client, reg)` | S-写reg-Sr-读1字节-P | 读 8 位寄存器 |
| `i2c_smbus_write_byte_data(client, reg, val)` | S-写reg-写1字节-P | 写 8 位寄存器 |
| `i2c_smbus_read_word_data(client, reg)` | 读 2 字节（**低字节在前**） | 读 16 位寄存器 |
| `i2c_smbus_read_word_swapped(client, reg)` | 同上但交换字节序 | 大端 16 位寄存器（TMP102 等大多数传感器）|
| `i2c_smbus_read_i2c_block_data(client, reg, len, buf)` | 连续读 len 字节（≤32）| 批量读 |
| `i2c_smbus_read_byte(client)` / `write_byte` | 不带寄存器地址的裸读写 | 简单设备 |

**SMBus API 的兼容性魔法**（面试点）：如果 adapter 硬件原生支持 SMBus 事务（`I2C_FUNC_SMBUS_*` 能力位），直接走硬件；如果只支持裸 I2C（`I2C_FUNC_I2C`），i2c-core 会自动用 `i2c_transfer` **仿真**出 SMBus 事务（`i2c_smbus_xfer_emulated()`）。反过来不成立——只支持 SMBus 的控制器（某些 PC 芯片组）发不出任意长度的裸 I2C 传输。所以驱动在 probe 里必须声明自己需要什么能力：

```c
/* 用 i2c_transfer/i2c_master_send 的驱动 */
if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C))
        return -EOPNOTSUPP;

/* 只用 SMBus 字节/字读写的驱动（兼容面更广）*/
if (!i2c_check_functionality(client->adapter,
                             I2C_FUNC_SMBUS_BYTE_DATA | I2C_FUNC_SMBUS_WORD_DATA))
        return -EOPNOTSUPP;
```

### 2.3 i2cdetect 的原理（面试高频）

`i2cdetect -y 1` 逐个地址"点名"，其本质是：

1. 通过 `/dev/i2c-1`（i2c-dev 模块提供）对 0x03~0x77 的每个地址发起一次**探测事务**；
2. 默认策略分地址段：对 **0x30-0x37、0x50-0x5F** 用 **SMBus Read Byte**（发地址+读一字节），其余地址用 **SMBus Quick Write**（只发地址字节+写位，不传数据）。原因：Quick Write 对某些芯片（如部分 EEPROM 的写保护状态机、某些电池管理芯片）有副作用甚至会写坏数据，而 EEPROM 集中在 0x50 段；反过来 Read Byte 会让某些芯片状态机前进一步。可用 `-q`/`-r` 强制统一策略；
3. 从机在地址字节后拉低 SDA（ACK）→ 显示地址号；无 ACK → 显示 `--`；
4. 显示 **`UU`** 表示该地址已被内核驱动绑定（i2c-dev 探测前检查 `/sys` 中是否有 driver 绑定，跳过探测以免干扰驱动）——**`UU` 恰恰说明你的驱动挂上了，是好消息**。

推论：i2cdetect 只能证明"有芯片在这个地址应答"，不能证明芯片型号正确、更不能证明它工作正常。

### 2.4 常见坑与排错表

| 现象 | 可能原因 | 修正 |
|------|---------|------|
| 读回数据全是 0xFF 但没报错 | 地址按 8 位写法填进了 `i2c_msg.addr` | 填 7 位裸地址 |
| 在中断上下文调用 i2c_transfer 触发 "scheduling while atomic" | i2c_transfer 会睡眠 | 改用 threaded irq 或 workqueue |
| smbus_read_word 读出来字节序反了 | SMBus 规定低字节在前，芯片是大端 | 用 `_swapped` 变体 |
| 两次调用之间数据被"污染" | 组合事务被拆成了两次 i2c_transfer | 合并为一次调用的多条 msg（Repeated Start）|
| i2cdetect 扫到了，驱动 probe 里读不到 | 驱动用了 adapter 不支持的事务类型 | probe 里 `i2c_check_functionality` 并看返回值 |

---

## 3. 完整案例一：SHT30 温湿度传感器 i2c_driver

### 3.1 与 STM32 裸机版本的对照（面试高频）

仓库 `stm32_peripherals.c` 里的裸机版：轮询标志位直接捅 I2C1 寄存器、阻塞等待、数据用全局变量带出、错误只返回 0/1。同一颗芯片在 Linux 内核驱动里，工作方式完全不同：

| 维度 | STM32 裸机 | Linux i2c_driver |
|------|-----------|------------------|
| 谁产生波形 | 你写的代码直接操作控制器寄存器 | adapter 驱动，你只描述"传什么" |
| 设备发现 | 编译期写死地址 0x44 | 设备树声明，总线匹配后 probe |
| 并发 | 无（单线程大循环）| 多进程可能同时读 sysfs，必须加锁 |
| 阻塞方式 | 忙等标志位（烧 CPU）| i2c_transfer 内部睡眠让出 CPU |
| 数据出口 | 全局变量 + 串口打印 | sysfs 文件，任何进程 `cat` 即可 |
| 错误处理 | 返回 0/1 | 负 errno 层层上报，dmesg 留痕 |
| 生命周期 | 上电初始化一次 | probe/remove 可随时插拔（rmmod、设备树 overlay）|

### 3.2 驱动设计

- 测量命令用 `0x2400`（单次测量、高重复性、**不使用时钟拉伸**）。不用时钟拉伸版本（0x2C06）的原因：很多 SoC 的 I2C 控制器对从机长时间拉伸时钟支持不好，容易报超时；改为主动等待 16ms 后再读，波形干净得多。
- 数据 6 字节：温度高、温度低、CRC、湿度高、湿度低、CRC。CRC-8 多项式 0x31、初值 0xFF（与裸机版一致）。
- 通过 sysfs 暴露 `temp1_input`（毫摄氏度）与 `humidity1_input`（千分之一 %RH）——沿用 hwmon 的命名与单位习惯。**注**：正规做法是注册成 hwmon 或 IIO 设备（见第 8 章），这里先用裸 sysfs attribute 把机制讲透。
- 2 秒结果缓存：连续 `cat` 不会每次都打扰传感器（SHT30 手册建议测量频率 ≤ 1Hz，频繁测量还会自热导致温度偏高）。

### 3.3 完整驱动代码（sht30.c，可直接编译）

```c
// SPDX-License-Identifier: GPL-2.0
/*
 * sht30.c - Sensirion SHT30 温湿度传感器 I2C 驱动（教学版）
 *
 * 设备树用法：
 *   &i2c1 {
 *       sht30@44 {
 *           compatible = "mimo,sht30";
 *           reg = <0x44>;
 *       };
 *   };
 *
 * 读取：
 *   cat /sys/bus/i2c/devices/1-0044/temp1_input      # 毫摄氏度
 *   cat /sys/bus/i2c/devices/1-0044/humidity1_input  # 千分之一 %RH
 */
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/delay.h>
#include <linux/mutex.h>
#include <linux/jiffies.h>
#include <linux/math64.h>
#include <linux/sysfs.h>

#define SHT30_MEASURE_DELAY_MS  16      /* 高重复性最长转换时间 15.5ms */
#define SHT30_CACHE_JIFFIES     (2 * HZ) /* 测量结果缓存 2 秒 */

/* 每个 client 一份私有数据：驱动可能同时服务多颗 SHT30（不同总线/地址）*/
struct sht30_data {
    struct i2c_client *client;
    struct mutex lock;          /* 串行化"发命令-等待-读结果"整个过程 */
    int temp_mdeg;              /* 最近一次温度，毫摄氏度 */
    int humi_mpct;              /* 最近一次湿度，0.001 %RH */
    unsigned long last_update;  /* 上次测量时刻（jiffies），0 表示从未测过 */
    bool valid;                 /* 缓存是否有效 */
};

/*
 * CRC-8：多项式 0x31 (x^8 + x^5 + x^4 + 1)，初值 0xFF，MSB 先行。
 * 与仓库 STM32 裸机版算法一致。内核有 lib/crc8，但依赖 CONFIG_CRC8，
 * 教学模块自带实现，省去 Kconfig 依赖。
 */
static u8 sht30_crc8(const u8 *data, int len)
{
    u8 crc = 0xFF;
    int i, bit;

    for (i = 0; i < len; i++) {
        crc ^= data[i];
        for (bit = 0; bit < 8; bit++)
            crc = (crc & 0x80) ? (u8)((crc << 1) ^ 0x31) : (u8)(crc << 1);
    }
    return crc;
}

/* 执行一次完整测量。调用者必须已持有 data->lock */
static int sht30_do_measure(struct sht30_data *data)
{
    struct i2c_client *client = data->client;
    u8 cmd[2] = { 0x24, 0x00 };   /* 单次测量，高重复性，无时钟拉伸 */
    u8 buf[6];
    u32 raw_t, raw_h;
    int ret;

    /* 第一步：发 2 字节测量命令（一次写事务）*/
    ret = i2c_master_send(client, cmd, sizeof(cmd));
    if (ret < 0) {
        dev_err(&client->dev, "发送测量命令失败: %d\n", ret);
        return ret;
    }
    if (ret != sizeof(cmd))
        return -EIO;    /* 部分传输也算失败 */

    /* 第二步：等待转换完成。msleep 会睡眠，因此本函数不可用于原子上下文 */
    msleep(SHT30_MEASURE_DELAY_MS);

    /* 第三步：读 6 字节结果（一次读事务）*/
    ret = i2c_master_recv(client, buf, sizeof(buf));
    if (ret < 0) {
        dev_err(&client->dev, "读取测量结果失败: %d\n", ret);
        return ret;
    }
    if (ret != sizeof(buf))
        return -EIO;

    /* 第四步：CRC 校验。I2C 总线上有毛刺时这里会救你一命 */
    if (sht30_crc8(&buf[0], 2) != buf[2] ||
        sht30_crc8(&buf[3], 2) != buf[5]) {
        dev_warn(&client->dev, "CRC 校验失败，丢弃本次数据\n");
        return -EBADMSG;
    }

    raw_t = (buf[0] << 8) | buf[1];
    raw_h = (buf[3] << 8) | buf[4];

    /*
     * 换算公式（数据手册）：
     *   T(°C)  = -45 + 175 * raw / 65535
     *   RH(%)  = 100 * raw / 65535
     * 内核不能用浮点，全部放大为整数运算；
     * 64 位除法用 div_u64，避免 32 位 ARM 上链接不到 __udivdi3。
     */
    data->temp_mdeg = -45000 + (int)div_u64(175000ULL * raw_t, 65535);
    data->humi_mpct = (int)div_u64(100000ULL * raw_h, 65535);
    data->last_update = jiffies;
    data->valid = true;

    return 0;
}

/* 带缓存的测量入口：2 秒内的重复读取直接复用上次结果 */
static int sht30_update(struct sht30_data *data)
{
    int ret = 0;

    mutex_lock(&data->lock);
    if (!data->valid ||
        time_after(jiffies, data->last_update + SHT30_CACHE_JIFFIES))
        ret = sht30_do_measure(data);
    mutex_unlock(&data->lock);

    return ret;
}

/* ---------------- sysfs 属性 ---------------- */

static ssize_t temp1_input_show(struct device *dev,
                                struct device_attribute *attr, char *buf)
{
    struct sht30_data *data = dev_get_drvdata(dev);
    int ret = sht30_update(data);

    if (ret)
        return ret;     /* 负 errno 会让 cat 得到 I/O error，而不是假数据 */
    return sysfs_emit(buf, "%d\n", data->temp_mdeg);
}
static DEVICE_ATTR_RO(temp1_input);

static ssize_t humidity1_input_show(struct device *dev,
                                    struct device_attribute *attr, char *buf)
{
    struct sht30_data *data = dev_get_drvdata(dev);
    int ret = sht30_update(data);

    if (ret)
        return ret;
    return sysfs_emit(buf, "%d\n", data->humi_mpct);
}
static DEVICE_ATTR_RO(humidity1_input);

static struct attribute *sht30_attrs[] = {
    &dev_attr_temp1_input.attr,
    &dev_attr_humidity1_input.attr,
    NULL,
};
ATTRIBUTE_GROUPS(sht30);    /* 生成 sht30_groups，可整组注册 */

/* ---------------- probe / remove ---------------- */

static int sht30_probe(struct i2c_client *client)
{
    struct sht30_data *data;
    int ret;

    /* 本驱动用裸 I2C 读写，先确认 adapter 具备该能力 */
    if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C))
        return -EOPNOTSUPP;

    /* devm_ 系列：设备解绑时自动释放，remove 里不用（也不能）手动 free */
    data = devm_kzalloc(&client->dev, sizeof(*data), GFP_KERNEL);
    if (!data)
        return -ENOMEM;

    data->client = client;
    mutex_init(&data->lock);
    i2c_set_clientdata(client, data);   /* 等价 dev_set_drvdata(&client->dev, data) */

    /*
     * 上电自检：i2c-core 创建 client 时并不碰硬件，
     * 设备没焊/地址错也会走到这里。做一次真实测量当探测。
     */
    mutex_lock(&data->lock);
    ret = sht30_do_measure(data);
    mutex_unlock(&data->lock);
    if (ret)
        return dev_err_probe(&client->dev, ret,
                             "自检测量失败，请检查接线与地址\n");

    /* devm 版本注册 sysfs 属性组，解绑时自动移除 */
    ret = devm_device_add_groups(&client->dev, sht30_groups);
    if (ret)
        return ret;

    dev_info(&client->dev, "SHT30 就绪：%d m°C, %d/1000 %%RH\n",
             data->temp_mdeg, data->humi_mpct);
    return 0;
}

static void sht30_remove(struct i2c_client *client)
{
    /*
     * 所有资源都是 devm_ 申请的，这里没有事要做。
     * 保留空函数是为了演示位置：若有非 devm 资源（自建线程、
     * 注册的杂项设备等），必须在这里按申请的逆序释放。
     */
    dev_info(&client->dev, "SHT30 移除\n");
}

/* 设备树匹配表：主路径 */
static const struct of_device_id sht30_of_match[] = {
    { .compatible = "mimo,sht30" },
    { }
};
MODULE_DEVICE_TABLE(of, sht30_of_match);    /* 让 udev 能按设备自动加载模块 */

/* 传统 id 表：兼容 new_device 等非设备树路径 */
static const struct i2c_device_id sht30_id[] = {
    { "sht30", 0 },
    { }
};
MODULE_DEVICE_TABLE(i2c, sht30_id);

static struct i2c_driver sht30_driver = {
    .driver = {
        .name           = "sht30",
        .of_match_table = sht30_of_match,
    },
    .probe    = sht30_probe,
    .remove   = sht30_remove,
    .id_table = sht30_id,
};
module_i2c_driver(sht30_driver);    /* 展开为 module_init/exit + i2c_add/del_driver */

MODULE_AUTHOR("mimopro");
MODULE_DESCRIPTION("SHT30 温湿度传感器教学驱动");
MODULE_LICENSE("GPL");
```

> **版本适配**：
> - **≤5.15 内核**：probe 是两参数 `int probe(struct i2c_client *c, const struct i2c_device_id *id)`（或用 `.probe_new` 挂单参数版本）；`remove` 返回 `int`（返回 0 即可）。6.1 起 remove 改为 `void`，6.3 起 `.probe` 统一为单参数。
> - `sysfs_emit` 是 5.10 引入的，老内核用 `scnprintf(buf, PAGE_SIZE, ...)` 等价替换。
> - `devm_device_add_groups` 老内核可用 `sysfs_create_group` + remove 里 `sysfs_remove_group` 替代。

### 3.4 Makefile 与验证步骤

```makefile
# 外部模块 Makefile。KDIR 指向已编译过的内核源码树
obj-m := sht30.o

KDIR ?= /lib/modules/$(shell uname -r)/build          # 本机编译
# 交叉编译示例：
# make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- KDIR=~/kernel/linux-5.15

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules
clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
```

```bash
# 1. 设备树加子节点（写法见 07_Linux内核与驱动/device_tree.md 第十一章），重编 dtb 重启
# 2. 加载并验证
insmod sht30.ko
dmesg | tail                       # 应看到 "SHT30 就绪"
ls /sys/bus/i2c/devices/1-0044/    # temp1_input humidity1_input ...
cat /sys/bus/i2c/devices/1-0044/temp1_input    # 如 26843 → 26.843°C
i2cdetect -y 1                     # 0x44 处应显示 UU（已被驱动占用）
# 3. 解绑/绑定测试（不用 rmmod 也能反复触发 probe/remove）
echo 1-0044 > /sys/bus/i2c/drivers/sht30/unbind
echo 1-0044 > /sys/bus/i2c/drivers/sht30/bind
```

### 3.5 常见坑与排错表

| 现象 | 原因 | 修正 |
|------|------|------|
| cat 属性文件返回 "Input/output error" | 传感器 NACK/CRC 失败，show 函数返回了负 errno | 看 dmesg 定位是命令阶段还是读取阶段失败 |
| 温度恒定偏高 1~2°C | 读取太频繁导致自热，或传感器贴近发热元件 | 保留结果缓存；布局上远离电源芯片 |
| probe 报 -110 (ETIMEDOUT) | 用了时钟拉伸命令 0x2C06 而控制器不支持拉伸 | 换 0x2400 + msleep 方案 |
| rmmod 后 sysfs 文件残留 | 手动 sysfs_create_group 但 remove 忘了删 | 用 devm 版本或补 remove |
| 偶发 CRC 失败 | 总线毛刺、上拉过弱、线太长 | 示波器看上升沿；CRC 失败必须丢数据而不是硬用 |
| 多进程同时 cat 数据错乱 | show 函数没加锁 | 整个"测量+更新缓存"用 mutex 包住 |

---

## 4. regmap：寄存器访问的统一抽象

### 4.1 为什么存在（面试高频）

观察大量 I2C/SPI 芯片驱动会发现三个重复劳动：

1. **同一颗芯片常有 I2C 和 SPI 两种封装**（如很多 IMU、Codec）。不用 regmap 时，读写寄存器的代码要按总线写两套；
2. 每个驱动都在重复实现：读-改-写（update_bits）、寄存器缓存、字节序处理、并发锁；
3. 调试时想看芯片寄存器现状，每个驱动都得自己造 debug 接口。

regmap（`drivers/base/regmap/`）把"**通过某种总线访问一堆寄存器**"抽象成统一 API：驱动逻辑只面对 `regmap_read/write`，总线差异被压到初始化那一行（`devm_regmap_init_i2c` / `devm_regmap_init_spi` / `..._mmio`）。附赠：寄存器缓存、`/sys/kernel/debug/regmap/` 调试接口、内置锁、位操作辅助。

### 4.2 regmap_config 关键字段

```c
static bool tmp102_volatile_reg(struct device *dev, unsigned int reg)
{
    return reg == 0x00;   /* 温度寄存器随时变化，禁止走缓存 */
}

static const struct regmap_config tmp102_regmap_config = {
    .reg_bits          = 8,               /* 寄存器地址宽度：8 位 */
    .val_bits          = 16,              /* 寄存器值宽度：16 位 */
    .max_register      = 0x03,            /* 最大寄存器地址（决定缓存大小、debugfs 范围）*/
    .val_format_endian = REGMAP_ENDIAN_BIG, /* 芯片是大端：高字节先出现在总线上 */
    .cache_type        = REGCACHE_RBTREE, /* 缓存策略，见 4.4 */
    .volatile_reg      = tmp102_volatile_reg, /* 哪些寄存器"易变"、必须真读硬件 */
    /* 还可提供 .writeable_reg/.readable_reg 做访问合法性检查 */
};
```

### 4.3 前后对比：手写 vs regmap

以 TMP102（典型的"寄存器指针 + 16 位大端寄存器"型芯片）为例。**手写版**：

```c
/* 手写：每个驱动都要重复的样板代码 */
static int tmp102_read_reg(struct i2c_client *client, u8 reg, u16 *val)
{
    s32 ret = i2c_smbus_read_word_swapped(client, reg); /* 字节序自己操心 */
    if (ret < 0)
        return ret;
    *val = ret;
    return 0;
}

static int tmp102_update_bits(struct i2c_client *client, u8 reg,
                              u16 mask, u16 bits)
{
    u16 old, new;
    int ret = tmp102_read_reg(client, reg, &old);   /* 读-改-写要自己保证原子性 */
    if (ret)
        return ret;
    new = (old & ~mask) | (bits & mask);
    if (new == old)
        return 0;
    return i2c_smbus_write_word_swapped(client, reg, new);
}
```

**regmap 版**：

```c
static int tmp102_probe(struct i2c_client *client)
{
    struct regmap *map;
    unsigned int raw;
    int ret;

    /* 唯一与总线相关的一行。SPI 版芯片只需换成 devm_regmap_init_spi(spi, ...) */
    map = devm_regmap_init_i2c(client, &tmp102_regmap_config);
    if (IS_ERR(map))
        return PTR_ERR(map);

    ret = regmap_read(map, 0x00, &raw);          /* 读温度寄存器 */
    if (ret)
        return ret;

    /* 读-改-写一行搞定，regmap 内部加锁 + 走缓存跳过无效写 */
    ret = regmap_update_bits(map, 0x01, BIT(8), BIT(8)); /* 置位转换率位 */
    return ret;
}
```

样板代码消失，字节序、锁、读改写全部由 regmap 负责，而且 `/sys/kernel/debug/regmap/1-0048/registers` 可以直接 `cat` 出全部寄存器现值——调试体验的质变。

### 4.4 regmap 缓存

| cache_type | 实现 | 适用 |
|------------|------|------|
| `REGCACHE_NONE` | 不缓存，每次都碰硬件 | 寄存器全易变，或调试期 |
| `REGCACHE_FLAT` | 平坦数组 | 寄存器地址小且连续 |
| `REGCACHE_RBTREE` | 红黑树按区段存 | 地址稀疏的大寄存器空间（最常用）|
| `REGCACHE_MAPLE` | maple tree（6.x 新）| 逐步替代 rbtree |

配套机制：

- `volatile_reg` 回调标记的寄存器**永远绕过缓存**（状态寄存器、ADC 数据寄存器必须标 volatile，否则读到的是陈旧缓存——经典 bug）；
- `regcache_cache_only(map, true)`：设备掉电期间只写缓存不碰硬件；
- `regcache_sync(map)`：上电恢复后把缓存整体回放到硬件。这一对 API 是音频 Codec / PMIC 驱动实现低功耗 suspend/resume 的标准姿势——这也是 regmap 缓存存在的核心动机：**掉电丢的寄存器，靠缓存一键恢复**。

### 4.5 什么设备不适合 regmap

SHT30 这类**命令式**芯片（发 16 位命令、延时、读结果，没有"寄存器地址"概念）硬套 regmap 反而别扭。regmap 的适用前提是"地址 + 值"的寄存器模型。命令式设备就老老实实用 i2c_transfer。面试被问"是不是所有 I2C 驱动都该用 regmap"，答案是否定的，并举这个例子。

### 4.6 常见坑与排错表

| 现象 | 原因 | 修正 |
|------|------|------|
| 状态寄存器读到旧值 | 没实现 volatile_reg，走了缓存 | 把易变寄存器标 volatile |
| regmap_read 得到的 val 字节序不对 | val_format_endian 与芯片不符 | 对照手册改 REGMAP_ENDIAN_* |
| debugfs 里 registers 只读不可写 | 默认安全策略 | 开 CONFIG_REGMAP 调试写需内核参数，一般用 i2cset 代替 |
| resume 后芯片配置丢失 | 没做 cache_only + regcache_sync | suspend 置 cache_only，resume 后 sync |
| update_bits 没生效 | 缓存认为值没变跳过了写，但芯片被外部复位过 | 复位后调用 regcache_mark_dirty 再 sync |

---

## 5. Linux SPI 子系统

### 5.1 对象模型：与 I2C 逐项对应

| I2C 世界 | SPI 世界 | 说明 |
|----------|---------|------|
| `i2c_adapter` | `spi_controller`（旧名 spi_master）| 一个 SPI 控制器 |
| `i2c_client` | `spi_device` | 一个从设备（一个片选）|
| `i2c_driver` | `spi_driver` | 设备驱动 |
| 从机地址 `addr` | 片选号 `chip_select` | 设备树里都是 `reg` 属性 |
| `i2c_msg` | `spi_transfer` | 一段传输 |
| 一次 `i2c_transfer` 调用 | `spi_message` | 一次原子事务 |

匹配流程与 I2C 同构：控制器驱动 probe → `spi_register_controller()` → 遍历设备树子节点创建 `spi_device`（`reg` = 片选号，`spi-max-frequency` 等属性直接填进 spi_device）→ `spi_bus_type` 匹配 → 你的 probe。SPI 的 id_table 匹配用 `spi_device_id`，of 匹配同样优先。

### 5.2 spi_device 的关键配置

```c
struct spi_device {
    u32  max_speed_hz;   /* 本设备允许的最高时钟，来自设备树 spi-max-frequency */
    u8   chip_select;    /* 片选号，来自 reg */
    u32  mode;           /* SPI_MODE_0~3（CPOL/CPHA 组合，时序含义见协议详解笔记）
                          * 还可或上 SPI_CS_HIGH / SPI_LSB_FIRST / SPI_3WIRE 等 */
    u8   bits_per_word;  /* 每字位数，默认 8 */
    ...
};
```

probe 里如需修改（设备树没描述、或驱动强制要求）：

```c
spi->mode = SPI_MODE_0;          /* W25Q64 支持模式 0 和 3，这里用 0 */
spi->bits_per_word = 8;
spi->max_speed_hz = min(spi->max_speed_hz, 50000000U);
ret = spi_setup(spi);            /* 让控制器驱动校验并应用配置，必须检查返回值 */
```

设备树侧对应属性（`spi-cpha`、`spi-cpol`、`spi-cs-high`、`spi-max-frequency`）写法见 `07_Linux内核与驱动/device_tree.md` 第十二章，不重复。

### 5.3 spi_transfer 与 spi_message

```c
struct spi_transfer {
    const void *tx_buf;   /* 发送缓冲区，可为 NULL（只读时发 0）*/
    void       *rx_buf;   /* 接收缓冲区，可为 NULL（只写时丢弃）*/
    unsigned    len;      /* 本段长度。SPI 全双工：发 n 字节必然同时收 n 字节 */
    u32         speed_hz; /* 本段临时速率，0 = 用 spi_device 默认 */
    u8          bits_per_word;
    struct spi_delay delay;  /* 本段结束后的延时 */
    unsigned    cs_change:1; /* 本段结束后是否翻转片选（高级用法）*/
};

/* 一个 message = 一串 transfer，期间片选保持有效（原子事务）*/
struct spi_message;
void spi_message_init(struct spi_message *m);
void spi_message_add_tail(struct spi_transfer *t, struct spi_message *m);

int spi_sync(struct spi_device *spi, struct spi_message *m);   /* 睡眠等完成 */
int spi_async(struct spi_device *spi, struct spi_message *m);  /* 立即返回，完成后回调（回调在中断上下文！）*/
```

**DMA 安全性（面试高频）**：`tx_buf`/`rx_buf` 必须是 **DMA 安全内存**——即 `kmalloc` 系列分配的内存，**绝不能是栈上数组或 vmalloc 区域**。因为控制器驱动很可能直接把 buffer 交给 DMA 引擎，栈内存的物理地址不保证连续且可能跨页/在 vmap 区。很多驱动"在我板子上能跑"是因为该控制器恰好走 PIO，换个平台开了 DMA 就炸。便捷函数 `spi_write_then_read()` 内部会把数据拷贝到自带的 DMA 安全缓冲区，所以它的参数可以是栈变量——这是它存在的重要理由之一。

常用便捷封装（都基于 spi_sync）：

```c
int spi_write(struct spi_device *spi, const void *buf, size_t len);
int spi_read(struct spi_device *spi, void *buf, size_t len);
/* 先写 n_tx 字节，再读 n_rx 字节，期间 CS 不抬起；内部缓冲 DMA 安全 */
int spi_write_then_read(struct spi_device *spi,
                        const void *txbuf, unsigned n_tx,
                        void *rxbuf, unsigned n_rx);
ssize_t spi_w8r8(struct spi_device *spi, u8 cmd);   /* 写1读1 */
```

### 5.4 常见坑与排错表

| 现象 | 原因 | 修正 |
|------|------|------|
| 读回数据整体移位一位 | CPOL/CPHA 模式配错（采样沿错） | 对照芯片手册确认模式，逻辑分析仪验证 |
| 偶发数据损坏，换平台后必现 | transfer 缓冲区在栈上，DMA 场景下失效 | kmalloc 分配或用 spi_write_then_read |
| 两次 spi_write 之间 CS 抬起导致命令被芯片当成两条 | 拆成了两个 message | 合并为一个 message 的多个 transfer |
| spi_async 回调里睡眠死机 | 回调运行在中断上下文 | 回调里只做标记，实际工作丢给工作队列 |
| 实际时钟频率低于设定值 | 控制器只能整分频，向下取整 | 正常现象；用逻辑分析仪确认实际频率 |
| MISO 永远读到 0x00/0xFF | 片选没生效（cs-gpios 配置错）或模式 3 芯片用了模式 0 | 量 CS 引脚电平；检查设备树 cs-gpios 与 reg 对应关系 |

---

## 6. 完整案例二：W25Q64 SPI 驱动骨架

呼应仓库协议笔记里的 STM32 版 `Flash_ReadJEDECID()`（拉 CS→发 0x9F→读 3 字节）。Linux 版做同样的事，但通过 spi_message 描述事务，并把结果暴露到 sysfs。

> 说明：生产环境的 SPI NOR Flash 应直接用内核现成的 `jedec,spi-nor` 驱动（MTD 子系统，见 device_tree.md 第十二章的 flash@0 节点），得到 `/dev/mtdN` 和文件系统支持。本案例是**驱动骨架教学**：演示 spi_driver 的完整生命周期与两种事务写法。

```c
// SPDX-License-Identifier: GPL-2.0
/*
 * w25q_id.c - W25Q64 JEDEC ID 读取驱动骨架（教学版）
 *
 * 设备树用法：
 *   &spi0 {
 *       w25q@0 {
 *           compatible = "mimo,w25q-id";
 *           reg = <0>;                       // 片选 CS0
 *           spi-max-frequency = <10000000>;  // 教学场景 10MHz 足够
 *       };
 *   };
 */
#include <linux/module.h>
#include <linux/spi/spi.h>
#include <linux/sysfs.h>

#define W25Q_CMD_JEDEC_ID  0x9F

struct w25q_data {
    struct spi_device *spi;
    u8 id[3];               /* 制造商 / 类型 / 容量 */
};

/*
 * 写法一：便捷函数。参数缓冲区可在栈上，
 * 因为 spi_write_then_read 内部拷贝到 DMA 安全缓冲。
 */
static int w25q_read_id_simple(struct spi_device *spi, u8 *id)
{
    u8 cmd = W25Q_CMD_JEDEC_ID;

    return spi_write_then_read(spi, &cmd, 1, id, 3);
}

/*
 * 写法二：手工构造 spi_message，展示底层机制。
 * 两个 transfer 在同一个 message 里，CS 全程保持有效，
 * 等价于 STM32 版的 CS_LOW() ... CS_HIGH() 包住整个过程。
 * 注意缓冲区必须 DMA 安全，所以放进 kmalloc 出来的私有数据，不能用栈。
 */
struct w25q_xfer_buf {
    u8 cmd;
    u8 id[3];
};

static int w25q_read_id_message(struct spi_device *spi, u8 *id_out)
{
    struct w25q_xfer_buf *b;
    struct spi_transfer t[2] = {};
    struct spi_message m;
    int ret;

    b = kzalloc(sizeof(*b), GFP_KERNEL);    /* kmalloc 内存：DMA 安全 */
    if (!b)
        return -ENOMEM;

    b->cmd = W25Q_CMD_JEDEC_ID;

    t[0].tx_buf = &b->cmd;   /* 第一段：发 1 字节命令（同时收到的 1 字节丢弃）*/
    t[0].len    = 1;
    t[1].rx_buf = b->id;     /* 第二段：收 3 字节（同时发出的 3 字节是 0）*/
    t[1].len    = 3;

    spi_message_init(&m);
    spi_message_add_tail(&t[0], &m);
    spi_message_add_tail(&t[1], &m);

    ret = spi_sync(spi, &m);            /* 睡眠直到传输完成，进程上下文专用 */
    if (!ret)
        memcpy(id_out, b->id, 3);

    kfree(b);
    return ret;
}

/* sysfs: cat jedec_id → "ef 40 17" */
static ssize_t jedec_id_show(struct device *dev,
                             struct device_attribute *attr, char *buf)
{
    struct w25q_data *data = dev_get_drvdata(dev);

    return sysfs_emit(buf, "%02x %02x %02x\n",
                      data->id[0], data->id[1], data->id[2]);
}
static DEVICE_ATTR_RO(jedec_id);

static int w25q_probe(struct spi_device *spi)
{
    struct w25q_data *data;
    int ret;

    /* 配置并校验 SPI 参数。W25Q 系列支持模式 0/3 */
    spi->mode = SPI_MODE_0;
    spi->bits_per_word = 8;
    ret = spi_setup(spi);
    if (ret)
        return dev_err_probe(&spi->dev, ret, "spi_setup 失败\n");

    data = devm_kzalloc(&spi->dev, sizeof(*data), GFP_KERNEL);
    if (!data)
        return -ENOMEM;
    data->spi = spi;
    spi_set_drvdata(spi, data);

    /* 两种写法读到的结果应一致，教学时可都跑一遍对比 */
    ret = w25q_read_id_simple(spi, data->id);
    if (ret)
        return dev_err_probe(&spi->dev, ret, "读取 JEDEC ID 失败\n");

    /* W25Q64: 0xEF(Winbond) 0x40(SPI NOR) 0x17(容量 2^0x17 = 8MB) */
    if (data->id[0] == 0x00 || data->id[0] == 0xFF)
        return dev_err_probe(&spi->dev, -ENODEV,
                             "ID 全 0/全 F，检查接线、片选与模式\n");

    ret = devm_device_create_file(&spi->dev, &dev_attr_jedec_id);
    if (ret)
        return ret;

    dev_info(&spi->dev, "JEDEC ID: %02x %02x %02x\n",
             data->id[0], data->id[1], data->id[2]);
    return 0;
}

static void w25q_remove(struct spi_device *spi)
{
    dev_info(&spi->dev, "w25q-id 移除\n");
}

static const struct of_device_id w25q_of_match[] = {
    { .compatible = "mimo,w25q-id" },
    { }
};
MODULE_DEVICE_TABLE(of, w25q_of_match);

static const struct spi_device_id w25q_spi_id[] = {
    { "w25q-id", 0 },
    { }
};
MODULE_DEVICE_TABLE(spi, w25q_spi_id);

static struct spi_driver w25q_driver = {
    .driver = {
        .name           = "w25q-id",
        .of_match_table = w25q_of_match,
    },
    .probe    = w25q_probe,
    .remove   = w25q_remove,
    .id_table = w25q_spi_id,
};
module_spi_driver(w25q_driver);

MODULE_AUTHOR("mimopro");
MODULE_DESCRIPTION("W25Q64 JEDEC ID 读取驱动骨架");
MODULE_LICENSE("GPL");
```

> **版本适配**：≤5.17 内核 spi_driver 的 remove 返回 `int`；`devm_device_create_file` 在很老的内核上不存在，用 `device_create_file` + remove 里删除替代。

验证：

```bash
insmod w25q_id.ko
dmesg | tail                                   # JEDEC ID: ef 40 17
cat /sys/bus/spi/devices/spi0.0/jedec_id       # ef 40 17
```

与 STM32 版的对照：裸机版手动 `CS_LOW()/CS_HIGH()` 并逐字节调用 `SPI_TransferByte`；Linux 版**片选由控制器驱动根据 message 边界自动管理**，你只声明"这四段传输属于同一次事务"。理解"message = 一次片选周期"是从裸机思维切换到 Linux SPI 思维的关键一步。

---

## 7. 用户态路径：i2c-dev 与 spidev

内核提供了两个"直通"驱动，把总线裸露给用户态：`i2c-dev`（`/dev/i2c-N`）和 `spidev`（`/dev/spidevB.C`）。**面试常问：什么时候写内核驱动，什么时候用户态直接访问？** 先看怎么用，再回答选型。

### 7.1 i2c-dev：/dev/i2c-N + ioctl

两种用法：

- **简单路径**：`ioctl(fd, I2C_SLAVE, addr)` 绑定从机地址后，直接 `read()`/`write()`——每次调用是一个独立事务（带 STOP）；
- **完整路径**：`ioctl(fd, I2C_RDWR, &packets)` 一次提交多条 `i2c_msg`，**msg 之间是 Repeated Start**，与内核态 `i2c_transfer` 语义完全一致（事实上就是转发给它）。

用户态完整读取 SHT30（与第 3 章内核驱动、`stm32_peripherals.c` 裸机版三方对照）：

```c
/*
 * sht30_user.c - 用户态通过 /dev/i2c-N 读取 SHT30
 * 编译：gcc -o sht30_user sht30_user.c
 * 运行：./sht30_user 1        # 参数为总线号，即 /dev/i2c-1
 * 依赖：内核已加载 i2c-dev 模块（modprobe i2c-dev）
 * 注意：若第 3 章的内核驱动已绑定 0x44，需先 unbind，
 *       否则 I2C_SLAVE 会返回 EBUSY（可用 I2C_SLAVE_FORCE 强抢，不推荐）。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>          /* struct i2c_msg, I2C_M_RD */
#include <linux/i2c-dev.h>      /* I2C_RDWR, I2C_SLAVE */

#define SHT30_ADDR 0x44         /* 7 位地址，与内核态一致，不左移 */

/* CRC-8：多项式 0x31，初值 0xFF，与内核驱动同一算法 */
static uint8_t crc8(const uint8_t *data, int len)
{
    uint8_t crc = 0xFF;
    for (int i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31)
                               : (uint8_t)(crc << 1);
    }
    return crc;
}

/* 用 I2C_RDWR 提交一组消息。返回 0 成功 */
static int i2c_rdwr(int fd, struct i2c_msg *msgs, int nmsgs)
{
    struct i2c_rdwr_ioctl_data packets = {
        .msgs  = msgs,
        .nmsgs = nmsgs,
    };
    /* 成功时返回实际完成的消息条数 */
    return ioctl(fd, I2C_RDWR, &packets) == nmsgs ? 0 : -1;
}

int main(int argc, char *argv[])
{
    char dev[32];
    uint8_t cmd[2] = { 0x24, 0x00 };    /* 单次测量，高重复性 */
    uint8_t buf[6];
    int fd;

    snprintf(dev, sizeof(dev), "/dev/i2c-%s", argc > 1 ? argv[1] : "1");
    fd = open(dev, O_RDWR);
    if (fd < 0) {
        perror("open");     /* 没有该文件？modprobe i2c-dev */
        return 1;
    }

    /* 第 1 步：发测量命令。单条写消息 = S-addr-W-0x24-0x00-P */
    struct i2c_msg msg_cmd = {
        .addr = SHT30_ADDR, .flags = 0,
        .len = sizeof(cmd), .buf = cmd,
    };
    if (i2c_rdwr(fd, &msg_cmd, 1)) {
        perror("发送测量命令(设备无 ACK?)");
        goto err;
    }

    /* 第 2 步：等待转换。用户态没有 msleep，用 usleep */
    usleep(16 * 1000);

    /* 第 3 步：读 6 字节。单条读消息 = S-addr-R-6字节-P */
    struct i2c_msg msg_read = {
        .addr = SHT30_ADDR, .flags = I2C_M_RD,
        .len = sizeof(buf), .buf = buf,
    };
    if (i2c_rdwr(fd, &msg_read, 1)) {
        perror("读取结果");
        goto err;
    }

    /*
     * 顺带演示：对 EEPROM 类设备，"写地址 + 读数据"必须放进
     * 同一次 I2C_RDWR 的两条 msg（Repeated Start），像这样：
     *   struct i2c_msg msgs[2] = {
     *       { .addr=0x50, .flags=0,        .len=1, .buf=&mem_addr },
     *       { .addr=0x50, .flags=I2C_M_RD, .len=1, .buf=&data     },
     *   };
     *   i2c_rdwr(fd, msgs, 2);
     * SHT30 因为要在写读之间等 16ms，才拆成两次 ioctl。
     */

    if (crc8(&buf[0], 2) != buf[2] || crc8(&buf[3], 2) != buf[5]) {
        fprintf(stderr, "CRC 校验失败\n");
        goto err;
    }

    uint32_t raw_t = (buf[0] << 8) | buf[1];
    uint32_t raw_h = (buf[3] << 8) | buf[4];
    /* 用户态可以放心用浮点 */
    printf("温度: %.2f °C\n", -45.0 + 175.0 * raw_t / 65535.0);
    printf("湿度: %.2f %%RH\n", 100.0 * raw_h / 65535.0);

    close(fd);
    return 0;
err:
    close(fd);
    return 1;
}
```

### 7.2 spidev：/dev/spidevB.C

设备树里把子节点 compatible 写成 spidev 兼容的字符串（见 device_tree.md 第十二章的说明与告诫），即得到 `/dev/spidev0.0`（0 号总线、片选 0）。用户态读 W25Q64 JEDEC ID：

```c
/*
 * w25q_user.c - 用户态通过 spidev 读取 W25Q64 JEDEC ID
 * 编译：gcc -o w25q_user w25q_user.c
 * 运行：./w25q_user /dev/spidev0.0
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <linux/spi/spidev.h>

int main(int argc, char *argv[])
{
    const char *dev = argc > 1 ? argv[1] : "/dev/spidev0.0";
    uint8_t mode = SPI_MODE_0;
    uint8_t bits = 8;
    uint32_t speed = 10 * 1000 * 1000;   /* 10 MHz */
    int fd;

    fd = open(dev, O_RDWR);
    if (fd < 0) { perror("open"); return 1; }

    /* 配置总线参数（对应内核态的 spi_setup）*/
    if (ioctl(fd, SPI_IOC_WR_MODE, &mode) < 0 ||
        ioctl(fd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0 ||
        ioctl(fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0) {
        perror("ioctl 配置");
        close(fd);
        return 1;
    }

    /*
     * 全双工一段式：发 4 字节 {0x9F,0,0,0}，同时收 4 字节。
     * rx[0] 是发命令那拍收到的垃圾字节，ID 在 rx[1..3]。
     * 这与 STM32 版逐字节 SPI_TransferByte 的原理一模一样。
     */
    uint8_t tx[4] = { 0x9F, 0, 0, 0 };
    uint8_t rx[4] = { 0 };
    struct spi_ioc_transfer tr = {
        .tx_buf = (unsigned long)tx,
        .rx_buf = (unsigned long)rx,
        .len    = sizeof(tx),
        .speed_hz = speed,
        .bits_per_word = bits,
    };
    /* SPI_IOC_MESSAGE(N)：一次提交 N 段 transfer，期间 CS 保持有效 */
    if (ioctl(fd, SPI_IOC_MESSAGE(1), &tr) < 0) {
        perror("SPI_IOC_MESSAGE");
        close(fd);
        return 1;
    }

    printf("JEDEC ID: %02x %02x %02x\n", rx[1], rx[2], rx[3]);
    /* W25Q64 应输出: ef 40 17 */
    close(fd);
    return 0;
}
```

### 7.3 选型：内核驱动 vs 用户态直通（面试高频）

| 维度 | 用户态（i2c-dev/spidev）| 内核驱动 |
|------|--------------------------|----------|
| 开发/调试速度 | 快，改完即跑，段错误不死机 | 慢，出错可能 panic |
| 中断支持 | 无法注册硬件中断（只能轮询/借 gpiod 边沿）| request_threaded_irq 完整支持 |
| 实时性/延迟 | 受调度影响，事务间可能被抢占 | 更可控 |
| 接入内核框架 | 不能 | 可成为 hwmon/IIO/input/MTD/网络设备，被 thermal、电源管理等复用 |
| 多程序共享 | 互相冲突，需自建仲裁 | 内核统一仲裁，sysfs/字符设备天然多客户 |
| 电源管理 | 无 suspend/resume 钩子 | 完整 PM 回调 |
| 权限与安全 | 需开放 /dev 节点权限，等于开放整条总线 | 细粒度接口 |

**决策口径**：产品化、要进标准框架、要中断、要被内核其他模块用（如温度传感器接 thermal zone）→ 写内核驱动；快速原型验证、产线工装测试、一次性工具脚本、闭源厂商库只给用户态 → 用 i2c-dev/spidev。常见实践是**先用 i2c-dev 把芯片时序趟通，再固化成内核驱动**——两边 `i2c_msg` 语义一致，迁移成本极低。

### 7.4 常见坑与排错表

| 现象 | 原因 | 修正 |
|------|------|------|
| open /dev/i2c-1 报 No such file | i2c-dev 未加载 | `modprobe i2c-dev` |
| I2C_SLAVE 返回 EBUSY | 该地址已被内核驱动绑定 | unbind 驱动，或确认是否该走内核路径 |
| spidev 节点不出现 | 设备树子节点 compatible 不在 spidev 支持列表 | 见 device_tree.md 第十二章；新内核不接受裸 "spidev" |
| I2C_RDWR 返回条数不足 | 中途某条 msg NACK | 逐条拆开定位是哪条失败 |
| spidev 读到的数据比内核驱动慢很多 | 每次 ioctl 都有系统调用+唤醒开销 | 批量合并 transfer；高吞吐场景本就该写内核驱动 |

---

## 8. IIO 子系统：传感器驱动的标准归宿

### 8.1 为什么第 3 章的裸 sysfs 不是终点

自定义 sysfs 属性的问题：**命名和单位没有标准**。你的驱动叫 `temp1_input`，别人叫 `temperature`，用户态程序无法通用。Linux 为工业 I/O 设备（ADC/DAC/IMU/光感/温湿度…）定义了 IIO 子系统（`drivers/iio/`）：统一的通道命名（`in_temp_input`）、统一单位（毫摄氏度、毫伏）、统一的 buffer/trigger 机制（高频采样走环形缓冲 + 触发器，不再靠 sysfs 一次一读）。libiio、iio-sensor-proxy 等用户态生态直接对接。**面试时能把"传感器驱动应该归入 IIO"说清楚，是区分'写过驱动'和'懂驱动体系'的信号。**

### 8.2 核心概念

| 对象 | 含义 |
|------|------|
| `struct iio_dev` | 一个 IIO 设备实例，注册后出现 `/sys/bus/iio/devices/iio:deviceN` |
| `struct iio_chan_spec` | 一个通道的静态描述：类型（IIO_TEMP/IIO_HUMIDITYRELATIVE/IIO_VOLTAGE…）、有哪些属性（RAW/PROCESSED/SCALE/OFFSET）|
| `struct iio_info.read_raw` | 读回调：内核把"用户 cat 了哪个通道的哪个属性"翻译成参数传给你 |
| buffer/trigger | 高频连续采样机制（本文只点到，入门先掌握 sysfs 单次读）|

`RAW * SCALE + OFFSET*SCALE = 实际物理值`是 IIO 的单位约定；简单设备也可以直接提供 `PROCESSED`（已换算好的物理值）。

### 8.3 SHT30 的 IIO 化最小示例

把第 3 章驱动的 sysfs 部分替换为 IIO 注册（测量函数 `sht30_update`、私有结构复用，此处只列出差异部分；`struct sht30_data` 首成员含义不变）：

```c
#include <linux/iio/iio.h>

/* 两个通道：温度 + 相对湿度，都直接给出换算后的值（PROCESSED）*/
static const struct iio_chan_spec sht30_channels[] = {
    {
        .type = IIO_TEMP,
        .info_mask_separate = BIT(IIO_CHAN_INFO_PROCESSED),
        /* 生成 /sys/.../in_temp_input，单位约定：毫摄氏度 */
    },
    {
        .type = IIO_HUMIDITYRELATIVE,
        .info_mask_separate = BIT(IIO_CHAN_INFO_PROCESSED),
        /* 生成 /sys/.../in_humidityrelative_input，单位：0.001 %RH */
    },
};

static int sht30_read_raw(struct iio_dev *indio_dev,
                          struct iio_chan_spec const *chan,
                          int *val, int *val2, long mask)
{
    struct sht30_data *data = iio_priv(indio_dev);  /* 私有数据紧跟 iio_dev 分配 */
    int ret;

    if (mask != IIO_CHAN_INFO_PROCESSED)
        return -EINVAL;

    ret = sht30_update(data);       /* 复用第 3 章的带缓存测量 */
    if (ret)
        return ret;

    switch (chan->type) {
    case IIO_TEMP:
        *val = data->temp_mdeg;
        return IIO_VAL_INT;         /* 告诉框架：val 是整数结果 */
    case IIO_HUMIDITYRELATIVE:
        *val = data->humi_mpct;
        return IIO_VAL_INT;
    default:
        return -EINVAL;
    }
}

static const struct iio_info sht30_iio_info = {
    .read_raw = sht30_read_raw,
};

static int sht30_iio_probe(struct i2c_client *client)
{
    struct iio_dev *indio_dev;
    struct sht30_data *data;
    int ret;

    if (!i2c_check_functionality(client->adapter, I2C_FUNC_I2C))
        return -EOPNOTSUPP;

    /* 一次分配 iio_dev + 私有数据，iio_priv() 取私有区 */
    indio_dev = devm_iio_device_alloc(&client->dev, sizeof(*data));
    if (!indio_dev)
        return -ENOMEM;

    data = iio_priv(indio_dev);
    data->client = client;
    mutex_init(&data->lock);

    indio_dev->name = "sht30";
    indio_dev->info = &sht30_iio_info;
    indio_dev->channels = sht30_channels;
    indio_dev->num_channels = ARRAY_SIZE(sht30_channels);
    indio_dev->modes = INDIO_DIRECT_MODE;   /* 只支持 sysfs 直读，无 buffer */

    mutex_lock(&data->lock);
    ret = sht30_do_measure(data);           /* 上电自检，同第 3 章 */
    mutex_unlock(&data->lock);
    if (ret)
        return dev_err_probe(&client->dev, ret, "自检失败\n");

    /* devm 版本：解绑自动注销，remove 可以完全不写 */
    return devm_iio_device_register(&client->dev, indio_dev);
}
```

使用效果：

```bash
cat /sys/bus/iio/devices/iio:device0/name                       # sht30
cat /sys/bus/iio/devices/iio:device0/in_temp_input              # 26843
cat /sys/bus/iio/devices/iio:device0/in_humidityrelative_input  # 45210
```

任何认识 IIO 的上层软件（libiio、collectd 的 iio 插件等）无需任何适配即可读到数据——这就是"标准归宿"的含义。进一步可加 `iio_triggered_buffer_setup` 支持定时批量采样，此处不展开。

### 8.4 常见坑与排错表

| 现象 | 原因 | 修正 |
|------|------|------|
| iio_priv 取到的数据是垃圾 | 私有数据没通过 devm_iio_device_alloc 的 sizeof 参数分配 | 私有结构必须由 alloc 一并分配，不能另 kzalloc |
| sysfs 文件名和预期不符 | 通道 .indexed/.channel 设置影响命名 | 单通道不设 indexed；多同类通道设 .indexed=1 和 .channel 序号 |
| 读出的值单位混乱 | RAW/SCALE/PROCESSED 语义没分清 | PROCESSED 直接给物理值；RAW 必须配 SCALE |
| read_raw 里睡眠导致告警 | 在 buffer 模式的中断路径复用了 read_raw | 单次读和 buffer 路径分开实现 |

---

## 9. 调试手段：i2c-tools、逻辑分析仪与排查表

### 9.1 i2c-tools 四件套

（i2cdetect 原理见 2.3 节，此处给实战用法。）

```bash
# 1. i2cdetect：扫总线。-y 跳过交互确认
i2cdetect -l                 # 列出系统里所有 i2c adapter 及编号
i2cdetect -y 1               # 扫 1 号总线；UU=有驱动绑定，数字=裸设备应答

# 2. i2cget：读。最后一个参数是模式：b=字节 w=字（SMBus 事务）
i2cget -y 1 0x48 0x00 w      # 读 0x48 设备的 0x00 寄存器（16 位）
i2cget -y 1 0x44             # 不带寄存器地址的裸读一字节

# 3. i2cset：写
i2cset -y 1 0x48 0x01 0x60A0 w   # 写 16 位寄存器
# 危险操作！写错 EEPROM/PMIC 寄存器可能变砖，动手前想清楚

# 4. i2cdump：整片寄存器空间快照，对拍手册的利器
i2cdump -y 1 0x48 b          # 按字节模式 dump 0x00~0xFF

# 补充：i2ctransfer（新版 i2c-tools）能发任意 i2c_msg 序列，
# 可以在用户态模拟 SHT30 这类非 SMBus 时序：
i2ctransfer -y 1 w2@0x44 0x24 0x00      # 写 2 字节命令
sleep 0.02
i2ctransfer -y 1 r6@0x44                # 读 6 字节结果
```

调试铁律：**驱动读不通时，先用 i2ctransfer/i2cget 在用户态复现同样的时序**。工具能通、驱动不通 → 查驱动代码；工具也不通 → 查硬件/设备树。二分定位，别对着驱动代码空想。

### 9.2 逻辑分析仪抓波形要点

| 要点 | 说明 |
|------|------|
| 采样率 | 至少信号速率的 10 倍：400kHz I2C 用 ≥4MHz；10MHz SPI 用 ≥100MHz（便宜逻辑分析仪抓不了高速 SPI，先降速调通再提速）|
| 触发条件 | I2C 触发在 SDA 下降沿（START）；SPI 触发在 CS 下降沿 |
| 协议解码 | Saleae/PulseView 都带 I2C/SPI 解码器，直接显示地址、ACK/NACK、每字节值，别肉眼数波形 |
| I2C 看什么 | ① 第 9 个时钟位是 ACK(低)还是 NACK(高)；② 地址字节的值——确认主机发的地址和你以为的一致（8 位/7 位混淆当场现形）；③ 上升沿是否过缓（RC 过大，上拉太弱/线太长），沿变"圆弧"就该换小阻值上拉 |
| SPI 看什么 | ① CS 是否在整个事务期间保持低；② 数据在哪个时钟沿变化/采样——与配置的 CPOL/CPHA 对照；③ MISO 有没有输出（全 0/全 1 = 从机根本没动作）|
| 万用表先行 | 抓波形前先量：I2C 两根线空闲时必须是高电平（上拉在位）；不高说明缺上拉或有器件死拉总线 |

### 9.3 NACK / 超时综合排查表

| 症状 | 方向 | 检查项 |
|------|------|--------|
| 地址阶段 NACK（i2cdetect 也扫不到）| 硬件 | 供电、地址引脚电平（ADDR 脚决定 0x44/0x45）、SDA/SCL 有没有接反、缺上拉 |
| 地址阶段 NACK（另一地址能扫到）| 配置 | 设备树 reg 与实际地址不符；7 位/8 位地址混淆 |
| 数据阶段 NACK | 协议 | 命令/寄存器地址不被芯片认可；写了只读寄存器；EEPROM 正在内部写周期（忙）|
| 时好时坏的 NACK | 信号质量 | 上拉阻值（3.3V/400kHz 常用 2.2k~4.7k）、总线电容超标、走线过长、地不良 |
| -ETIMEDOUT | 控制器 | 从机时钟拉伸超过控制器容忍；SCL 被某设备死拉（断电重启或 9 个时钟脉冲恢复法）；控制器时钟/pinctrl 没配 |
| 总线彻底卡死（SDA 恒低）| 死锁 | 主机复位时从机正在发 0 位。恢复：手动发 9 个 SCL 脉冲 + STOP，或用支持总线恢复的控制器驱动（i2c_recover_bus）|
| SPI 全 0xFF/0x00 | 硬件/配置 | CS 没拉低（cs-gpios 错）、MISO 没接、模式不匹配、Flash 处于掉电模式 |
| SPI 数据错位一位 | 配置 | CPHA 配错，采样沿踩在数据变化沿上 |

---

## 10. 面试高频问答

**Q1：i2c_adapter、i2c_client、i2c_driver 三者什么关系？谁创建谁？**
adapter 代表一条总线（控制器），由 SoC 控制器驱动注册；client 代表总线上一个从机地址的设备，由 i2c-core 解析设备树子节点自动创建（也可 board_info/用户态创建）；driver 是设备逻辑，模块注册。i2c-core 在 i2c_bus_type 上做匹配，成功后调 driver->probe(client)。client 持有 adapter 指针，传输时驱动通过 client 找到 adapter，再由 adapter->algo 产生波形。

**Q2：设备树 compatible 到 probe 的流程？of_match_table 和 id_table 谁优先？**
见 1.2 节八步链路。优先级 of > ACPI > id_table；I2C 特有兜底：无 of 表时剥掉 compatible 厂商前缀去撞 id_table。

**Q3：i2c_transfer 能在中断上下文调用吗？为什么？**
不能。控制器驱动内部用中断+等待完成量的方式睡眠等待传输结束，且 adapter 锁是 mutex。中断上下文需要发 I2C 的，用 threaded irq 的线程化下半部。

**Q4：一次 i2c_transfer 传多条 msg 和分多次调用有什么区别？**
一次多条：msg 间 Repeated Start，全程持有 adapter 锁，是原子事务，期间其他 client 无法插入传输；多次调用：每次都有 STOP 并释放总线，中间可能被插队——对"设定读地址后立刻读"的设备（EEPROM）会产生竞态。

**Q5：SMBus 和 I2C 什么关系？内核为什么两套 API？**
SMBus 是 I2C 的子集协议（固定事务格式、限速、限时钟拉伸、强制超时）。两套 API 是为了兼容"只支持 SMBus 事务的控制器"（常见于 PC 芯片组）：用 SMBus API 的驱动可以同时跑在纯 I2C 控制器（core 自动仿真）和纯 SMBus 控制器上，兼容面最大。

**Q6：为什么 SPI 的 transfer 缓冲区不能放栈上，而 i2c_msg 的 buf 一般没人强调这个？**
SPI 框架把 tx/rx buffer 直接交给控制器可能的 DMA 引擎，栈内存不保证 DMA 安全（物理不连续/在 vmap 区/CPU cache 一致性问题）。I2C 传输普遍短小，主流控制器驱动走 PIO 或内部 bounce buffer（需要 DMA 的 i2c 控制器驱动自己用 i2c_get_dma_safe_msg_buf 处理），所以对调用者没有这个硬性要求。严谨说法：SPI 是 API 契约层面禁止栈缓冲，I2C 是控制器驱动内部消化。

**Q7：regmap 解决什么问题？什么设备不适合？**
统一"总线+寄存器"访问：一套驱动逻辑同时支持 I2C/SPI 封装的同款芯片；免费获得缓存（suspend 掉电后 regcache_sync 恢复）、锁、读改写、debugfs。不适合命令式无寄存器模型的设备（如 SHT30）。

**Q8：内核驱动和 i2c-dev/spidev 用户态直通怎么选？**
见 7.3 节表格。核心判据：是否需要中断、是否要进内核标准框架（IIO/hwmon/MTD/input）、是否被内核内其他子系统消费（thermal/电源）。原型期用户态趟时序，产品化落内核。

**Q9：probe 被调用就说明芯片在总线上吗？**
不是。of 路径的 client 创建只看设备树，不碰硬件。所以规范驱动在 probe 里读芯片 ID/做一次通信自检，失败返回 -ENODEV，避免注册一个"僵尸设备"。

**Q10：驱动没 probe，你的排查顺序？**
① 模块加载了吗（lsmod）；② compatible 逐字符比对（/proc/device-tree 下 cat 实际值）；③ 节点 status 是否 okay、是否在正确的父节点下；④ /sys/kernel/debug/devices_deferred 看是否被依赖卡住；⑤ 在 probe 第一行加打印确认到底进没进；⑥ 总线目录下看 client 是否存在（/sys/bus/i2c/devices/1-0044）。分层二分，先确认 client 存在再查匹配。

---

## 11. 自测题

**T1**：一块板子上 `/dev/i2c-0`、`/dev/i2c-1`、`/dev/i2c-2` 三个节点，对应内核里的几个 i2c_adapter、几个 i2c_client？

**T2**：设备树里写了 `compatible = "mimo,sht30"`，驱动 of_match_table 里写的是 `"mimo,sht3x"`，id_table 里有 `{ "sht30", 0 }`。这个驱动会 probe 吗？为什么？

**T3**：以下代码在某些平台正常、某些平台数据错乱，指出 bug：

```c
static int read_reg(struct spi_device *spi, u8 reg, u8 *val)
{
    u8 tx[2] = { reg | 0x80, 0x00 };
    u8 rx[2];
    struct spi_transfer t = { .tx_buf = tx, .rx_buf = rx, .len = 2 };
    struct spi_message m;
    spi_message_init(&m);
    spi_message_add_tail(&t, &m);
    int ret = spi_sync(spi, &m);
    *val = rx[1];
    return ret;
}
```

**T4**：i2cdetect 输出中 `44` 位置显示 `UU`，说明什么？此时用户态程序 `ioctl(fd, I2C_SLAVE, 0x44)` 会发生什么？

**T5**：为什么读 AT24 EEPROM 必须把"写内存地址"和"读数据"放进同一次 `i2c_transfer`（或同一次 `I2C_RDWR`）的两条 msg，而 SHT30 驱动却把发命令和读结果拆成两次独立事务？

**T6**：regmap 驱动 suspend 时调用了 `regcache_cache_only(map, true)` 并关闭芯片供电，resume 时恢复供电后只调了 `regcache_cache_only(map, false)`，芯片行为异常。缺了什么？

**T7**：SHT30 内核驱动的 show 函数直接返回 `sht30_update()` 的负错误码，用户 `cat` 时会看到什么？相比返回上一次的旧数据并打印 0，这种设计好在哪？

**T8**：SPI 驱动 probe 里设置 `spi->mode = SPI_MODE_3` 后忘了调 `spi_setup()`，会发生什么？

**T9**：某 I2C 设备中断引脚接到 GPIO，中断处理里需要读设备的状态寄存器来清中断。写出正确的中断注册方式并说明原因。

**T10**：把第 3 章的 SHT30 驱动改造成 IIO 驱动后，用户态读温度的路径从 `/sys/bus/i2c/devices/1-0044/temp1_input` 变成了什么？这两个路径底层是同一个 i2c_client 吗？

**T11**：逻辑分析仪抓到 I2C 波形：START 后第一个字节是 `0x88`，第 9 个时钟位 SDA 为高。主机是在读还是写？从机地址多少？发生了什么？

**T12**：spidev 和写一个 spi_driver 相比，哪些能力是 spidev 永远给不了的？至少说三条。

---

## 12. 自测题参考答案

**A1**：3 个 adapter（每个 /dev/i2c-N 对应一条总线）。client 数量与 /dev 节点无关，取决于各总线设备树子节点（及动态创建）的数量——没挂设备的总线可以是 0 个 client。

**A2**：会 probe。of 匹配失败（"mimo,sht30" ≠ "mimo,sht3x"）后，i2c-core 的兜底逻辑会剥掉 compatible 的厂商前缀得到 "sht30"，再与 id_table 匹配成功。这也是 I2C 驱动建议两张表都写的原因之一。注意 platform 总线没有这个兜底。

**A3**：`tx`、`rx` 是栈上数组。spi_transfer 的缓冲区必须 DMA 安全（kmalloc 内存）。走 PIO 的控制器上碰巧能跑，开 DMA 的平台上数据错乱甚至内存损坏。修正：缓冲区放进 kmalloc 分配的私有结构，或改用 `spi_write_then_read()`（内部有 DMA 安全 bounce buffer）。

**A4**：`UU` 表示该地址的设备已被某个内核驱动绑定（i2cdetect 跳过探测以免干扰）。`I2C_SLAVE` 会返回 -EBUSY；除非改用 `I2C_SLAVE_FORCE` 强抢（可能与驱动的传输交织，只应在调试时使用）。

**A5**：AT24 内部只有一个"地址指针"，写地址和读数据之间如果出现 STOP 且被其他主机/进程的传输插入（比如另一个进程恰好访问同总线别的设备是安全的，但访问同一颗 EEPROM 会改写地址指针），读到的位置就错了；放进同一事务用 Repeated Start 保证原子性。SHT30 的测量命令与结果之间需要约 16ms 转换时间，I2C 事务不可能挂起这么久（会长时间独占总线并可能触发控制器超时），且 SHT30 没有"地址指针被改写"的问题——两次独立事务之间即使插入别的传输也无害。

**A6**：缺 `regcache_sync(map)`（必要时先 `regcache_mark_dirty()`）。芯片断电后寄存器回到复位默认值，而缓存里还是配置值；不 sync 硬件就没有被重新配置。正确顺序：resume → 恢复供电 → `regcache_cache_only(false)` → `regcache_mark_dirty()` → `regcache_sync()`。

**A7**：`cat` 得到 "Input/output error"（read 系统调用返回负 errno）。好处：故障暴露而不是被旧数据掩盖——上层监控能立即发现传感器失联；返回旧数据会让"温度恒定不变"这种静默故障混过报警系统。原则：宁可报错，不给假数据。

**A8**：mode 只是改了内存中的字段，控制器硬件仍按旧配置工作，直到下一次传输前框架用旧参数……实际上 spi_sync 路径每次传输前会按 spi_device 当前字段配置控制器，多数控制器上"碰巧生效"；但 `spi_setup()` 还承担参数合法性校验（控制器是否支持该模式/速率）和片选初始电平设置，跳过它属于未定义行为，换控制器就可能翻车。正确做法：改完字段必须调 spi_setup 并检查返回值。

**A9**：`request_threaded_irq(irq, NULL, sht30_irq_thread, IRQF_ONESHOT | IRQF_TRIGGER_FALLING, ...)`。因为清中断要读 I2C 寄存器，而 i2c_transfer 会睡眠，不能放在硬中断上下文；threaded irq 把处理函数放进内核线程（进程上下文），可安全调用 I2C API。IRQF_ONESHOT 保证线程处理完成前电平中断不会重复触发。

**A10**：变成 `/sys/bus/iio/devices/iio:device0/in_temp_input`（N 按注册顺序分配，也可通过 name 文件确认身份）。是同一个 i2c_client：iio_dev 只是挂在 `&client->dev` 之下的逻辑设备，I2C 传输仍走同一个 client/adapter，变化的只是对用户态的呈现层。

**A11**：第一个字节 = 地址(7位) + R/W(1位)：`0x88 = 1000_1000`，低位 0 → 写操作，地址 = `0x88 >> 1 = 0x44`。第 9 位 SDA 高 = NACK：地址无人应答（设备不在/没上电/地址错），主机随后应发 STOP 放弃本次传输，驱动层通常表现为 -ENXIO 或 -EREMOTEIO。

**A12**：① 注册硬件中断（spidev 只能轮询）；② 接入内核标准框架成为 MTD/IIO/input 等设备，被 thermal、文件系统等内核内消费者使用；③ 电源管理回调（suspend/resume 时保存恢复设备状态）；④ 多客户端并发仲裁与细粒度权限（spidev 暴露整条片选给有 /dev 权限的任何进程）；⑤ probe 期的设备自检与 udev 自动加载（MODULE_DEVICE_TABLE）。答出三条即可。

---

*本文档为 mimopro 仓库补充系列之驱动进阶篇。前置阅读：《04_通信协议/嵌入式通信协议详解_I2C_SPI_UART.md》（协议与裸机层）、《07_Linux内核与驱动/device_tree.md》（设备树描述层）。*
