# RS-485/Modbus RTU 与 MQTT

> **本文定位**：承接《04_通信协议/嵌入式通信协议详解_I2C_SPI_UART.md》（已覆盖 UART 帧格式、波特率、校验位）与 `06_Linux系统编程/linux-text/09_serial_port/serial_port.c`（已覆盖 termios 完整配置、poll 超时收发、tcdrain 等能力）。本文**不再重复** UART 电平/帧格式和 termios 基础，直接向上构建两层：
> 1. **工业现场总线层**——RS-485 物理层 + Modbus RTU 应用层协议，Modbus 主站实现直接复用 `serial_port.c` 里已验证的 termios/poll 套路；
> 2. **物联网上云层**——MQTT 协议与 libmosquitto 客户端编程，呼应 `10_应用项目实战/01_temperature_monitor` 温度监控项目的数据上报场景。
>
> 主要目标是补两块短板：**面试深度**（标注"面试高频"的小节是面试官必追问的原理层）和**实战断层**（每个协议都给出完整可编译、可在 PC/开发板上跑通的 C 程序）。

## 目录

1. [RS-485 物理层](#一rs-485-物理层)
2. [Modbus RTU 协议](#二modbus-rtu-协议)
3. [Modbus RTU 主站完整实战](#三modbus-rtu-主站完整实战)
4. [libmodbus 与 Modbus TCP](#四libmodbus-与-modbus-tcp)
5. [MQTT 协议模型](#五mqtt-协议模型)
6. [MQTT C 客户端实战](#六mqtt-c-客户端实战)
7. [温度监控项目接入 MQTT 的设计](#七温度监控项目接入-mqtt-的设计)
8. [面试高频问答汇总](#八面试高频问答汇总)
9. [自测题](#九自测题)
10. [自测题参考答案](#十自测题参考答案)

---

## 一、RS-485 物理层

### 1.1 为什么 UART TTL 走不远（面试高频）

UART 笔记里讲过：TTL 电平以 GND 为参考，用绝对电压判 0/1（如 3.3V=1，0V=0）。这种**单端信号**有两个致命问题：

1. **共模干扰无法抵消**：两块板子相距 100 米，各自的"地"电位可能差好几伏（地环路），叠加在信号上直接导致误判。
2. **线缆越长，容性负载和衰减越大**：TTL 驱动能力弱，超过 1~2 米波形就开始畸变。

RS-485 的解法是**差分传输**：用 A、B 两根线，接收端只看 `V(A) - V(B)` 的**差值**：

```
逻辑 1（空闲/Mark）:  V(A) - V(B) > +200mV
逻辑 0（Space）    :  V(A) - V(B) < -200mV
```

外部干扰（雷击感应、电机噪声）会**同时**耦合到 A、B 两根线上（共模噪声），做减法后被抵消。配合双绞线（两根线绞在一起，保证受扰程度一致），RS-485 可以做到：

- **传输距离**：最长 1200 米（9600bps 下）
- **速率**：短距离可达 10Mbps（距离与速率成反比）
- **多点组网**：一条总线最多挂 32 个标准负载（使用 1/8 负载收发器可达 256 个节点）

### 1.2 RS-485 / RS-232 / UART TTL 对比表

| 特性 | UART TTL | RS-232 | RS-485 |
|------|----------|--------|--------|
| 信号形式 | 单端（对地） | 单端（对地） | **差分（A-B）** |
| 逻辑电平 | 0/3.3V（或 5V） | ±3~±15V（负逻辑：-V 为 1） | 差值 ±200mV 以上 |
| 传输距离 | < 2 m | < 15 m | **< 1200 m** |
| 最高速率 | 取决于 SoC | 115200bps 量级 | 10 Mbps（短距） |
| 拓扑 | 点对点 | 点对点 | **总线型多点（1 主 N 从）** |
| 双工 | 全双工 | 全双工 | **半双工**（2 线制；4 线制可全双工，即 RS-422 用法） |
| 引脚 | TX/RX/GND | TXD/RXD/GND(+流控) | A/B(+GND) |
| 抗干扰 | 差 | 一般 | **强（共模抑制 -7V~+12V）** |
| 典型场景 | 板内芯片互连、调试口 | 老式 PC 外设 | **工业现场总线、Modbus、PLC、电表** |

**关键认知**：RS-485/RS-232 只是**电平标准（物理层）**，帧格式仍然是 UART 那套"起始位+数据位+校验位+停止位"。SoC 的 UART 控制器发出 TTL 信号，经过 **RS-485 收发器芯片**（如 MAX485、SP3485、SN65HVD230 同类）转换成差分信号上总线。所以在 Linux 软件视角，RS-485 设备仍然是 `/dev/ttySx`，termios 配置和 UART 完全一样——这正是本文能直接复用 `serial_port.c` 的原因。

### 1.3 终端电阻与偏置电阻（面试高频）

**终端电阻（Termination Resistor）**：

高速信号在传输线上传播，遇到**阻抗不连续点**（比如线缆末端开路）会发生**反射**，反射波与原信号叠加造成振铃、误码。双绞线特征阻抗约 120Ω，因此在总线**两个物理末端**（注意：只在两端，不是每个节点）各并联一个 **120Ω 电阻**，让信号"被吸收"而不反射。

```
 主机                从机1        从机2         从机N
┌────┐             ┌────┐       ┌────┐        ┌────┐
│    │A ────┬──────┤A   ├───────┤A   ├──┬─────┤A   │
│    │      │      │    │       │    │  │     │    │
│    │    [120Ω]   │    │       │    │  │   [120Ω]
│    │      │      │    │       │    │  │     │    │
│    │B ────┴──────┤B   ├───────┤B   ├──┴─────┤B   │
└────┘             └────┘       └────┘        └────┘
  ↑总线头部加终端电阻              分支要尽量短    ↑总线尾部加终端电阻
```

判断依据：**当波特率 × 线长的乘积较大时才需要**。经验公式：如果信号上升时间远大于信号在线上往返传播时间（如 9600bps + 10 米短线），反射在采样点之前已经衰减完毕，可以不接；1200 米长线或高波特率则必须接。

**偏置电阻（Bias Resistor / 失效保护）**：

半双工总线上，当**所有节点都不发送**时，A、B 都处于高阻态，差值在 ±200mV 的"不确定区"内漂移，接收器输出随机跳变，UART 会收到一堆乱码（表现为帧错误/随机字节）。解法是加偏置电阻把空闲电平"拉"到确定的逻辑 1：

```
 VCC ──[ 上拉 R≈680Ω ]── A
 A ──[ 120Ω 终端 ]── B
 B ──[ 下拉 R≈680Ω ]── GND
```

新型收发器（如 MAX13487、SP3485 部分型号）内置了失效保护（true fail-safe，把阈值做成 -50mV~-200mV 非对称），可以不外接偏置电阻。**排错启示**：如果总线空闲时持续收到 0x00/0xFF 乱码，第一个怀疑对象就是缺偏置电阻。

### 1.4 半双工方向控制：DE/RE 引脚

典型 RS-485 收发器（MAX485）有 4 个控制/数据脚：

```
       ┌──────────┐
 DI ───┤ 驱动器 D  ├──→ A/B（发送：TTL→差分）
 DE ───┤ (使能)    │
       ├──────────┤
 RO ←──┤ 接收器 R  ├──← A/B（接收：差分→TTL）
/RE ───┤ (低有效)  │
       └──────────┘
DI  ← 接 SoC 的 UART_TX
RO  → 接 SoC 的 UART_RX
DE、/RE 通常并联在一起，接一个 GPIO 或 UART 的 RTS 脚
```

- `DE=1`：驱动器使能，本节点占用总线**发送**；
- `DE=0, /RE=0`：驱动器高阻、接收器使能，本节点**收听**总线。

**时序要求（这是半双工最大的坑）**：

1. 发送前：先拉高 DE，再开始写 UART 数据；
2. 发送后：必须等**最后一个 bit 完全移出移位寄存器**（不是"写入了驱动缓冲区"）才能拉低 DE。拉早了，最后几个字节被掐断；拉晚了，占着总线导致从机的应答被顶掉（从机应答很快，可能几百微秒内就来）。

三种实现方式对比：

| 方式 | 原理 | 优缺点 |
|------|------|--------|
| **GPIO 手动控制** | 应用层写完后 `tcdrain()` 再翻转 GPIO | 用户态延迟不可控（调度抖动 ms 级），高波特率下易翻车 |
| **内核 RS485 模式（RTS 控制 DE）** | UART 驱动在发送起止时自动翻转 RTS | 精确到驱动层/硬件层，**Linux 下首选**，见 1.5 |
| **自动方向芯片** | 如 MAX13487：芯片内部检测到 DI 上出现起始位就自动使能驱动器，发完自动释放 | 软件零负担，硬件选型时优先考虑；缺点是对波特率范围有要求 |

### 1.5 Linux 下的 RS485 模式配置（TIOCSRS485）

如果 UART 驱动支持（大多数 SoC 的串口驱动如 imx、stm32、8250 系列都支持），可以让**内核在硬件发送前后自动控制 RTS 引脚**（RTS 接收发器的 DE）：

```c
/*
 * rs485_enable.c —— 打开串口的内核级 RS485 半双工模式
 * 编译: gcc -o rs485_enable rs485_enable.c
 * 依赖: 内核串口驱动实现了 rs485_config 回调, 且设备树/板级
 *       已把该 UART 的 RTS 引脚复用给 RS-485 方向控制
 */
#include <fcntl.h>
#include <linux/serial.h>   /* struct serial_rs485, SER_RS485_* */
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>      /* ioctl, TIOCGRS485, TIOCSRS485 */
#include <unistd.h>

int rs485_enable(int fd)
{
    struct serial_rs485 rs485conf;
    memset(&rs485conf, 0, sizeof(rs485conf));

    /* 先读出当前配置(好习惯: 读-改-写, 不破坏驱动默认值) */
    if (ioctl(fd, TIOCGRS485, &rs485conf) < 0) {
        perror("TIOCGRS485 (驱动可能不支持 RS485 模式)");
        return -1;
    }

    /* SER_RS485_ENABLED:       总开关, 启用 RS485 模式        */
    /* SER_RS485_RTS_ON_SEND:   发送期间 RTS 为逻辑高(驱动 DE) */
    /* SER_RS485_RTS_AFTER_SEND 若置位则发送结束后 RTS 保持高,  */
    /*   两者取反配合, 具体极性取决于收发器电路(DE 高有效时:    */
    /*   ON_SEND 置 1, AFTER_SEND 清 0)                        */
    rs485conf.flags |= SER_RS485_ENABLED | SER_RS485_RTS_ON_SEND;
    rs485conf.flags &= ~SER_RS485_RTS_AFTER_SEND;

    /* 发送前/后的 RTS 保持时间(毫秒), 用于给慢速收发器留裕量  */
    /* 一般设 0, 由硬件时序保证; 长线缆/光耦隔离电路可加 1ms   */
    rs485conf.delay_rts_before_send = 0;
    rs485conf.delay_rts_after_send  = 0;

    /* 可选: 发送时同时接收自己发的数据(总线回环自检) */
    /* rs485conf.flags |= SER_RS485_RX_DURING_TX; */

    if (ioctl(fd, TIOCSRS485, &rs485conf) < 0) {
        perror("TIOCSRS485");
        return -1;
    }
    printf("RS485 模式已启用, flags=0x%x\n", rs485conf.flags);
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "用法: %s /dev/ttySx\n", argv[0]);
        return 1;
    }
    int fd = open(argv[1], O_RDWR | O_NOCTTY);
    if (fd < 0) { perror("open"); return 1; }
    int ret = rs485_enable(fd);
    close(fd);
    return ret ? 1 : 0;
}
```

设备树侧通常还需要（以 i.MX 系列为例）：

```dts
&uart3 {
    pinctrl-names = "default";
    pinctrl-0 = <&pinctrl_uart3>;
    linux,rs485-enabled-at-boot-time;   /* 上电即进入 RS485 模式 */
    rs485-rts-active-high;              /* RTS 高电平 = 发送 */
    status = "okay";
};
```

**面试高频**："RS485 的方向切换为什么不能在用户态用 GPIO + usleep 做？"——因为 `write()` 返回只代表数据进入内核 tty 缓冲区，`tcdrain()` 返回也只保证数据交给了硬件 FIFO 附近（具体语义依驱动而定），而用户态进程随时可能被调度走几毫秒。在 115200bps 下一个字节仅 ~87µs，调度抖动足以造成"尾巴被掐"或"霸占总线"。内核 RS485 模式把翻转动作放进驱动的发送完成中断（或由 UART 控制器硬件自动完成），才有微秒级的确定性。

### 1.6 常见坑与排错表（RS-485）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 总线空闲时收到随机乱码 | 缺偏置电阻，总线悬浮 | 加 680Ω 上下拉，或换 fail-safe 收发器 |
| 长线/高波特率下误码率高 | 缺终端电阻，信号反射 | 总线两端各加 120Ω；检查是否用了双绞线 |
| 从机永远收不到主机后半段数据 | A/B 接反（差分极性反了） | 对调 A/B；注意不同厂家丝印 A/B 定义可能相反 |
| 主机发完从机不应答 | DE 拉低太晚，主机霸占总线把应答顶掉 | 改用内核 RS485 模式或自动方向芯片 |
| 发送的最后 1~2 字节丢失 | DE 拉低太早（write 返回≠发送完成） | 同上；GPIO 方案必须 `tcdrain()` 且留余量 |
| 挂了 40 个节点后通信不稳 | 超过 32 个标准负载 | 换 1/8 负载收发器（最多 256 节点）或加中继 |
| 两个节点近距离没问题，接入现场就乱码 | 地电位差超共模范围（-7~+12V） | 用隔离型收发器（ADM2483 等），三线制带隔离地 |
| `TIOCSRS485` 返回 ENOTTY | 串口驱动没实现 rs485_config | 确认驱动支持；否则退回 GPIO 方案 |

---

## 二、Modbus RTU 协议

### 2.1 协议定位与主从模型

Modbus 是 1979 年 Modicon（现施耐德）为 PLC 设计的应用层协议，至今仍是工业领域事实标准。特点：

- **主从（Master/Slave）模型**：总线上**只有一个主站**，从站（1~247 号地址）**永远不主动发言**，只应答主机的请求。这从根上避免了半双工总线的冲突仲裁问题（对比 CAN 的多主仲裁）。
- **请求-应答（一问一答）**：主机发请求 → 等待该从机应答（或超时）→ 才能发起下一次请求。总线上任何时刻最多一对报文在飞。
- 三种载体：**RTU**（二进制紧凑格式，串口，最常用）、**ASCII**（可读字符格式，串口，效率低已少用）、**TCP**（以太网，见第四章）。

### 2.2 RTU 帧格式

```
┌──────────┬──────────┬─────────────────┬───────────────┐
│ 从机地址  │  功能码   │      数据域      │    CRC16      │
│  1 字节   │  1 字节  │    0~252 字节    │ 2 字节(低在前) │
└──────────┴──────────┴─────────────────┴───────────────┘
◄─ 帧前至少 3.5 字符静默 ─►          ◄─ 帧后至少 3.5 字符静默 ─►
```

- **从机地址**：1~247 为单播地址；**0 为广播**（所有从机执行写命令但都不应答，读命令不能广播）；248~255 保留。
- **功能码**：告诉从机"做什么"（见 2.5）。最高位有特殊含义：应答帧功能码 = 请求功能码 | 0x80 表示**异常应答**。
- **数据域**：起始地址、数量、字节数、寄存器值等，**除 CRC 外多字节字段一律大端**（高字节在前）。
- **CRC16**：覆盖"地址+功能码+数据域"，**低字节在前发送**（这是 Modbus 唯一的小端字段，历史遗留，面试常挖坑）。
- 帧最大长度 256 字节（地址1 + 功能码1 + 数据252 + CRC2）。
- 串行链路规定每字符 **11 位**：1 起始 + 8 数据 + 1 校验 + 1 停止；若配置为无校验，则要求 2 个停止位来凑足 11 位（实际工程中"无校验 + 1 停止位"也大量存在，对接时以设备手册为准）。

### 2.3 3.5 字符静默间隔：帧的边界靠"沉默"划定（面试高频）

RTU 帧**没有帧头帧尾定界符**（对比 Modbus ASCII 用 `:` 开头 `\r\n` 结尾）。那接收方怎么知道一帧从哪开始、到哪结束？答案：**用时间划界**。

- 帧与帧之间必须有 **≥ 3.5 个字符时间（t3.5）** 的总线静默；
- 一帧**内部**任意两个字符之间的间隔不得超过 **1.5 个字符时间（t1.5）**，超过则接收方应认定该帧不完整、丢弃。

字符时间 = 11 bit / 波特率。计算示例：

| 波特率 | 1 字符时间 | t1.5 | t3.5 |
|--------|-----------|------|------|
| 9600   | 1.146 ms  | 1.72 ms | 4.01 ms |
| 19200  | 0.573 ms  | 0.86 ms | 2.005 ms |
| > 19200 | - | 协议规定固定 750 µs | 协议规定固定 1.75 ms |

（高波特率下按比例缩小会对定时器精度提出苛刻要求，所以规范直接钉死两个固定值。）

**为什么 Linux 用户态很难精确实现 t1.5/t3.5（面试高频）**：

1. **VTIME 粒度太粗**：termios 的 `VTIME` 是字节间超时，单位 **0.1 秒 = 100ms**，而 t1.5 只有 0.75~1.7ms，差了两个数量级。`VMIN>0, VTIME>0` 方案只能检测"100ms 没来新字节"，无法按协议判帧。
2. **数据到达用户态的时延不确定**：UART 硬件通常有 FIFO + DMA，驱动可能凑够若干字节或等 idle 中断才推给 tty 层；`read()` 每次返回的字节数、时机都受驱动策略和调度影响。你在用户态观测到的"字节间隔"早已不是总线上的真实间隔。
3. 因此**用户态判帧不靠字符间隔，靠"长度预测 + 总超时"**：主站知道自己发的是什么请求，就能算出正常应答的精确长度（见第三章代码 `expect_len`），循环收字节直到凑够长度或超时；再用 CRC 做最终裁决。这是 libmodbus 等工业库的实际做法。
4. 真正需要硬实时判帧的场合（做**从站**、或总线监听器），要下沉到内核：有的 UART 驱动/SoC 支持接收超时中断（receiver timeout），或者用 RS485 转 CAN/专用 Modbus 芯片，或者干脆用 MCU 处理帧、Linux 只做上层。

### 2.4 CRC16-Modbus 完整实现

参数（面试可能让你手写）：多项式 0x8005（反射后按 **0xA001** 计算）、初值 **0xFFFF**、输入输出均反射、无最终异或。仓库 `03_单片机与RTOS/code/stm32_spi_flash.c` 里的 `CRC16_Calculate()` 就是**逐位法**的同一算法（那份代码用它校验 Flash 中的配置结构体，可见此算法在工程里的通用性）：

```c
/* 逐位法: 与 03_单片机与RTOS/code/stm32_spi_flash.c 中 CRC16_Calculate 完全一致的算法
 * 每字节循环 8 次, 慢但零内存开销, 适合 RAM 紧张的 MCU */
uint16_t crc16_modbus_bitwise(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;                 /* 初值 0xFFFF */
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];                    /* 低字节先异或进来(输入反射) */
        for (int b = 0; b < 8; b++) {
            if (crc & 0x0001)              /* 最低位为 1 才需要异或多项式 */
                crc = (crc >> 1) ^ 0xA001; /* 0xA001 = 0x8005 位反转 */
            else
                crc >>= 1;
        }
    }
    return crc;                            /* 发送时低字节在前! */
}
```

**查表法**：以空间换时间，把"一个字节进来后 8 次移位异或的净效果"预先算成 256 项表，运行时每字节只做一次查表 + 异或。下面用**初始化时生成表**的写法（避免手抄 256 个常量出错；产线代码可以把生成结果导出成 `static const` 数组固化在 Flash）：

```c
/* crc16_modbus.c —— 查表法 CRC16-Modbus */
#include <stdint.h>
#include <stddef.h>

static uint16_t crc16_table[256];   /* 256 项查找表, 512 字节 RAM */

/* 生成查找表: 对 0~255 每个"输入字节"预演一遍逐位法的 8 次循环 */
void crc16_table_init(void)
{
    for (int i = 0; i < 256; i++) {
        uint16_t crc = (uint16_t)i;
        for (int b = 0; b < 8; b++)
            crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : (crc >> 1);
        crc16_table[i] = crc;
    }
}

/* 查表法计算: 每字节一次查表, 速度约为逐位法的 8 倍 */
uint16_t crc16_modbus(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        /* (crc ^ 字节) 的低 8 位作为表索引, 高 8 位右移下来继续参与 */
        crc = (crc >> 8) ^ crc16_table[(crc ^ data[i]) & 0xFF];
    }
    return crc;
}
```

**自检向量**：帧 `01 03 00 00 00 02` 的 CRC 应为 0x0BC4，发送到线上的字节序是 `C4 0B`（低字节在前）。写完 CRC 代码先跑这个向量。

### 2.5 寄存器模型与四大常用功能码

Modbus 把从机的数据抽象成 4 张表（面试高频，注意"位/字"和"读写权限"两个维度）：

| 数据表 | 宽度 | 权限 | 传统编号区 | 典型映射 |
|--------|------|------|-----------|----------|
| 线圈（Coils） | 1 bit | 读/写 | 0xxxx | 继电器、开关输出 |
| 离散输入（Discrete Inputs） | 1 bit | 只读 | 1xxxx | 按键、限位开关状态 |
| 输入寄存器（Input Registers） | 16 bit | 只读 | 3xxxx | ADC 值、传感器读数 |
| 保持寄存器（Holding Registers） | 16 bit | 读/写 | 4xxxx | 配置参数、设定值 |

**编号与地址的换算坑**：设备手册写"40001 号寄存器"指的是保持寄存器区第 1 个，报文里的起始地址字段是 **0x0000**（编号从 1 起，协议地址从 0 起，再去掉区号前缀 4）。"4xxxx"只是人类习惯记法，报文中不存在。

四个必须熟练的功能码：

**0x03 读保持寄存器（最常用）**

```
请求: [地址][0x03][起始地址Hi][起始地址Lo][数量Hi][数量Lo][CRC_Lo][CRC_Hi]
应答: [地址][0x03][字节数N=数量×2][寄存器1_Hi][寄存器1_Lo]...[CRC_Lo][CRC_Hi]

例: 读 1 号从机 0x0000 起 2 个保持寄存器
请求: 01 03 00 00 00 02 C4 0B
应答: 01 03 04 01 02 03 04 2A 32   (寄存器值 0x0102, 0x0304)
```

**0x06 写单个保持寄存器**

```
请求: [地址][0x06][寄存器地址Hi][Lo][写入值Hi][Lo][CRC]
应答: 原样回显请求(这是 0x06 的确认方式)

例: 向 1 号从机 0x0001 写 0x0064(=100)
请求: 01 06 00 01 00 64 D9 D5
应答: 01 06 00 01 00 64 D9 D5   (完全相同)
```

**0x10 写多个保持寄存器**

```
请求: [地址][0x10][起始Hi][Lo][数量Hi][Lo][字节数N=数量×2][数据...][CRC]
应答: [地址][0x10][起始Hi][Lo][数量Hi][Lo][CRC]   (不回显数据)

例: 向 0x0000 起写 2 个寄存器(0x000A, 0x0102)
请求: 01 10 00 00 00 02 04 00 0A 01 02 C6 F0
应答: 01 10 00 00 00 02 41 C8
```

**0x01 读线圈**

```
请求: [地址][0x01][起始Hi][Lo][数量Hi][Lo][CRC]
应答: [地址][0x01][字节数][位打包数据...][CRC]
位打包: 第一个线圈在第一个数据字节的 bit0(LSB), 不足 8 位高位补 0

例: 读 0x0000 起 10 个线圈, 状态为 1101 0110 11 (线圈0..9)
应答数据域: 02 6B 03   (0x6B=0110 1011 对应线圈7..0, 0x03 对应线圈9..8)
```

### 2.6 异常应答（面试高频）

从机收到了 CRC 正确的帧、但**无法执行**时，返回异常帧（注意：CRC 错误时从机**不应答**，静默丢弃，主机靠超时发现）：

```
异常应答: [地址][功能码|0x80][异常码][CRC]
例: 请求读不存在的寄存器 → 01 83 02 C0 F1
```

| 异常码 | 名称 | 含义 |
|--------|------|------|
| 0x01 | Illegal Function | 从机不支持该功能码 |
| 0x02 | Illegal Data Address | 起始地址+数量越界 |
| 0x03 | Illegal Data Value | 数量/字节数字段非法 |
| 0x04 | Slave Device Failure | 从机执行时内部出错 |
| 0x06 | Slave Device Busy | 从机忙，主机应稍后重试 |

主机判定应答的完整决策树：**超时未收到 → 从机掉线/CRC 坏帧被丢；功能码最高位为 1 → 查异常码；CRC 不对 → 丢弃重试；一切正常 → 解析数据**。第三章代码完整实现了这棵树。

### 2.7 常见坑与排错表（Modbus RTU）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| CRC 总是不匹配 | 算法对但**字节序发反了**（CRC 高字节在前发了） | Modbus CRC 低字节在前；用 `01 03 00 00 00 02 C4 0B` 自检 |
| 读 40001 拿到的是隔壁寄存器的值 | 编号(从1) 与协议地址(从0) 差 1 | 报文地址 = 手册编号 - 40001 |
| 寄存器数值高低字节颠倒 | 寄存器内容是大端，主机按小端解析 | `(buf[0]<<8)|buf[1]` 组包 |
| 32 位浮点数解析出天文数字 | 两个寄存器的组合顺序有 ABCD/CDAB/BADC/DCBA 四种流派 | 查设备手册的 word order；试 CDAB（最常见变体） |
| 从机永远不应答 | 地址错/波特率错/校验位配置不一致/AB 反接 | 逐项对表；用 USB-485 工具+串口助手先手工验证 |
| 偶发超时，重试就好 | 主机请求间隔没留够 t3.5，从机判帧失败 | 两次请求之间强制 sleep ≥ 4 字符时间 |
| 收到的应答比预期长/短且 CRC 错 | 上一帧的残留字节混入（未清缓冲） | 发请求前 `tcflush(fd, TCIOFLUSH)` |
| 广播写之后立刻读，从机没反应 | 广播后从机需要处理时间（规范要求主机等待转向延时） | 广播后延时（如 100ms）再发下一请求 |

---

## 三、Modbus RTU 主站完整实战

目标：写一个**不依赖任何第三方库**的 Modbus RTU 主站，读取从机的保持寄存器。串口配置直接沿用 `serial_port.c` 已验证的 termios/poll 套路，新增的是：**组帧、长度预测收包、CRC 校验、异常码处理**四层。

**没有真实从机也能验证**：PC 上用 `socat -d -d pty,raw,echo=0 pty,raw,echo=0` 创建一对虚拟串口，一端跑本程序，另一端跑 `diagslave -m rtu /dev/pts/N`（开源 Modbus 从机模拟器）或 Python `pymodbus` 从机脚本。

```c
/*
 * modbus_rtu_master.c —— 无依赖 Modbus RTU 主站（读保持寄存器 0x03）
 *
 * 编译: gcc -Wall -O2 -o modbus_rtu_master modbus_rtu_master.c
 * 运行: ./modbus_rtu_master /dev/ttyUSB0 9600 1 0 2
 *       (设备 波特率 从机地址 起始寄存器 数量)
 *
 * 分层结构:
 *   串口层: open + termios 配置 (复用 serial_port.c 的套路)
 *   链路层: 组帧(CRC16) / 收帧(长度预测 + 截止时间) / 校验
 *   应用层: 0x03 请求构造与应答解析、异常码处理
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define RESP_TIMEOUT_MS   500   /* 整帧应答超时: 从机处理+传输的总预算 */
#define BYTE_TIMEOUT_MS    50   /* 帧内字节间超时: 首字节到达后, 后续字节
                                 * 若 50ms 没来就判定帧被截断(远大于 t1.5,
                                 * 因为用户态观测不到真实线间隔, 见 2.3) */

/* ---------------- CRC16 (查表法, 见 2.4) ---------------- */
static uint16_t crc16_table[256];

static void crc16_table_init(void)
{
    for (int i = 0; i < 256; i++) {
        uint16_t crc = (uint16_t)i;
        for (int b = 0; b < 8; b++)
            crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : (crc >> 1);
        crc16_table[i] = crc;
    }
}

static uint16_t crc16_modbus(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++)
        crc = (crc >> 8) ^ crc16_table[(crc ^ data[i]) & 0xFF];
    return crc;
}

/* ---------------- 串口层 ---------------- */
static speed_t baud_to_constant(long baud)
{
    switch (baud) {
        case 9600:   return B9600;
        case 19200:  return B19200;
        case 38400:  return B38400;
        case 57600:  return B57600;
        case 115200: return B115200;
        default:     return 0;
    }
}

/* 8N1 原始模式, 非阻塞 + poll 超时 —— 与 serial_port.c 相同思路 */
static int configure_serial(int fd, speed_t speed)
{
    struct termios tty;
    if (tcgetattr(fd, &tty) == -1) { perror("tcgetattr"); return -1; }

    cfmakeraw(&tty);                       /* 原始模式: 不做任何行处理 */
    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);

    tty.c_cflag &= ~(PARENB | CSTOPB | CSIZE | CRTSCTS);
    tty.c_cflag |= CS8 | CLOCAL | CREAD;   /* 8N1, 忽略猫控制线, 使能接收 */
    tty.c_cc[VMIN]  = 0;                   /* 非阻塞读, 超时交给 poll 管 */
    tty.c_cc[VTIME] = 0;

    if (tcsetattr(fd, TCSANOW, &tty) == -1) { perror("tcsetattr"); return -1; }
    return 0;
}

/* 单调时钟毫秒数: 用 CLOCK_MONOTONIC 做截止时间, 不受系统改时影响 */
static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* ---------------- 链路层: 发送一帧 ---------------- */
static int send_frame(int fd, const uint8_t *frame, size_t len)
{
    /* 清掉可能残留的上一帧应答, 避免混入本次接收 */
    tcflush(fd, TCIOFLUSH);

    size_t sent = 0;
    while (sent < len) {
        ssize_t n = write(fd, frame + sent, len - sent);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            perror("write");
            return -1;
        }
        sent += (size_t)n;
    }
    /* tcdrain: 等待数据真正从硬件发出。RS485 半双工下这一步
     * 是"发送完成"的必要保证(GPIO 控向方案在这之后才能切收) */
    if (tcdrain(fd) == -1) { perror("tcdrain"); return -1; }
    return 0;
}

/*
 * 链路层: 按"期望长度 + 双超时"收一帧
 * expect_len: 根据请求预测的正常应答长度
 * 返回: 实际收到的字节数; 0=整帧超时; -1=错误
 *
 * 策略(工业库通用做法, 见 2.3 节分析):
 *   1. 首字节必须在 RESP_TIMEOUT_MS 内到达(从机处理时间预算);
 *   2. 之后每个字节间隔不超过 BYTE_TIMEOUT_MS(帧内连续性);
 *   3. 收满 expect_len 即返回;
 *   4. 特殊: 收到第 2 字节发现功能码 | 0x80(异常应答),
 *      动态把期望长度改成 5(地址+功能码+异常码+CRC2)。
 */
static ssize_t recv_frame(int fd, uint8_t *buf, size_t cap,
                          size_t expect_len, uint8_t req_func)
{
    size_t got = 0;
    long long deadline = now_ms() + RESP_TIMEOUT_MS;

    while (got < expect_len && got < cap) {
        /* 首字节用整帧剩余预算, 后续字节用短的字节间超时 */
        int timeout = (got == 0)
                    ? (int)(deadline - now_ms())
                    : BYTE_TIMEOUT_MS;
        if (timeout <= 0) break;

        struct pollfd pfd = { .fd = fd, .events = POLLIN };
        int ready = poll(&pfd, 1, timeout);
        if (ready < 0) {
            if (errno == EINTR) continue;
            perror("poll");
            return -1;
        }
        if (ready == 0) break;              /* 超时: 帧结束或从机没应答 */

        ssize_t n = read(fd, buf + got, expect_len - got);
        if (n < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            perror("read");
            return -1;
        }
        got += (size_t)n;

        /* 已拿到功能码: 若是异常应答, 修正期望长度为 5 */
        if (got >= 2 && buf[1] == (req_func | 0x80))
            expect_len = 5;
    }
    return (ssize_t)got;
}

/* ---------------- 应用层: 0x03 读保持寄存器 ---------------- */
/*
 * slave:  从机地址 1~247
 * start:  起始寄存器协议地址(从 0 起)
 * count:  寄存器数量 1~125 (协议上限: 应答不能超 256 字节)
 * out:    输出数组, 至少 count 个 uint16_t
 * 返回:   0 成功; -1 通信错误; >0 为从机返回的异常码
 */
static int modbus_read_holding(int fd, uint8_t slave,
                               uint16_t start, uint16_t count,
                               uint16_t *out)
{
    uint8_t req[8];
    req[0] = slave;
    req[1] = 0x03;
    req[2] = (uint8_t)(start >> 8);     /* 起始地址: 大端 */
    req[3] = (uint8_t)(start & 0xFF);
    req[4] = (uint8_t)(count >> 8);     /* 数量: 大端 */
    req[5] = (uint8_t)(count & 0xFF);
    uint16_t crc = crc16_modbus(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);     /* CRC: 低字节在前! */
    req[7] = (uint8_t)(crc >> 8);

    if (send_frame(fd, req, sizeof(req)) < 0)
        return -1;

    /* 正常应答长度 = 地址1 + 功能码1 + 字节数1 + 数据2N + CRC2 */
    size_t expect = 5 + (size_t)count * 2;
    uint8_t resp[260];
    ssize_t n = recv_frame(fd, resp, sizeof(resp), expect, 0x03);
    if (n < 0) return -1;
    if (n == 0) {
        fprintf(stderr, "超时: 从机 %u 无应答(掉线/地址错/波特率错/CRC坏帧被从机丢弃)\n",
                slave);
        return -1;
    }
    if (n < 5) {
        fprintf(stderr, "应答过短(%zd 字节), 疑似帧被截断\n", n);
        return -1;
    }

    /* 第一道闸: CRC 校验(覆盖除 CRC 外的全部字节) */
    uint16_t calc = crc16_modbus(resp, (size_t)n - 2);
    uint16_t recv_crc = (uint16_t)resp[n - 2] | ((uint16_t)resp[n - 1] << 8);
    if (calc != recv_crc) {
        fprintf(stderr, "CRC 错误: 计算=0x%04X 收到=0x%04X, 丢弃整帧\n",
                calc, recv_crc);
        return -1;
    }

    /* 第二道闸: 地址匹配(总线上可能有别的对话残留) */
    if (resp[0] != slave) {
        fprintf(stderr, "地址不匹配: 期望 %u 收到 %u\n", slave, resp[0]);
        return -1;
    }

    /* 第三道闸: 异常应答 */
    if (resp[1] == (0x03 | 0x80)) {
        static const char *exc_name[] = {
            [1] = "非法功能码", [2] = "非法数据地址",
            [3] = "非法数据值", [4] = "从机故障", [6] = "从机忙",
        };
        uint8_t code = resp[2];
        fprintf(stderr, "从机异常应答: 码=0x%02X (%s)\n", code,
                (code <= 6 && exc_name[code]) ? exc_name[code] : "未知");
        return code;                        /* 把异常码交给调用者决策 */
    }

    /* 第四道闸: 长度与字节数字段一致性 */
    if (resp[1] != 0x03 || resp[2] != count * 2 ||
        n != (ssize_t)(5 + count * 2)) {
        fprintf(stderr, "应答格式异常: 功能码=0x%02X 字节数=%u 总长=%zd\n",
                resp[1], resp[2], n);
        return -1;
    }

    /* 解析数据: 每个寄存器 16 位大端 */
    for (uint16_t i = 0; i < count; i++)
        out[i] = ((uint16_t)resp[3 + i * 2] << 8) | resp[4 + i * 2];
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc != 6) {
        fprintf(stderr,
            "用法: %s <设备> <波特率> <从机地址> <起始寄存器> <数量>\n"
            "示例: %s /dev/ttyUSB0 9600 1 0 2\n", argv[0], argv[0]);
        return EXIT_FAILURE;
    }

    long baud   = strtol(argv[2], NULL, 10);
    int  slave  = atoi(argv[3]);
    int  start  = atoi(argv[4]);
    int  count  = atoi(argv[5]);
    speed_t speed = baud_to_constant(baud);
    if (speed == 0 || slave < 1 || slave > 247 ||
        count < 1 || count > 125) {
        fprintf(stderr, "参数非法\n");
        return EXIT_FAILURE;
    }

    crc16_table_init();

    int fd = open(argv[1], O_RDWR | O_NOCTTY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) { perror("open"); return EXIT_FAILURE; }
    if (configure_serial(fd, speed) < 0) { close(fd); return EXIT_FAILURE; }

    uint16_t regs[125];
    int ret = modbus_read_holding(fd, (uint8_t)slave,
                                  (uint16_t)start, (uint16_t)count, regs);
    if (ret == 0) {
        for (int i = 0; i < count; i++)
            printf("寄存器[%d] = 0x%04X (%u)\n", start + i, regs[i], regs[i]);
    }
    close(fd);
    return ret == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
```

**代码要点回顾**（面试可展开讲的设计决策）：

1. **长度预测而不是间隔判帧**：`expect = 5 + count*2` 来自请求本身，这是主站的天然优势（它知道自己问了什么）；异常应答长度固定 5 字节，收到 `func|0x80` 时动态收缩期望长度，避免傻等到超时。
2. **双超时**：整帧超时（从机处理预算）+ 字节间超时（帧连续性），用 `CLOCK_MONOTONIC` 算截止时间而不是反复重置固定超时，保证总时长可控。
3. **四道闸门**：CRC → 地址 → 异常码 → 长度一致性，顺序不能乱（CRC 不过的帧里任何字段都不可信）。
4. **发送前 `tcflush`、发送后 `tcdrain`**：前者防上一轮残留字节污染本轮解析，后者是半双工方向切换正确性的前提。

---

## 四、libmodbus 与 Modbus TCP

### 4.1 生产环境用 libmodbus

自己写主站是为了懂原理；产品代码建议用 [libmodbus](https://libmodbus.org/)（LGPL，Debian/Ubuntu：`sudo apt install libmodbus-dev`）。它把第三章那些细节（超时策略、异常映射到 errno、RTU/TCP 统一 API）都封装好了：

```c
/* libmodbus_demo.c —— 与第三章等价的功能, 20 行搞定
 * 编译: gcc -o libmodbus_demo libmodbus_demo.c $(pkg-config --cflags --libs libmodbus)
 */
#include <errno.h>
#include <modbus/modbus.h>
#include <stdio.h>

int main(void)
{
    /* 创建 RTU 上下文: 设备, 波特率, 校验('N'/'E'/'O'), 数据位, 停止位 */
    modbus_t *ctx = modbus_new_rtu("/dev/ttyUSB0", 9600, 'N', 8, 1);
    if (!ctx) { fprintf(stderr, "创建上下文失败\n"); return 1; }

    modbus_set_slave(ctx, 1);                     /* 目标从机地址 */
    modbus_set_response_timeout(ctx, 0, 500000);  /* 应答超时 500ms */
    /* 若驱动支持内核 RS485 模式, 一行切换(内部就是 TIOCSRS485): */
    /* modbus_rtu_set_serial_mode(ctx, MODBUS_RTU_RS485); */

    if (modbus_connect(ctx) == -1) {              /* 打开并配置串口 */
        fprintf(stderr, "连接失败: %s\n", modbus_strerror(errno));
        modbus_free(ctx);
        return 1;
    }

    uint16_t regs[2];
    int rc = modbus_read_registers(ctx, 0, 2, regs);   /* 功能码 0x03 */
    if (rc == -1) {
        /* 异常应答被映射为 errno, 如 EMBXILADD = 非法数据地址 */
        fprintf(stderr, "读失败: %s\n", modbus_strerror(errno));
    } else {
        printf("寄存器: 0x%04X 0x%04X\n", regs[0], regs[1]);
    }

    modbus_close(ctx);
    modbus_free(ctx);
    return rc == -1;
}
```

常用 API 与功能码的对应：`modbus_read_bits`(0x01)、`modbus_read_input_bits`(0x02)、`modbus_read_registers`(0x03)、`modbus_read_input_registers`(0x04)、`modbus_write_register`(0x06)、`modbus_write_registers`(0x10)。做从机用 `modbus_reply()` + `modbus_mapping_new()`。

### 4.2 Modbus TCP 与 RTU 的差异（面试高频）

Modbus TCP 把同一套"功能码+数据"（称为 PDU）装进 TCP（默认端口 **502**），帧结构变为 **MBAP 头 + PDU**：

```
RTU 帧:  [从机地址1][功能码1][数据N][CRC2]        ← 靠时间静默定界
TCP 帧:  [MBAP 头 7 字节][功能码1][数据N]          ← 靠长度字段定界

MBAP 头(全部大端):
┌───────────────┬───────────────┬───────────────┬───────────┐
│ 事务ID 2字节   │ 协议ID 2字节   │ 长度 2字节     │ 单元ID 1字节│
│ 请求应答配对用  │ 恒为 0x0000   │ =后续字节数    │ ≈从机地址   │
└───────────────┴───────────────┴───────────────┴───────────┘
```

| 差异点 | RTU | TCP |
|--------|-----|-----|
| 定界 | t3.5 时间静默 | MBAP 长度字段（TCP 是字节流，必须靠长度） |
| 校验 | CRC16 | **无**（TCP/以太网各层已有校验和） |
| 寻址 | 帧内从机地址 | IP:502 定位设备；单元 ID 用于 TCP 转 RTU 网关后面再选串口从机 |
| 并发 | 严格一问一答 | 事务 ID 允许**流水线**发多个未决请求 |
| 主从关系 | 单主 | 客户端/服务器，一个服务器可接多个客户端 |

**事务 ID 的意义**：主机发出的每个请求带递增 ID，应答原样带回，主机据此把乱序返回的应答配对到请求——这是 RTU"一问一答"模型做不到的并发能力来源。

### 4.3 常见坑与排错表（libmodbus / Modbus TCP）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| libmodbus 读超时但手工发帧正常 | 忘记 `modbus_set_slave()`（RTU 默认从机地址无效） | 显式设置从机地址 |
| RTU 偶发 "Invalid CRC" | 前一应答残留（响应超时设太短，慢从机的应答迟到串场） | 加大 response timeout；出错后 `modbus_flush(ctx)` |
| TCP 连不上 502 端口 | 设备只支持单客户端且已被占用 | 检查是否有别的 SCADA/调试工具占着连接 |
| 经 TCP 网关读串口从机失败 | 单元 ID 填了 0xFF/0 | 单元 ID 必须填网关后面 RTU 从机的真实地址 |
| TCP 长连接夜里断开后不再恢复 | 未处理 ECONNRESET 后重连 | 检测到错误后 `modbus_close`+`modbus_connect` 重连；开 TCP keepalive |

---

## 五、MQTT 协议模型

### 5.1 发布/订阅：与 Modbus 完全相反的通信哲学

Modbus 是"主机点名、从机应答"的**紧耦合轮询**；MQTT（Message Queuing Telemetry Transport）走**发布/订阅（Pub/Sub）**：

```
温度节点A ──发布──→ ┌──────────┐ ──推送──→ 手机 App(订阅 sensors/#)
温度节点B ──发布──→ │  Broker  │ ──推送──→ 数据库写入服务(订阅 sensors/+/temp)
告警服务  ──发布──→ │ (代理服务器)│ ──推送──→ 大屏(订阅 alarms/#)
                   └──────────┘
```

- **Broker（代理）** 是中枢：所有客户端只与 broker 建立一条 TCP 长连接（默认端口 **1883**，TLS 8883），发布者与订阅者互相**不知道对方存在**。
- 三重解耦（面试常问 pub/sub 的价值）：**空间解耦**（不需要知道对方 IP）、**时间解耦**（配合持久会话/retain，订阅者离线期间的消息可补投）、**同步解耦**（发布即返回，不等消费者处理）。
- 底层是 TCP 上的二进制协议，**固定头最小仅 2 字节**，为低带宽、不可靠网络（2G/4G/NB-IoT）设计。常用版本 3.1.1，v5.0 增加了原因码、消息过期、共享订阅等。

### 5.2 Topic 与通配符

Topic 是 UTF-8 字符串，用 `/` 分层，发布时必须用完整 topic，**订阅时**可用两种通配符：

| 通配符 | 含义 | 示例 |
|--------|------|------|
| `+` | 匹配**单层**任意内容 | `home/+/temperature` 匹配 `home/room1/temperature`，不匹配 `home/room1/dht22/temperature` |
| `#` | 匹配**任意多层**，只能放在末尾 | `home/#` 匹配 `home` 下所有层级 |

以 `$` 开头的 topic 保留给 broker 内部使用，如 `$SYS/broker/clients/connected`（订阅它可监控 broker 状态）。

设计约束：不要以 `/` 开头（会产生空层级）、不要在 topic 里放空格、层级里编码"设备 ID"方便用 `+` 横向聚合（见第七章）。

### 5.3 QoS 0/1/2 精确语义与代价（面试高频）

QoS 描述的是**客户端与 broker 之间单跳**的投递保证（端到端 QoS = 发布方 QoS 与订阅方 QoS 的**较小值**）：

**QoS 0 —— 至多一次（At most once）**

```
发布方 ── PUBLISH ──→ 接收方        （发完即忘, 不重传, 不确认）
```
TCP 断开、broker 崩溃期间的消息直接丢。代价最小：1 个报文，无状态。适合高频遥测（丢一个温度点无所谓，下一秒还有）。

**QoS 1 —— 至少一次（At least once）**

```
发布方 ── PUBLISH(packet id=N) ──→ 接收方
发布方 ←── PUBACK(N) ────────────  接收方
超时未收到 PUBACK: 重发 PUBLISH(DUP=1, id=N)
```
保证到达，但**可能重复**（PUBACK 丢了→发布方重发→接收方收到两次）。接收方业务必须**幂等**（如"写入温度记录"天然幂等，"余额+10"就不行）。代价：2 个报文 + 发送方需存储未确认消息。

**QoS 2 —— 恰好一次（Exactly once）**

```
发布方 ── PUBLISH(id=N) ──→ 接收方   接收方记录 id=N, 暂不向上投递重复
发布方 ←── PUBREC(N) ──────          （收到确认）
发布方 ── PUBREL(N) ──────→          （发布方释放: 我不会再重发了）
发布方 ←── PUBCOMP(N) ─────          （接收方删除 id 记录, 完成）
```
四次握手的本质：接收方用"记住 packet id 直到 PUBREL"来**去重**，PUBREL/PUBCOMP 负责让双方安全地删除这份去重状态。代价：4 个报文、双方都要持久化中间状态、吞吐量最低。只用于"重复执行有害且无法幂等"的场景（如计费、开关闸命令）。

**经验法则**：遥测用 QoS 0/1，命令用 QoS 1 + 业务层幂等（用命令序号去重），QoS 2 慎用——很多云平台（如 AWS IoT）干脆不支持 QoS 2。

### 5.4 Retain、遗嘱（LWT）、Keepalive（面试高频）

**Retain（保留消息）**：发布时置 retain 标志，broker 会为该 topic **保存最后一条**保留消息；此后任何新订阅者订阅匹配的 topic 时**立刻**收到它，不用等下一次发布。典型用途：设备状态、配置快照——新上线的监控页面立即知道"当前温度/设备在线状态"，而不是干等。清除方法：向该 topic 发布 retain 的**空消息**。

**遗嘱消息（LWT, Last Will and Testament）**：客户端在 **CONNECT 时**向 broker 登记一条遗嘱（topic + payload + QoS + retain）。当 broker 发现该客户端**非正常离线**（keepalive 超时、TCP 复位、协议错误——注意：主动发 DISCONNECT 正常下线**不会**触发遗嘱）时，替它发布这条遗嘱。这是 MQTT 解决"怎么知道设备掉线了"的标准姿势：

```
上线时:  CONNECT 携带遗嘱 {topic: status, payload: "offline", retain: 1}
        连上后自己立刻发布   {topic: status, payload: "online",  retain: 1}
拔网线:  broker 检测到 keepalive 超时 → 自动发布 "offline"(retain)
效果:    任何时刻订阅 status 的人都能拿到真实在线状态
```

**Keepalive**：CONNECT 里协商一个秒数 T。客户端保证任意 T 秒内至少发一个控制报文，无业务数据就发 2 字节的 **PINGREQ**（broker 回 PINGRESP）。broker 若在 **1.5×T** 内没收到任何报文，判定客户端死亡（触发遗嘱）。T 的取舍：太短费流量/电（NB-IoT 场景致命），太长掉线发现慢；蜂窝网络还要考虑运营商 NAT 表项超时（通常几分钟），keepalive 要短于 NAT 超时否则连接被静默掐断。

**Clean Session / 持久会话**：CONNECT 时 `clean_session=0` 则 broker 为该 client id 保存订阅关系和未投递的 QoS1/2 消息，设备重连后补投。代价是 broker 存储压力，海量设备时慎用。

### 5.5 为什么物联网选 MQTT 而不是 HTTP 轮询（面试高频）

| 维度 | HTTP 轮询 | MQTT |
|------|-----------|------|
| 获知新数据 | 客户端反复问"有没有新数据"（大量空轮询） | broker **推送**，事件驱动，零空轮询 |
| 单条消息开销 | 请求+响应头几百字节起（Header 不可压缩，短连接还要重复握手） | 固定头 2 字节 + topic；长连接建立一次 |
| 连接模型 | 短连接为主，频繁三次握手/TLS 握手 | 一条 TCP 长连接复用所有消息，双向通行 |
| 服务器→设备下发 | 设备在 NAT 后无公网地址，服务器**无法主动连**，只能靠设备轮询 | 设备主动外连 broker 并保持，**下行命令走同一条连接**天然穿透 NAT |
| 功耗 | 每次轮询唤醒射频模块 | keepalive 间隔可长达数分钟，配合 QoS 补投 |
| 可靠性语义 | 应用层自己实现重试/去重 | QoS 0/1/2 协议内建 |
| 适用 | 低频请求-应答（配置拉取、固件下载仍常用 HTTP） | 高频遥测、实时命令、海量长连接 |

一句话：**HTTP 是"拉"模型，MQTT 是"推"模型**；设备侧在 NAT 之后、带宽电量受限，这两点决定了遥测链路选 MQTT。

### 5.6 mosquitto 实操：五分钟跑通

```bash
# 1. 安装 broker 与命令行客户端 (Debian/Ubuntu)
sudo apt install mosquitto mosquitto-clients

# 2. 前台起 broker(调试模式 -v 打印每个报文), 默认监听 1883
mosquitto -v
# 注意: 2.0 之后默认只监听本机且拒绝匿名; 局域网联调需配置文件:
#   /etc/mosquitto/conf.d/dev.conf:
#     listener 1883 0.0.0.0
#     allow_anonymous true          # 仅限内网调试!
# 然后 sudo systemctl restart mosquitto

# 3. 终端 A: 订阅(通配符 + 打印 topic 的 -v)
mosquitto_sub -h localhost -t 'home/tempmon/+/telemetry' -v -q 1

# 4. 终端 B: 发布一条温度(QoS 1 + retain)
mosquitto_pub -h localhost -t 'home/tempmon/dev001/telemetry' \
              -m '{"temp":26.5,"ts":1753500000}' -q 1 -r

# 5. 验证 retain: 重新打开一个订阅终端, 立刻就能收到最后那条消息

# 6. 验证遗嘱: 订阅 status 后, 用 --will-* 连接再 Ctrl+C 强杀观察
mosquitto_sub -t 'home/tempmon/dev001/status' -v &
mosquitto_pub -t 'dummy' -m 'x' \
    --will-topic 'home/tempmon/dev001/status' --will-payload 'offline'

# 7. 观察 broker 自身状态
mosquitto_sub -t '$SYS/broker/clients/connected' -v
```

### 5.7 安全：用户名密码与 TLS

**用户名/密码**：CONNECT 报文自带 username/password 字段。broker 侧：

```bash
mosquitto_passwd -c /etc/mosquitto/passwd iotuser   # 创建口令文件
# 配置: password_file /etc/mosquitto/passwd
#       allow_anonymous false
```

**关键认知**：password 字段在 MQTT 报文里是**明文**传输的，没有 TLS 时等于裸奔。所以生产环境的组合是"TLS + 用户名密码"或"TLS 双向认证"。

**TLS 单向认证（8883 端口）**：客户端持有 CA 证书，验证 broker 的服务器证书（确认"我连的确实是我的 broker"），随后信道加密。客户端只需 `ca.crt`。

**TLS 双向认证（mTLS）**：在单向基础上，broker 也要求客户端出示证书（`client.crt` + `client.key`），实现**设备级身份认证**——每台设备烧录唯一证书，被盗用可单独吊销。AWS IoT/Azure IoT 默认就是这种模式。命令行验证：

```bash
mosquitto_pub --cafile ca.crt --cert client.crt --key client.key \
              -h broker.example.com -p 8883 -t 'test' -m 'hello'
```

此外 broker 侧还应配 **ACL**（`acl_file`）：限制每个用户名只能发布/订阅自己设备前缀的 topic，防止一台失陷设备冒充全网设备。

### 5.8 常见坑与排错表（MQTT 协议）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 两个客户端此起彼伏互相掉线 | **client id 相同**，broker 踢掉旧连接 | client id 必须全局唯一（拼 MAC/SN） |
| 新订阅者收不到"当前状态" | 状态消息没加 retain | 状态类消息发布时置 retain=1 |
| retain 旧值删不掉 | 不知道清除姿势 | 向该 topic 发 retain 的零长度消息 |
| 设备拔电了，平台一直显示在线 | 没设遗嘱，或状态没用 retain | LWT + retain 组合（见 5.4） |
| QoS 1 偶尔收到重复消息 | 协议本身允许（至少一次） | 订阅端按消息 id/业务序号去重，写幂等 |
| 蜂窝网络下连接"活着"但收不到下行 | NAT 表项超时被运营商掐了，TCP 半死 | keepalive 缩短到 NAT 超时以内（如 120s） |
| `#` 订阅收到海量消息把自己打挂 | 通配范围过大 | 订阅尽量精确；broker 侧用 ACL 禁止裸 `#` |
| mosquitto 本机能连局域网连不上 | 2.0+ 默认只听 127.0.0.1 | 配置 `listener 1883 0.0.0.0`（并关掉匿名裸奔） |
| 密码正确但连接被拒（rc=5） | allow_anonymous 与 password_file 配置顺序/未重启 | 检查配置生效；`mosquitto_log` 看拒绝原因 |

---

## 六、MQTT C 客户端实战

嵌入式 Linux 上两大主流 C 库：**libmosquitto**（mosquitto 项目自带，API 精简，`sudo apt install libmosquitto-dev`）和 **paho.mqtt.c**（Eclipse 出品，功能全）。本节用 libmosquitto——它在资源受限设备上更常见，且和第五章的 broker 同源。

### 6.1 完整示例：温度发布 + 命令订阅 + 断线重连

场景对齐 `10_应用项目实战/01_temperature_monitor`：周期发布温度遥测，订阅下行命令，掉线自动重连，异常断线时 broker 替我们发布 offline 遗嘱。

```c
/*
 * mqtt_temp_node.c —— 温度节点 MQTT 客户端
 *
 * 功能:
 *   1. 连接 broker(用户名密码 + 遗嘱注册)
 *   2. 连接成功后发布 retain 的 "online" 状态
 *   3. 每 5 秒发布一条温度遥测(QoS 1)
 *   4. 订阅下行命令 topic, 收到后打印(实际项目中解析执行)
 *   5. 断线自动重连(libmosquitto 内建指数退避)
 *
 * 编译: gcc -Wall -O2 -o mqtt_temp_node mqtt_temp_node.c -lmosquitto
 * 运行: ./mqtt_temp_node localhost 1883 dev001
 */
#include <mosquitto.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define KEEPALIVE_SEC  60      /* keepalive: 60s 内无报文则发 PINGREQ */
#define PUB_PERIOD_SEC 5       /* 遥测周期 */

static volatile sig_atomic_t g_running = 1;
static void on_signal(int sig) { (void)sig; g_running = 0; }

/* topic 模板: 遥测/状态/命令三分离(设计依据见第七章) */
static char topic_telemetry[128];
static char topic_status[128];
static char topic_cmd_sub[128];

/*
 * 连接结果回调: rc=0 成功
 * 注意: 订阅动作放在这里而不是 main 里——
 * 断线重连成功后此回调会再次触发, 订阅关系自动恢复
 * (clean_session=true 时 broker 不保存订阅, 必须重订)
 */
static void on_connect(struct mosquitto *mosq, void *userdata, int rc)
{
    (void)userdata;
    if (rc != 0) {
        fprintf(stderr, "连接被拒: %s\n", mosquitto_connack_string(rc));
        return;
    }
    printf("[mqtt] 已连接 broker\n");

    /* 声明在线: retain 保证任何新订阅者立刻看到最新状态 */
    mosquitto_publish(mosq, NULL, topic_status,
                      6, "online", 1 /*QoS*/, true /*retain*/);

    /* 订阅下行命令(QoS 1: 命令不能丢) */
    mosquitto_subscribe(mosq, NULL, topic_cmd_sub, 1);
}

/* 收到订阅消息的回调: 在 mosquitto 网络线程中执行, 不要做重活/阻塞 */
static void on_message(struct mosquitto *mosq, void *userdata,
                       const struct mosquitto_message *msg)
{
    (void)mosq; (void)userdata;
    printf("[mqtt] 命令到达 topic=%s payload=%.*s\n",
           msg->topic, msg->payloadlen, (char *)msg->payload);
    /* 实际项目: 解析 JSON → 投递到主线程队列(如 eventfd/管道唤醒 epoll)
     * → 执行 → 向 .../cmd/ack 发布执行结果 */
}

static void on_disconnect(struct mosquitto *mosq, void *userdata, int rc)
{
    (void)mosq; (void)userdata;
    /* rc==0 是我们主动断开; 非 0 是意外断线, loop 线程会自动重连 */
    if (rc != 0)
        fprintf(stderr, "[mqtt] 意外断线(rc=%d), 自动重连中...\n", rc);
}

/* 模拟读温度: 实际项目替换为 sensor.c 的读取函数 */
static double read_temperature(void)
{
    return 25.0 + (rand() % 100) / 10.0;
}

int main(int argc, char *argv[])
{
    if (argc != 4) {
        fprintf(stderr, "用法: %s <broker地址> <端口> <设备ID>\n", argv[0]);
        return EXIT_FAILURE;
    }
    const char *host = argv[1];
    int port = atoi(argv[2]);
    const char *dev_id = argv[3];

    snprintf(topic_telemetry, sizeof(topic_telemetry),
             "home/tempmon/%s/telemetry", dev_id);
    snprintf(topic_status, sizeof(topic_status),
             "home/tempmon/%s/status", dev_id);
    snprintf(topic_cmd_sub, sizeof(topic_cmd_sub),
             "home/tempmon/%s/cmd/+", dev_id);   /* 订阅本机全部命令 */

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    mosquitto_lib_init();

    /* client id 必须全局唯一, 否则互踢; clean_session=true 简化状态 */
    char client_id[64];
    snprintf(client_id, sizeof(client_id), "tempnode-%s", dev_id);
    struct mosquitto *mosq = mosquitto_new(client_id, true, NULL);
    if (!mosq) { perror("mosquitto_new"); return EXIT_FAILURE; }

    /* 遗嘱必须在 connect 之前注册(遗嘱是 CONNECT 报文的一部分) */
    mosquitto_will_set(mosq, topic_status, 7, "offline", 1, true);

    /* 用户名密码(生产环境须叠加 TLS, 见 6.3) */
    /* mosquitto_username_pw_set(mosq, "iotuser", "secret"); */

    /* 断线重连退避: 1s 起步, 指数增长封顶 30s */
    mosquitto_reconnect_delay_set(mosq, 1, 30, true);

    mosquitto_connect_callback_set(mosq, on_connect);
    mosquitto_message_callback_set(mosq, on_message);
    mosquitto_disconnect_callback_set(mosq, on_disconnect);

    if (mosquitto_connect(mosq, host, port, KEEPALIVE_SEC) != MOSQ_ERR_SUCCESS) {
        fprintf(stderr, "首次连接失败(broker 未启动?)\n");
        /* 注意: 即便首连失败也可以 loop_start 后靠重连机制拉起,
         * 这里为简单起见直接退出 */
        mosquitto_destroy(mosq);
        return EXIT_FAILURE;
    }

    /* loop_start: 创建独立网络线程处理收发/PING/重连
     * 主线程只管业务节拍, 这是最省心的集成方式 */
    mosquitto_loop_start(mosq);

    while (g_running) {
        char payload[128];
        int n = snprintf(payload, sizeof(payload),
                         "{\"temp\":%.1f,\"ts\":%lld}",
                         read_temperature(), (long long)time(NULL));

        /* QoS 1: broker 确认前库内部会保存并重传 */
        int rc = mosquitto_publish(mosq, NULL, topic_telemetry,
                                   n, payload, 1, false);
        if (rc != MOSQ_ERR_SUCCESS)
            fprintf(stderr, "[mqtt] 发布失败: %s (断线期间消息不缓存!)\n",
                    mosquitto_strerror(rc));
        else
            printf("[mqtt] 已发布: %s\n", payload);

        sleep(PUB_PERIOD_SEC);
    }

    /* 退出前主动声明 offline(优雅下线不会触发遗嘱, 要自己发) */
    mosquitto_publish(mosq, NULL, topic_status, 7, "offline", 1, true);
    mosquitto_disconnect(mosq);      /* 正常 DISCONNECT, 不触发遗嘱 */
    mosquitto_loop_stop(mosq, false);
    mosquitto_destroy(mosq);
    mosquitto_lib_cleanup();
    return EXIT_SUCCESS;
}
```

验证：起好 broker 后运行 `./mqtt_temp_node localhost 1883 dev001`，另开终端：

```bash
mosquitto_sub -t 'home/tempmon/#' -v            # 看遥测与状态
mosquitto_pub -t 'home/tempmon/dev001/cmd/set_threshold' -m '{"max":30}' -q 1
kill -9 <pid>                                    # 强杀, 观察 offline 遗嘱被 broker 发布
```

**断线期间发布会失败**这一点要特别注意：libmosquitto 在断线时 `mosquitto_publish` 返回 `MOSQ_ERR_NO_CONN`，**不会替你缓存**。要做"断网续传"需要自己维护一个磁盘/内存队列，重连回调里补发——这是物联网网关的经典必答题。

### 6.2 与 epoll 事件循环集成（面试高频）

`loop_start()` 多开一个线程，对于已经有 epoll 主循环的程序（比如温度项目本身就用 epoll 管串口 + 定时器），更优雅的做法是把 mosquitto 的 socket **并入你自己的 epoll**。libmosquitto 为此暴露了四个关键 API：

```c
int  mosquitto_socket(mosq);        /* 拿到底层 socket fd, 加进 epoll  */
int  mosquitto_loop_read(mosq, 1);  /* fd 可读时调用: 收报文+触发回调  */
int  mosquitto_loop_write(mosq, 1); /* fd 可写且有待发数据时调用       */
bool mosquitto_want_write(mosq);    /* 是否有数据等待写(决定要不要关注 EPOLLOUT) */
int  mosquitto_loop_misc(mosq);     /* 周期调用(~1s): 处理 keepalive PING、
                                       重传 QoS 消息、检测超时          */
```

集成骨架（省略错误处理，配合 timerfd）：

```c
/* 事件循环集成骨架: mosquitto fd + timerfd 统一挂 epoll */
int epfd = epoll_create1(EPOLL_CLOEXEC);
int mfd  = mosquitto_socket(mosq);           /* 连接成功后才有效 */

struct epoll_event ev = { .events = EPOLLIN, .data.fd = mfd };
epoll_ctl(epfd, EPOLL_CTL_ADD, mfd, &ev);

int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC);  /* 1s 周期 */
/* ... timerfd_settime 设 1s ... 并加入 epoll ... */

for (;;) {
    /* 动态调整对 EPOLLOUT 的关注: 有待发数据才关注, 否则会busy唤醒 */
    ev.events = EPOLLIN | (mosquitto_want_write(mosq) ? EPOLLOUT : 0);
    ev.data.fd = mfd;
    epoll_ctl(epfd, EPOLL_CTL_MOD, mfd, &ev);

    struct epoll_event out[8];
    int n = epoll_wait(epfd, out, 8, -1);
    for (int i = 0; i < n; i++) {
        if (out[i].data.fd == mfd) {
            if (out[i].events & EPOLLIN)  mosquitto_loop_read(mosq, 1);
            if (out[i].events & EPOLLOUT) mosquitto_loop_write(mosq, 1);
        } else if (out[i].data.fd == tfd) {
            uint64_t exp; read(tfd, &exp, sizeof(exp));  /* 清计数 */
            mosquitto_loop_misc(mosq);   /* keepalive/重传的心脏 */
            /* 这里也可以顺便做周期遥测发布 */
        }
    }
}
```

三个必须答对的细节：

1. **`mosquitto_loop_misc` 不能省**：PINGREQ 的发送、QoS 重传定时器都靠它驱动。只处理读写事件不调它，keepalive 一到就被 broker 踢。
2. **EPOLLOUT 要按需注册**：socket 大部分时间可写，常挂 EPOLLOUT 会让 epoll_wait 空转（busy loop）。模式是"`want_write()` 为真才 MOD 上 EPOLLOUT，写完再摘掉"——这个模式对任何非阻塞网络库都适用（面试可迁移到 openssl/libcurl）。
3. **重连后 fd 会变**：断线重连（`mosquitto_reconnect`）会创建新 socket，必须从 epoll 里删除旧 fd、加入新 fd。漏掉这步的症状是"重连成功但再也收不到消息"。

### 6.3 TLS 接入（代码增量）

在 6.1 的代码里 `mosquitto_connect` 之前加：

```c
/* 单向认证: 只验证服务器身份 + 加密信道 */
mosquitto_tls_set(mosq, "/etc/ssl/certs/ca.crt",  /* CA 证书 */
                  NULL,                            /* 或 CA 目录 */
                  NULL, NULL, NULL);               /* 客户端证书三元组不填 */

/* 双向认证(mTLS): 追加客户端证书与私钥 */
mosquitto_tls_set(mosq, "ca.crt", NULL,
                  "client.crt",                    /* 设备证书 */
                  "client.key",                    /* 设备私钥 */
                  NULL);                           /* 私钥口令回调 */

/* 端口改 8883 */
mosquitto_connect(mosq, host, 8883, KEEPALIVE_SEC);
```

调试期常见需求"自签名证书先跑通"：`mosquitto_tls_insecure_set(mosq, true)` 可跳过主机名校验——**上线前必须去掉**，否则中间人攻击形同虚设。

### 6.4 常见坑与排错表（MQTT 客户端编程）

| 现象 | 可能原因 | 排查/解决 |
|------|----------|-----------|
| 连上 60~90 秒后必掉线 | 只调了 connect 没跑 loop（PINGREQ 没人发） | `loop_start()`/`loop_forever()`/自集成时保证 `loop_misc` 周期执行 |
| 重连后订阅失效 | clean_session=true 时 broker 不保留订阅 | 把 subscribe 写进 on_connect 回调（重连即重订） |
| 断网期间发布的数据丢了 | libmosquitto 断线时不缓存 publish | 自建待发队列，on_connect 里补发 |
| 回调里做耗时操作导致收发卡死 | 回调运行在网络线程上下文 | 回调只入队 + eventfd 唤醒主循环处理 |
| epoll 集成后 CPU 100% | 常驻 EPOLLOUT 导致空转 | 按 `mosquitto_want_write()` 动态增删 EPOLLOUT |
| 重连成功但收不到任何消息 | epoll 里还是旧 socket fd | 重连后重新 `mosquitto_socket()` 并更新 epoll |
| TLS 握手失败 `certificate verify failed` | CA 不对/证书过期/主机名不匹配 | `openssl s_client -connect host:8883` 独立验证证书链 |
| 两台设备互踢 | client id 重复 | client id 拼入设备唯一 SN |

---

## 七、温度监控项目接入 MQTT 的设计

把 `10_应用项目实战/01_temperature_monitor`（本地采集 + 阈值报警）升级为可远程监控的物联网节点。核心是 **topic 的三分离设计：遥测（telemetry）、命令（cmd）、状态（status）互不混用**。

### 7.1 Topic 规划

```
home/tempmon/<device_id>/telemetry            设备→云  温度遥测       QoS 0/1  不retain
home/tempmon/<device_id>/status               设备→云  在线状态       QoS 1    retain ★
home/tempmon/<device_id>/event/over_temp      设备→云  超温告警事件    QoS 1    不retain
home/tempmon/<device_id>/cmd/set_threshold    云→设备  设置阈值命令    QoS 1
home/tempmon/<device_id>/cmd/get_config       云→设备  查询配置命令    QoS 1
home/tempmon/<device_id>/cmd/ack              设备→云  命令执行回执    QoS 1
```

设计理由（面试可逐条展开）：

1. **方向单一**：每个 topic 只有一个发布方。设备只发 telemetry/status/event/ack，只订 `cmd/+`（除 ack 外）。避免"自己订到自己发的消息"这种回环 bug，ACL 也好写（设备账号只允许 publish 自己前缀、subscribe 自己的 cmd）。
2. **设备 ID 放中间层**：后台用 `home/tempmon/+/telemetry` 一次订阅全部设备的遥测；运维排查单台用完整 topic。ID 若放末尾则做不到按类型聚合。
3. **遥测不 retain，状态必 retain**：遥测是流（旧值无意义），状态是快照（新订阅者需要立即拿到）。status 与 LWT 配对：上线发 `online`(retain)，遗嘱注册 `offline`(retain)，任何观察者任何时刻订阅都能得到真值。
4. **命令与回执分离 + 序号幂等**：命令 payload 带 `"seq"` 字段，设备执行后向 `cmd/ack` 回 `{"seq":N,"ok":true}`；QoS 1 重复投递时设备发现 seq 已处理直接重发上次 ack。这就是"QoS 1 + 业务幂等 ≈ 恰好一次"的工程实现。
5. **事件独立于遥测**：超温告警走 `event/` 且 QoS 1，即使遥测用 QoS 0 丢了点，告警也不会丢；后台告警服务只订 `home/tempmon/+/event/#`，不用从遥测流里过滤。

### 7.2 Payload 约定

```json
// telemetry (周期上报)
{"ts": 1753500000, "temp": 26.5, "seq": 1024}

// cmd/set_threshold (下行)
{"seq": 88, "max": 30.0, "min": 5.0}

// cmd/ack (设备回执)
{"seq": 88, "ok": true, "msg": ""}
```

带 `ts`（设备时间戳）便于服务端发现设备时钟漂移；带 `seq` 便于丢包统计与命令去重。字段名保持短——蜂窝流量按字节计费。

### 7.3 进程结构（与既有 epoll 架构融合）

```
温度监控进程 (单进程单 epoll 主循环)
├── timerfd(1s)     → 读传感器(sensor.c) → 环形缓冲
├── timerfd(5s)     → 组 JSON → mosquitto_publish(telemetry)
├── mosquitto fd    → loop_read/loop_write(见 6.2), on_message 收 cmd
├── timerfd(1s)     → mosquitto_loop_misc(keepalive/重传)
└── 串口 fd(可选)    → 若温度来自 Modbus RTU 从机, 用第三章主站代码轮询
                       —— 至此本文两大部分在同一个进程里会师:
                       南向 RS-485/Modbus 采集, 北向 MQTT 上云,
                       这正是"工业网关"这类产品的最小原型
```

---

## 八、面试高频问答汇总

**Q1：RS-485 为什么抗干扰能力强、传输距离远？**
差分传输：接收端只判 A、B 差值，共模干扰同时叠加到两根线上被减法抵消；配合双绞线保证两线受扰一致。此外收发器共模输入范围宽（-7~+12V），容忍站点间地电位差。TTL 单端信号以地为参考，地电位漂移和耦合噪声直接叠加在判决电平上。

**Q2：RS-485 半双工的方向切换在 Linux 下怎么做才可靠？**
优先用内核 RS485 模式（`ioctl(fd, TIOCSRS485, &conf)`，`SER_RS485_ENABLED | SER_RS485_RTS_ON_SEND`），由驱动在发送起止时刻自动翻转 RTS 控制 DE；或选自动方向收发器（MAX13487）。用户态 GPIO 方案受调度抖动影响，`write()` 返回不等于发送完成，必须 `tcdrain()` 且仍有毫秒级不确定性，高波特率下不可靠。

**Q3：Modbus RTU 怎么划分帧边界？在 Linux 用户态怎么实现？**
协议靠时间：帧间 ≥3.5 字符静默，帧内字符间隔 ≤1.5 字符。用户态做不到（VTIME 粒度 100ms，且驱动 FIFO/调度让用户态观测不到真实线上间隔），所以主站用"长度预测 + 整帧超时 + 字节间粗超时"收包，CRC 做最终裁决；需要严格判帧（从站/监听器）要靠内核接收超时中断或 MCU 前置处理。

**Q4：Modbus CRC16 的参数和字节序？**
多项式 0x8005（反射计算用 0xA001），初值 0xFFFF，输入输出反射，无最终异或；CRC 是帧内唯一低字节在前的字段，其余多字节字段大端。校验向量：`01 03 00 00 00 02` → CRC=0x0BC4，线上字节 `C4 0B`。

**Q5：从机收到坏帧会怎样？主机怎么区分"从机不在"和"从机拒绝"？**
CRC 错的帧从机静默丢弃、不应答——主机只能靠超时发现；CRC 对但无法执行时从机回异常帧（功能码|0x80 + 异常码）。所以主机侧：超时→物理层/链路问题或从机掉线；异常码→链路健康、请求内容有问题（02 地址越界、03 数值非法等）。

**Q6：Modbus TCP 为什么不要 CRC？MBAP 头里事务 ID 干什么用？**
TCP 与以太网帧本身已有校验和与重传，链路完整性由传输层保证；帧定界由 MBAP 的长度字段完成（TCP 是字节流无消息边界）。事务 ID 让客户端把乱序到达的应答与请求配对，从而支持一条连接上多个未决请求（流水线），这是 RTU 严格一问一答做不到的。

**Q7：MQTT QoS 1 和 QoS 2 的本质区别？为什么 QoS 2 要四次握手？**
QoS 1 只有 PUBLISH/PUBACK，ACK 丢失会导致重发→接收方可能收到重复，语义"至少一次"。QoS 2 的接收方记住 packet id 实现去重（收到重复 PUBLISH 不再上抛），PUBREL/PUBCOMP 两步用于双方安全地释放这份去重状态——少任何一步，都会在"消息不丢"和"状态不泄漏"之间顾此失彼。工程上常用 QoS 1 + 业务幂等替代 QoS 2。

**Q8：怎么让平台可靠地知道设备离线了？**
LWT + retain + keepalive 三件套：设备 CONNECT 时注册遗嘱（status topic、payload=offline、retain=1），连上后自己发布 online(retain)。正常下线前主动发 offline 再 DISCONNECT；异常断线（keepalive 1.5 倍超时、TCP 复位）由 broker 代发遗嘱。任何订阅者任何时刻订阅 status 都能拿到 retain 的最新真值。

**Q9：MQTT 客户端 fd 怎么并入已有 epoll 主循环？**
`mosquitto_socket()` 取 fd 挂 EPOLLIN；`mosquitto_want_write()` 为真时才挂 EPOLLOUT（避免空转）；可读调 `mosquitto_loop_read`，可写调 `mosquitto_loop_write`；另用 timerfd 每秒调 `mosquitto_loop_misc`（驱动 keepalive PING 和 QoS 重传）。重连后 socket 会变，必须更新 epoll 注册。

**Q10：为什么设备端上报走 MQTT 而不是 HTTP？**
设备在 NAT 后没有公网可达地址，HTTP 下服务器无法主动推送、只能设备高频轮询（空请求浪费流量电量、实时性差）；MQTT 设备主动外连 broker 维持一条 TCP 长连接，上下行都走这条连接，天然穿透 NAT；报文固定头 2 字节开销极小，QoS 语义协议内建。HTTP 仍适合固件下载、大文件等请求-应答场景。

---

## 九、自测题

1. 一条 RS-485 总线波特率 9600、线长 800 米，通信偶发误码；测量发现总线末端波形振铃严重，空闲时 AB 差压在 ±100mV 漂移。指出两个硬件问题及修复方法。
2. 写出 Modbus RTU 请求帧：读取 5 号从机、起始编号 40011、共 4 个保持寄存器（CRC 可用 `XX XX` 占位，但必须写对起始地址字段）。
3. 主机发出读保持寄存器请求后收到 `05 83 02 XX XX`，这说明什么？主机接下来应该怎么做？
4. 为什么 Modbus RTU 主站在 Linux 用户态无法用 VMIN/VTIME 实现 t1.5 判帧？工业库实际用什么方案收包？
5. `write()` 返回成功后立即拉低 RS-485 的 DE 引脚，会发生什么？正确做法是什么（给出两种）？
6. Modbus TCP 的 MBAP 头共几个字节？逐字段说明含义，并解释为什么没有 CRC 字段。
7. QoS 1 下订阅方为什么可能收到重复消息？请描述具体的报文丢失场景，并给出工程上的应对。
8. 设备用 MQTT 上报状态，要求"监控页面无论何时打开都能立即显示设备真实在线状态"，写出完整机制（涉及 3 个 MQTT 特性）。
9. keepalive 设为 60 秒，客户端 90 秒没发任何报文，broker 会在什么时间点做什么动作？该动作与遗嘱的关系？
10. 把 libmosquitto 集成进 epoll 时，为什么不能把 EPOLLOUT 常驻在 interest 集合里？正确模式是什么？
11. 订阅 `home/+/telemetry` 和 `home/#` 分别能否匹配 `home/dev1/telemetry`、`home/dev1/sub/telemetry`、`home`？
12. 温度项目的命令下行用 QoS 1，如何保证"设置阈值"命令不被重复执行两次？

---

## 十、自测题参考答案

**1.** ① 缺终端电阻：800 米长线上信号反射造成振铃，在总线两个物理末端各并联 120Ω（匹配双绞线特征阻抗）；② 缺偏置电阻：空闲时总线悬浮在 ±200mV 不确定区内漂移导致接收器输出乱跳，加 680Ω 上拉（A 对 VCC）与 680Ω 下拉（B 对 GND），或更换内置 fail-safe 的收发器。

**2.** 编号 40011 → 协议地址 = 40011 - 40001 = 10 = 0x000A。帧：`05 03 00 0A 00 04 XX XX`（从机 05，功能码 03，起始 0x000A，数量 0x0004，CRC 低字节在前）。

**3.** 功能码 0x83 = 0x03|0x80，是异常应答；异常码 0x02 = 非法数据地址，说明请求的起始地址+数量越界了。链路和从机本身是健康的（能正确应答），主机不该盲目重试同一请求（会得到同样的异常），应检查寄存器地址表/手册编号换算（常见就是差 1 或没减 40001），修正后再发。

**4.** VTIME 单位是 0.1 秒（100ms），而 t1.5 在 19200bps 下只有 0.86ms（高波特率固定 750µs），粒度差两个数量级；且 UART FIFO/DMA、驱动上推策略、进程调度使用户态观测到的字节间隔与总线真实间隔无关。工业库（libmodbus 等）的方案：主站根据请求计算应答的精确期望长度，用"整帧超时 + 较粗的字节间超时"循环收满期望长度，异常应答（功能码|0x80）时把期望长度动态改为 5，最后用 CRC 裁决帧的完整性。

**5.** `write()` 成功只表示数据进入内核 tty 缓冲区，此时拉低 DE 会把还没移出 UART 移位寄存器的尾部字节掐掉（从机收到截断帧，CRC 失败静默丢弃，主机超时）。正确做法：① 用内核 RS485 模式（TIOCSRS485），驱动在硬件发送完成时自动翻转 RTS；② 用自动方向收发器（如 MAX13487）从硬件上消除方向控制。（若被迫用 GPIO：必须 `tcdrain()` 等待发送完成后再翻转，且接受其毫秒级抖动。）

**6.** 7 字节：事务 ID（2B，客户端递增，应答原样带回用于请求-应答配对，支持流水线并发）、协议 ID（2B，恒 0）、长度（2B，其后所有字节数 = 单元 ID+PDU）、单元 ID（1B，供 TCP 转 RTU 网关选择其后的串口从机）。不需要 CRC 是因为 TCP 校验和 + 以太网 FCS 已保证链路数据完整性，帧定界也改由长度字段完成。

**7.** 场景：发布方（或 broker 向订阅方投递时）发出 PUBLISH，接收方处理并回了 PUBACK，但 PUBACK 在网络中丢失；发送方超时后重发 DUP=1 的同 id PUBLISH，接收方于是第二次收到该消息。QoS 1 的语义就是"至少一次"，协议不负责去重。应对：业务层幂等——payload 携带业务序号/唯一 id，消费端记录已处理序号，重复到达时跳过执行（可重发上次结果）。

**8.** ① 遗嘱 LWT：CONNECT 时注册遗嘱（topic=status，payload="offline"，retain=1），设备异常断线时 broker 代为发布；② retain：online/offline 都以 retain 发布，broker 永远保存该 topic 最新值，新订阅者订阅瞬间即收到；③ keepalive：设备定期心跳，broker 在 1.5 倍 keepalive 无报文时判死并触发遗嘱。上线时设备自己发布 "online"(retain)，正常退出前主动发布 "offline" 再 DISCONNECT（因为优雅断开不触发遗嘱）。

**9.** broker 的判死门限是 1.5 × keepalive = 90 秒：自最后一个报文起 90 秒仍无任何报文（包括 PINGREQ）到达，broker 即关闭该连接，并视为非正常离线——如果该客户端 CONNECT 时注册过遗嘱，broker 此刻代其发布遗嘱消息。

**10.** TCP socket 绝大多数时间处于可写状态，EPOLLOUT 常驻会让 `epoll_wait` 立即返回、循环空转，CPU 100%。正确模式：只有 `mosquitto_want_write()` 返回 true（库内有待发数据）时才通过 `EPOLL_CTL_MOD` 加上 EPOLLOUT，触发后调 `mosquitto_loop_write`，待发数据清空后再把 EPOLLOUT 摘掉。该模式适用于所有非阻塞写场景。

**11.** `home/+/telemetry`：匹配 `home/dev1/telemetry`（+ 恰好占一层）；不匹配 `home/dev1/sub/telemetry`（中间是两层）；不匹配 `home`（层数不符）。`home/#`：三者全部匹配（# 匹配其父层级本身及任意深的子层级，`home` 本身也被 `home/#` 匹配）。

**12.** 命令 payload 携带单调递增的 `seq`，设备持久记录"已执行的最大 seq（或最近若干 seq）"：收到 QoS 1 重复投递的同 seq 命令时不再执行动作，直接向 `cmd/ack` 重发上次的执行结果。即"QoS 1 保证命令至少到达一次 + 业务 seq 去重保证至多执行一次"，合起来达到恰好一次的效果；ack 也走 QoS 1，云端同样按 seq 对 ack 去重。

---

> **延伸阅读**：Modbus 官方规范《Modbus Application Protocol Specification V1.1b3》与《Modbus over Serial Line V1.02》（t1.5/t3.5 的原始出处）；OASIS《MQTT Version 3.1.1 / 5.0》规范；libmodbus 源码中 `_modbus_rtu_recv` 的收包状态机与本文第三章思路可互相印证。
