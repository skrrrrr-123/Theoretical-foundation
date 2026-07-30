# CAN 总线学习笔记：按江协科技课程路径重写

> 说明：本文根据项目内已有 `CAN_Communication_Guide.md`、江协科技公开的 CAN 课程目录与公开资料链接，以及 Bosch、TI、ST 等公开技术资料重新整理。它是原创学习笔记，不是课程逐字稿。

## 0. 学习路线

江协科技这套 CAN 课程的公开目录大致是：

| 课程段落 | 本文对应内容 | 目标 |
| --- | --- | --- |
| CAN 简介 & 硬件电路 | 第 1、2 章 | 先知道 CAN 是什么、怎么接线、为什么需要收发器 |
| 帧格式 | 第 3 章 | 看懂标准帧、扩展帧、数据帧、遥控帧 |
| 位同步 | 第 4 章 | 会算 STM32 bxCAN 的波特率和采样点 |
| 仲裁 | 第 5 章 | 理解为什么 ID 小优先级高、为什么仲裁不破坏数据 |
| 错误处理 | 第 6 章 | 能根据错误现象定位接线、波特率、ACK、过滤器问题 |
| STM32 CAN 外设 | 第 7、8 章 | 会配置 GPIO、CAN 初始化、发送、接收、过滤器 |
| 环回测试 / 多机通信 / 中断接收 / 数据策略 | 第 9、10 章 | 能从单板自测推进到多个设备互发数据 |

建议学习顺序：

1. 先把第 1 到第 6 章看完，建立协议模型。
2. 再跟着第 7 到第 9 章写代码，先做环回，再接收发器和第二块板。
3. 最后用第 10 到第 12 章做排错、协议设计和复盘。

## 1. CAN 是什么

CAN 是 Controller Area Network，控制器局域网。它最初面向汽车电子，后来也大量用于工业控制、机器人、电机驱动、BMS、电梯、医疗设备等场景。

它最核心的特点不是“速度特别快”，而是：

- 多主机：总线上每个节点都可以主动发送，不需要固定主机轮询。
- 广播式：发送者把消息发到总线上，所有节点都能听到。
- 以消息 ID 为中心：CAN 没有传统意义上的“从机地址”，ID 描述的是消息类型，也决定优先级。
- 差分传输：CAN_H 和 CAN_L 两根线共同表示信号，抗干扰强。
- 硬件仲裁：多个节点同时发送时，优先级高的消息继续发送，优先级低的节点自动退让。
- 硬件错误处理：CRC、ACK、位监测、位填充、格式检查、错误计数器等机制都在协议里。

把 CAN 和常见嵌入式总线放一起看：

| 协议 | 拓扑 | 典型线数 | 典型用途 | 核心差异 |
| --- | --- | --- | --- | --- |
| UART | 点对点 | TX/RX/GND | 模块串口、调试 | 两端通信，协议简单 |
| I2C | 主从总线 | SCL/SDA/GND | 板内低速芯片 | 地址寻址，主机发起 |
| SPI | 主从总线 | SCK/MOSI/MISO/CS | 板内高速芯片 | 速度快，占线多 |
| CAN | 多主差分总线 | CAN_H/CAN_L/GND | 多控制器网络 | 消息 ID、仲裁、强错误处理 |

一句话理解：CAN 适合“一堆控制器在嘈杂环境下可靠交换短消息”。

## 2. 硬件电路

### 2.1 控制器和收发器

STM32 里面的 bxCAN 外设只是 CAN 协议控制器，它输出的是 MCU 逻辑电平：

```text
STM32 bxCAN 控制器
  CAN_TX  ---->  收发器 TXD
  CAN_RX  <----  收发器 RXD
```

真正挂到总线上的差分信号由 CAN 收发器完成：

```text
        MCU 逻辑侧                         差分总线侧

STM32 CAN_TX  --->  TXD   CAN 收发器   CANH  ----------------- CANH
STM32 CAN_RX  <---  RXD               CANL  ----------------- CANL
GND            ---- GND               GND   ----------------- GND
```

常见模块：

| 收发器 | 供电 | 适合场景 | 注意点 |
| --- | --- | --- | --- |
| SN65HVD230 | 3.3 V | STM32 3.3 V 系统 | 直接和 3.3 V MCU 逻辑匹配 |
| TJA1050 | 5 V | 常见 5 V CAN 模块 | 某些模块 TXD/RXD 对 3.3 V 兼容性要看原理图 |
| MCP2551 | 5 V | 老款模块 | 同样要确认 MCU 逻辑电平 |

课程实验如果使用面包板，一般是 MCU 板 + CAN 收发器模块 + 双绞线/杜邦线。正式工程中不建议用长面包板线跑高速 CAN。

### 2.2 显性和隐性

CAN 总线上有两个逻辑状态：

| 总线状态 | 逻辑值 | CAN_H | CAN_L | 差分电压 | 特点 |
| --- | --- | --- | --- | --- | --- |
| 隐性 Recessive | 1 | 约 2.5 V | 约 2.5 V | 约 0 V | 空闲状态，弱状态 |
| 显性 Dominant | 0 | 约 3.5 V | 约 1.5 V | 约 2 V | 能覆盖隐性，强状态 |

关键规则：只要有节点发送显性 0，总线就是 0；只有所有节点都释放为隐性 1，总线才是 1。

这条规则直接支撑了仲裁：

```text
节点 A 发 1，节点 B 发 0
总线上实际是 0
节点 A 一边发一边读，发现“我发 1 但总线是 0”，说明自己输了
```

### 2.3 线型拓扑和终端电阻

CAN 推荐使用线型总线，两端各放一个 120 欧终端电阻：

```text
120Ω                                                       120Ω
 |                                                         |
CANH ===================== 主干线 ========================= CANH
CANL ===================== 主干线 ========================= CANL
       |                 |                 |
     节点 1            节点 2            节点 3
```

接线要点：

- 只有总线两端放终端电阻，不是每个节点都放。
- 断电测 CAN_H 和 CAN_L，两个 120 欧并联时大约是 60 欧。
- 多板通信需要共地，尤其是实验室短距离模块。
- 支线越短越好，支线太长会带来反射。
- CAN_H 和 CAN_L 不要接反；接反通常表现为完全收不到或错误计数快速上升。

### 2.4 第一次上电前检查

| 检查项 | 正确状态 |
| --- | --- |
| CAN_TX/CAN_RX | MCU 到收发器 TXD/RXD 没接反 |
| CAN_H/CAN_L | 所有节点 H 接 H，L 接 L |
| GND | 节点之间共地 |
| 终端电阻 | 总线两端各 120 欧，整体约 60 欧 |
| 波特率 | 所有节点完全一致 |
| 模式 | 多机通信必须 normal，不是 loopback/silent |
| 过滤器 | 至少能接收目标 ID，初学可先全接收 |

## 3. CAN 帧格式

### 3.1 四类帧

| 帧类型 | 用途 | 初学重点 |
| --- | --- | --- |
| 数据帧 Data Frame | 发送 0 到 8 字节数据 | 最常用 |
| 遥控帧 Remote Frame | 请求对方发送某个 ID 的数据 | 了解即可，现代工程较少用 |
| 错误帧 Error Frame | 节点发现错误后打断当前帧 | 排错时重要 |
| 过载帧 Overload Frame | 请求延迟下一帧 | 初学了解即可 |

经典 CAN 一帧最多 8 字节数据。CAN FD 才把单帧数据扩展到最多 64 字节。

### 3.2 标准数据帧

标准帧使用 11 位标识符，ID 范围是 `0x000` 到 `0x7FF`。

```text
SOF | 11位ID | RTR | IDE | r0 | DLC | Data | CRC | ACK | EOF | IFS
 1      11     1     1    1    4    0~8B   15+1  2    7    3
```

字段解释：

| 字段 | 含义 |
| --- | --- |
| SOF | 帧起始，显性 0 |
| ID | 标识符，决定消息含义和仲裁优先级 |
| RTR | 0 表示数据帧，1 表示遥控帧 |
| IDE | 0 表示标准帧 |
| DLC | 数据长度，经典 CAN 为 0 到 8 |
| Data | 有效数据 |
| CRC | 校验序列和 CRC 界定符 |
| ACK | 接收节点确认 |
| EOF | 帧结束，7 个隐性位 |
| IFS | 帧间隔 |

### 3.3 扩展数据帧

扩展帧使用 29 位标识符，ID 范围是 `0x00000000` 到 `0x1FFFFFFF`。

```text
SOF | 11位基础ID | SRR | IDE | 18位扩展ID | RTR | 控制段 | Data | CRC | ACK | EOF
```

扩展帧不是“比标准帧更高级”，只是 ID 空间更大。代价是帧更长，总线占用更多。

简单选型：

- 节点少、消息少：优先标准帧。
- 需要兼容 J1939、复杂网络、更多字段编码：使用扩展帧。

### 3.4 数据帧和遥控帧

数据帧：我直接发数据。

```text
ID = 0x123, RTR = 0, DLC = 8, Data = 11 22 33 44 55 66 77 88
```

遥控帧：我请求某个 ID 的数据。

```text
节点 A 发送：ID = 0x123, RTR = 1, DLC = 8
节点 B 响应：ID = 0x123, RTR = 0, DLC = 8, Data = ...
```

工程上更常见的做法是“周期上报”或“命令请求 + 数据响应”，遥控帧用得不多。学习它的价值主要是帮助理解 RTR 位和帧格式。

### 3.5 ACK 的真实含义

发送节点在 ACK 槽发送隐性 1。只要有任意一个其他节点正确收到这一帧，它就会在 ACK 槽拉一个显性 0。

注意两点：

- ACK 表示“总线上至少有节点正确收到了”，不表示“应用层已经处理了”。
- 只有一个节点工作在 normal 模式且总线上没有其他接收节点时，发送方会因为没有 ACK 而报错；环回模式不会遇到这个问题。

## 4. 位同步和波特率

### 4.1 为什么需要位同步

CAN 是异步串行通信，没有单独时钟线。所有节点必须约定同一个波特率，并通过总线电平边沿不断微调自己的采样时刻。

一个 CAN 位时间由若干个时间量子 TQ 组成：

```text
一个 bit
| Sync_Seg |    BS1 / TimeSeg1    |  BS2 / TimeSeg2  |
|   1TQ    |        若干 TQ        |      若干 TQ     |
                              ^
                           采样点
```

概念：

| 名称 | 作用 |
| --- | --- |
| Sync_Seg | 边沿同步段，固定 1 TQ |
| BS1 | 采样点之前的缓冲段 |
| BS2 | 采样点之后的缓冲段 |
| SJW | 同步跳转宽度，允许一次重同步最多调整几个 TQ |
| Sample Point | 采样点，常见配置在 75% 到 87.5% 附近 |

### 4.2 STM32 bxCAN 波特率公式

STM32F1 的 bxCAN 时钟通常来自 APB1，也就是 `PCLK1`。

```text
CAN 波特率 = PCLK1 / Prescaler / (1 + BS1 + BS2)
```

示例：`PCLK1 = 36 MHz`，目标 `500 kbps`。

```text
Prescaler = 4
BS1 = 13 TQ
BS2 = 4 TQ

总 TQ = 1 + 13 + 4 = 18
波特率 = 36 MHz / 4 / 18 = 500 kHz
采样点 = (1 + 13) / 18 = 77.8%
```

这是一组很适合入门实验的配置。也可以用 `BS1=14, BS2=3` 得到 83.3% 采样点，具体取决于板子、线长、收发器和时钟误差。

### 4.3 常见波特率经验

| 波特率 | 实验/工程印象 | 备注 |
| --- | --- | --- |
| 1 Mbps | 短线高速 | 对线缆、终端、时钟更敏感 |
| 500 kbps | STM32 实验常用 | 车内和实验网络常见 |
| 250 kbps | 工业现场常用 | 距离更宽松 |
| 125 kbps | 更长距离 | 总线负载要控制 |

实际最大距离不仅由波特率决定，还和线缆、拓扑、支线、收发器、隔离、接地有关。

## 5. 仲裁机制

### 5.1 显性覆盖隐性

CAN 的仲裁发生在仲裁段。节点发送每一位时也读取总线：

- 自己发 0，读到 0：继续。
- 自己发 1，读到 1：继续。
- 自己发 1，读到 0：自己输了，停止发送，转为接收。
- 自己发 0，读到 1：这是异常，不是正常仲裁。

因为 0 是显性，所以 ID 数值越小，优先级越高。

### 5.2 仲裁例子

三个节点同时发送标准帧：

```text
节点 A: ID = 0x120 = 001 0010 0000
节点 B: ID = 0x100 = 001 0000 0000
节点 C: ID = 0x300 = 011 0000 0000
```

从最高位开始逐位比较：

```text
高位 -> 低位
A: 0 0 1 0 0 1 0 0 0 0 0
B: 0 0 1 0 0 0 0 0 0 0 0
C: 0 1 1 0 0 0 0 0 0 0 0
       ^
       C 发 1 但总线为 0，C 退出

A 和 B 继续比较，A 在后面某一位发 1，B 发 0，A 退出
B 获胜
```

仲裁不是冲突后重发的“碰撞检测”，而是边发边比较的“无破坏仲裁”。获胜者这帧不会被破坏，失败者等待总线空闲后再发。

### 5.3 ID 设计建议

ID 不应该随手乱写。它至少要表达优先级和消息类型。

一个简单实验分配：

| ID 范围 | 用途 |
| --- | --- |
| `0x000` 到 `0x0FF` | 紧急、安全、故障 |
| `0x100` 到 `0x1FF` | 周期控制量，如电机速度、电流 |
| `0x200` 到 `0x2FF` | 传感器数据 |
| `0x300` 到 `0x3FF` | 控制命令 |
| `0x700` 到 `0x7FF` | 心跳、调试、低优先级状态 |

实用原则：

- 高实时性消息用小 ID。
- 周期高的消息不要都放最高优先级。
- 一个 ID 对应一种固定格式的数据，不要今天表示速度，明天表示温度。
- 数据字节序、缩放系数、单位要写清楚。

## 6. 错误处理

### 6.1 五类协议错误

| 错误 | 触发条件 | 常见原因 |
| --- | --- | --- |
| 位错误 | 发送出去的位和回读总线不一致 | 干扰、总线短路、模式异常 |
| 填充错误 | 连续 5 个相同位后没有出现反相填充位 | 波特率不一致、采样点不合适 |
| CRC 错误 | 接收方算出的 CRC 与帧内 CRC 不一致 | 干扰、线缆质量差 |
| 格式错误 | 固定格式位置出现非法电平 | 波特率错误、总线被干扰 |
| ACK 错误 | 发送方在 ACK 槽没有读到显性位 | 没有其他正常节点、对方未上电、接线错误 |

### 6.2 位填充

从 SOF 到 CRC 序列这一段，发送方连续发送 5 个相同位后，会自动插入 1 个相反位。

```text
原始位流:  11111 1110
发送位流:  11111 0 1110
                ^
             插入填充位
```

作用：

- 给接收方提供足够边沿用于同步。
- 如果接收方看到 6 个连续相同位，就能判断帧出现问题。

### 6.3 错误计数器和状态

每个 CAN 控制器内部维护两个计数器：

- TEC：Transmit Error Counter，发送错误计数。
- REC：Receive Error Counter，接收错误计数。

状态大致如下：

```text
Error Active
  TEC < 128 且 REC < 128
  正常参与通信，发现错误可发送主动错误帧

Error Passive
  TEC >= 128 或 REC >= 128
  仍能通信，但错误影响被限制

Bus Off
  TEC > 255
  节点离线，不再参与总线
```

STM32 bxCAN 可以配置自动离线管理 `ABOM`。初学时建议开启，方便从 bus-off 中恢复；正式工程要结合系统安全策略决定是否自动恢复。

### 6.4 错误帧会发生什么

当节点发现错误，它会发错误标志打断当前帧，让所有节点都丢弃这一帧。随后发送方根据仲裁和错误状态重发。

这解释了一个常见现象：如果线接错或波特率错，示波器上可能看到总线一直有“异常波形”，但应用层完全收不到有效帧。

### 6.5 新手最常见的 8 个错误

1. 只接了一块板，normal 模式发送，没有其他节点 ACK。
2. 两块板波特率一样写了 `500k`，但 APB1 时钟配置不同，实际波特率不一样。
3. 使用了 PB8/PB9 但没有配置 CAN 重映射。
4. CAN_TX 和 CAN_RX 接反，或 TXD/RXD 接反。
5. CAN_H 和 CAN_L 接反。
6. 每个模块都焊了 120 欧，多个节点导致总线等效电阻太低。
7. 过滤器没有放行目标 ID，导致发送看似成功但应用层收不到。
8. 中断函数名和启动文件里的向量名不一致。

## 7. STM32 bxCAN 外设

### 7.1 bxCAN 内部结构

学习 STM32 CAN 时，可以把外设想成下面几块：

```text
应用程序
  |
  | 写发送邮箱 / 读接收 FIFO
  v
bxCAN
  |-- 3 个发送邮箱
  |-- 2 个接收 FIFO: FIFO0 / FIFO1
  |-- 标识符过滤器
  |-- 位时序和错误管理
  v
CAN_TX / CAN_RX
  v
CAN 收发器
  v
CANH / CANL 总线
```

发送邮箱：最多可以同时挂起 3 帧等待发送。

接收 FIFO：过滤器匹配后的帧进入 FIFO0 或 FIFO1，程序轮询或中断读取。

过滤器：硬件先筛选 ID，减少 CPU 处理压力。

### 7.2 bxCAN 工作模式

| 模式 | 作用 | 适用场景 |
| --- | --- | --- |
| Normal | 正常收发，参与 ACK 和仲裁 | 多机通信 |
| Loopback | 内部环回，不真正上总线 | 单板自测 |
| Silent | 只听不说，不 ACK | 总线监听 |
| Silent Loopback | 静默 + 环回 | 特殊调试 |

课程里通常先做 loopback，因为不需要收发器、不需要第二块板、不需要 ACK。

### 7.3 初始化顺序

典型步骤：

1. 开启 GPIO 和 CAN 时钟。
2. 配置 CAN_TX 为复用推挽输出，CAN_RX 为上拉输入或浮空输入。
3. 如果用 PB8/PB9，配置 CAN1 重映射。
4. 配置 CAN 工作模式、自动重传、自动离线管理、接收 FIFO 锁定策略等。
5. 配置位时序：SJW、BS1、BS2、Prescaler。
6. 配置过滤器。
7. 如果使用中断，配置 CAN 中断和 NVIC。
8. 发送或接收数据。

### 7.4 常用 GPIO

STM32F103 常见映射：

| 引脚组 | CAN_RX | CAN_TX | 说明 |
| --- | --- | --- | --- |
| 默认 | PA11 | PA12 | 最常见 |
| 重映射 1 | PB8 | PB9 | 需要 AFIO remap |
| 重映射 2 | PD0 | PD1 | 具体看芯片封装 |

示意代码：

```c
/* PA11 = CAN_RX, PA12 = CAN_TX */
RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
RCC_APB1PeriphClockCmd(RCC_APB1Periph_CAN1, ENABLE);

GPIO_InitTypeDef gpio;

gpio.GPIO_Pin = GPIO_Pin_12;
gpio.GPIO_Mode = GPIO_Mode_AF_PP;
gpio.GPIO_Speed = GPIO_Speed_50MHz;
GPIO_Init(GPIOA, &gpio);

gpio.GPIO_Pin = GPIO_Pin_11;
gpio.GPIO_Mode = GPIO_Mode_IPU;
GPIO_Init(GPIOA, &gpio);
```

如果用 PB8/PB9：

```c
RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO, ENABLE);
GPIO_PinRemapConfig(GPIO_Remap1_CAN1, ENABLE);
```

### 7.5 CAN 初始化示例

下面是 36 MHz PCLK1、500 kbps、普通模式的标准库风格配置：

```c
void CAN1_Config_Normal_500K(void)
{
    CAN_InitTypeDef can;

    CAN_DeInit(CAN1);
    CAN_StructInit(&can);

    can.CAN_TTCM = DISABLE;             /* 时间触发通信，初学关闭 */
    can.CAN_ABOM = ENABLE;              /* 自动 bus-off 管理 */
    can.CAN_AWUM = DISABLE;             /* 自动唤醒，初学关闭 */
    can.CAN_NART = DISABLE;             /* DISABLE = 允许自动重传 */
    can.CAN_RFLM = DISABLE;             /* FIFO 溢出时覆盖旧消息 */
    can.CAN_TXFP = DISABLE;             /* 发送优先级由 ID 决定 */

    can.CAN_Mode = CAN_Mode_Normal;
    can.CAN_SJW = CAN_SJW_1tq;
    can.CAN_BS1 = CAN_BS1_13tq;
    can.CAN_BS2 = CAN_BS2_4tq;
    can.CAN_Prescaler = 4;              /* 36MHz / 4 / 18 = 500k */

    CAN_Init(CAN1, &can);
}
```

环回测试只需要改模式：

```c
can.CAN_Mode = CAN_Mode_LoopBack;
```

## 8. 发送、接收和过滤器

### 8.1 发送标准数据帧

```c
uint8_t CAN1_Send_StdData(uint16_t std_id, const uint8_t data[8], uint8_t len)
{
    CanTxMsg tx;
    uint8_t mailbox;
    uint32_t timeout = 0xFFFF;

    tx.StdId = std_id & 0x7FF;
    tx.ExtId = 0;
    tx.IDE = CAN_Id_Standard;
    tx.RTR = CAN_RTR_Data;
    tx.DLC = len <= 8 ? len : 8;

    for (uint8_t i = 0; i < tx.DLC; i++) {
        tx.Data[i] = data[i];
    }

    mailbox = CAN_Transmit(CAN1, &tx);

    while (CAN_TransmitStatus(CAN1, mailbox) != CAN_TxStatus_Ok) {
        if (timeout-- == 0) {
            return 0;
        }
    }

    return 1;
}
```

初学阶段可以阻塞等待发送完成；正式工程要避免长时间卡死，建议用超时、状态机或发送队列。

### 8.2 轮询接收

```c
uint8_t CAN1_PollReceive(CanRxMsg *rx)
{
    if (CAN_MessagePending(CAN1, CAN_FIFO0) == 0) {
        return 0;
    }

    CAN_Receive(CAN1, CAN_FIFO0, rx);
    return 1;
}
```

处理时区分标准帧、扩展帧、数据帧、遥控帧：

```c
void CAN1_HandleMessage(const CanRxMsg *rx)
{
    if (rx->IDE == CAN_Id_Standard && rx->RTR == CAN_RTR_Data) {
        switch (rx->StdId) {
        case 0x100:
            /* 解析 0x100 数据 */
            break;
        case 0x200:
            /* 解析 0x200 数据 */
            break;
        default:
            break;
        }
    }
}
```

### 8.3 过滤器：先全接收

刚开始调通时，过滤器建议设置成“全接收”，先排除过滤器问题。

```c
void CAN1_Filter_AcceptAll(void)
{
    CAN_FilterInitTypeDef filter;

    filter.CAN_FilterNumber = 0;
    filter.CAN_FilterMode = CAN_FilterMode_IdMask;
    filter.CAN_FilterScale = CAN_FilterScale_32bit;
    filter.CAN_FilterIdHigh = 0x0000;
    filter.CAN_FilterIdLow = 0x0000;
    filter.CAN_FilterMaskIdHigh = 0x0000;
    filter.CAN_FilterMaskIdLow = 0x0000;
    filter.CAN_FilterFIFOAssignment = CAN_Filter_FIFO0;
    filter.CAN_FilterActivation = ENABLE;

    CAN_FilterInit(&filter);
}
```

掩码模式的本质：

```text
(收到的 ID & Mask) == (FilterID & Mask)  ->  通过
```

Mask 某一位为 1，表示这一位必须比较；Mask 为 0，表示这一位不关心。

### 8.4 过滤单个标准 ID

只接收标准 ID `0x123`：

```c
void CAN1_Filter_StdId_0x123(void)
{
    CAN_FilterInitTypeDef filter;

    filter.CAN_FilterNumber = 0;
    filter.CAN_FilterMode = CAN_FilterMode_IdMask;
    filter.CAN_FilterScale = CAN_FilterScale_32bit;

    filter.CAN_FilterIdHigh = (0x123 << 5);
    filter.CAN_FilterIdLow = 0x0000;
    filter.CAN_FilterMaskIdHigh = (0x7FF << 5);
    filter.CAN_FilterMaskIdLow = 0x0000;

    filter.CAN_FilterFIFOAssignment = CAN_Filter_FIFO0;
    filter.CAN_FilterActivation = ENABLE;

    CAN_FilterInit(&filter);
}
```

为什么左移 5 位：bxCAN 过滤寄存器的标准 ID 放在高位区域，标准库例程通常把 11 位标准 ID 左移 5 位放入 `FilterIdHigh`。

### 8.5 接收中断

开启 FIFO0 消息挂起中断：

```c
void CAN1_RX0_IT_Config(void)
{
    NVIC_InitTypeDef nvic;

    CAN_ITConfig(CAN1, CAN_IT_FMP0, ENABLE);

    nvic.NVIC_IRQChannel = USB_LP_CAN1_RX0_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 1;
    nvic.NVIC_IRQChannelSubPriority = 1;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);
}
```

STM32F103 的 CAN1 RX0 中断函数名通常是：

```c
void USB_LP_CAN1_RX0_IRQHandler(void)
{
    CanRxMsg rx;

    if (CAN_GetITStatus(CAN1, CAN_IT_FMP0) != RESET) {
        CAN_Receive(CAN1, CAN_FIFO0, &rx);
        CAN1_HandleMessage(&rx);
    }
}
```

如果中断不进，优先检查：

- 启动文件里的中断函数名是否一致。
- NVIC 通道是否写对。
- CAN_IT_FMP0 是否开启。
- 过滤器是否把帧分配到了 FIFO0。
- 是否真的有消息进入 FIFO。

## 9. 三个典型实验

### 9.1 实验一：单板环回测试

目的：证明 CAN 外设配置、发送结构体、接收读取流程是通的。

硬件：

- 只需要 STM32。
- 不需要 CAN 收发器。
- 不需要终端电阻。

配置：

- `CAN_Mode_LoopBack`
- 500 kbps 位时序
- 过滤器全接收

流程：

```text
main()
  初始化串口/OLED
  初始化 CAN loopback
  过滤器全接收
  每 500 ms 发送 ID=0x100 的 8 字节数据
  轮询或中断接收
  打印接收到的 ID 和 Data
```

判断标准：

- 能收到自己发送的帧。
- ID、DLC、Data 都一致。
- 没有进入错误状态。

如果环回都失败，先不要接总线，优先检查 CAN 时钟、GPIO、初始化顺序、过滤器。

### 9.2 实验二：两个或三个设备互相通信

硬件：

```text
节点 A      节点 B      节点 C
CANH  ===== CANH  ===== CANH
CANL  ===== CANL  ===== CANL
GND   ----- GND   ----- GND

总线两端各 120Ω
```

配置：

- 全部 normal 模式。
- 全部相同波特率。
- 全部过滤器先全接收。

推荐测试数据：

| 节点 | 发送 ID | 周期 | 数据 |
| --- | --- | --- | --- |
| A | `0x101` | 500 ms | 计数器 |
| B | `0x102` | 700 ms | 按键状态 |
| C | `0x103` | 1000 ms | 模拟传感器值 |

观察点：

- 每个节点都能收到另外两个节点的数据。
- 总线上同时发送时，小 ID 优先完成。
- 拔掉一个节点，其他节点仍能通信。

### 9.3 实验三：标准帧、扩展帧、遥控帧、过滤器

建议按这个顺序做：

1. 发送标准数据帧 `0x123`，全接收。
2. 修改过滤器，只接收 `0x123`，再发送 `0x124` 观察收不到。
3. 发送扩展数据帧，如 `0x18FF50E5`，确认 IDE 判断。
4. 发送遥控帧，观察 RTR 位和 DLC。
5. 把标准帧和扩展帧分配到不同 FIFO，理解 FIFO0/FIFO1。

扩展帧发送结构体：

```c
tx.StdId = 0;
tx.ExtId = 0x18FF50E5;
tx.IDE = CAN_Id_Extended;
tx.RTR = CAN_RTR_Data;
tx.DLC = 8;
```

遥控帧：

```c
tx.StdId = 0x123;
tx.IDE = CAN_Id_Standard;
tx.RTR = CAN_RTR_Remote;
tx.DLC = 8;
```

遥控帧没有 Data 字段。DLC 表示请求的数据长度。

## 10. 数据传输策略

CAN 的单帧数据很短，应用层设计比“能发出去”更重要。

### 10.1 周期型数据

适合传感器、状态量、控制反馈。

```text
ID 0x201: 电机状态，每 10 ms
Byte0-1: 速度，int16，单位 rpm
Byte2-3: 电流，int16，单位 0.01 A
Byte4:   温度，uint8，单位 摄氏度
Byte5:   故障码
Byte6-7: 保留
```

优点：接收方不需要请求，超时即可判断掉线。

### 10.2 事件型数据

适合按键、故障、状态变化。

```text
ID 0x080: 急停状态变化
Byte0: 0=释放，1=按下
Byte1: 事件序号
```

事件型消息如果很重要，建议带序号，并在上层做确认或周期重复。

### 10.3 命令响应

适合参数读取、模式切换。

```text
主控 -> 电机: ID 0x301
Byte0: 命令字，0x01=设置目标速度
Byte1-2: 目标速度

电机 -> 主控: ID 0x381
Byte0: 命令字
Byte1: 结果，0=成功，非0=错误码
```

注意：CAN 的 ACK 只代表底层收到，不代表命令执行成功。命令执行结果要靠应用层响应帧表达。

### 10.4 超过 8 字节怎么办

经典 CAN 一帧最多 8 字节。如果数据超过 8 字节，有几种做法：

- 拆包：加包序号、总长度、校验。
- 使用现成高层协议：如 ISO-TP、CANopen、J1939。
- 如果硬件支持，使用 CAN FD。

简单拆包示例：

```text
ID 0x500
Byte0: 包类型，0=首包，1=连续包，2=尾包
Byte1: 包序号
Byte2: 总长度或本包长度
Byte3-7: 数据
```

拆包必须考虑丢包、重复包、超时、重传，不要只把数据切开就算完。

## 11. 调试清单

### 11.1 发送失败

按顺序查：

1. 是否在 loopback 中能收发。
2. normal 模式下是否有第二个节点 ACK。
3. CANH/CANL 是否接反。
4. 终端电阻是否正确。
5. 两端实际波特率是否一致。
6. GPIO 是否配置成 CAN 功能，重映射是否开启。
7. 收发器供电是否正确，待机脚是否拉到了工作状态。
8. TEC 是否上升，是否 bus-off。

### 11.2 能发但收不到

按顺序查：

1. 过滤器先改成全接收。
2. 确认帧进 FIFO0 还是 FIFO1。
3. 轮询接收时是否读错 FIFO。
4. 中断函数名是否正确。
5. IDE/RTR 判断是否把帧过滤掉了。
6. 是否只看标准 ID，但对方发的是扩展帧。

### 11.3 偶发丢帧

常见原因：

- 总线负载过高。
- 接收 FIFO 没及时读，溢出。
- 中断里处理太久。
- 线太长、支线太长、终端不对。
- 采样点不合适或时钟误差大。

优化方法：

- 中断里只搬运数据，解析放主循环。
- 给高频消息分配合理 ID 和周期。
- 用 FIFO0/FIFO1 分流不同优先级。
- 检查总线负载，避免长期超过 50% 到 70%。

## 12. 记忆卡片

### 12.1 必背概念

| 问题 | 答案 |
| --- | --- |
| CAN 空闲是什么电平？ | 隐性 1 |
| 显性是 0 还是 1？ | 0 |
| ID 越小优先级越高吗？ | 是，因为 0 能覆盖 1 |
| 标准帧 ID 几位？ | 11 位 |
| 扩展帧 ID 几位？ | 29 位 |
| 经典 CAN 一帧最多几字节？ | 8 字节 |
| 总线两端终端电阻多少？ | 两端各 120 欧 |
| 两个 120 欧并联后测得多少？ | 约 60 欧 |
| 单节点 normal 发送为什么失败？ | 没有其他节点 ACK |
| bxCAN 有几个发送邮箱？ | 3 个 |

### 12.2 波特率计算卡片

```text
波特率 = PCLK1 / Prescaler / (1 + BS1 + BS2)

PCLK1 = 36 MHz
Prescaler = 4
BS1 = 13
BS2 = 4

=> 36 MHz / 4 / 18 = 500 kbps
```

### 12.3 过滤器卡片

```text
掩码模式:
(RxID & Mask) == (FilterID & Mask)

Mask = 0x000 -> 全部不关心 -> 全接收
Mask = 0x7FF -> 11 位都比较 -> 精确匹配标准 ID
```

## 13. 自测题

1. 为什么 CAN 的显性位设计成逻辑 0？
2. 两个节点同时发送 ID `0x100` 和 `0x080`，谁赢？为什么？
3. 一块 STM32 在 normal 模式下单独发送，为什么可能一直发送失败？
4. 标准数据帧里 RTR 和 IDE 分别表示什么？
5. 为什么 CAN 需要位填充？
6. bxCAN 的 `CAN_NART = DISABLE` 表示允许还是禁止自动重传？
7. 过滤器全接收时，Mask 应该设置为全 0 还是全 1？
8. 为什么 ACK 不等于应用层命令执行成功？
9. 如果 PB8/PB9 做 CAN，引脚配置比 PA11/PA12 多哪一步？
10. 经典 CAN 超过 8 字节的数据应该怎么传？

参考答案：

1. 因为 0 是显性，能覆盖隐性 1，方便硬件仲裁。
2. `0x080` 赢，ID 数值小，优先级高。
3. 没有其他正常接收节点在 ACK 槽应答。
4. RTR 区分数据帧/遥控帧，IDE 区分标准帧/扩展帧。
5. 提供同步边沿，也能作为错误检测手段。
6. 允许自动重传；NART 是 No Automatic Retransmission。
7. 全 0。
8. ACK 只说明底层帧被节点正确接收，不说明业务处理成功。
9. 需要开启 AFIO 时钟并配置 CAN1 remap。
10. 拆包、使用 ISO-TP/CANopen/J1939，或换 CAN FD。

## 14. 推荐复习路径

第一轮：只看概念。

- 第 1 章：知道 CAN 的通信模型。
- 第 2 章：知道硬件怎么接。
- 第 3 章：能说出标准帧主要字段。
- 第 5 章：能解释 ID 小优先级高。

第二轮：配合代码。

- 第 4 章：会算 500 kbps。
- 第 7 章：会初始化 bxCAN。
- 第 8 章：会发送、接收、全接收过滤器。
- 第 9 章：做 loopback 和两板互发。

第三轮：做工程化。

- 第 6 章：会根据错误状态排查。
- 第 10 章：会设计 ID、周期、数据格式。
- 第 11 章：用清单定位问题。

## 15. 资料来源

- [江协科技：CAN 总线入门教程](https://www.jiangxiekeji.com/tutorial/can.html)
- [江协科技：资料下载页](https://www.jiangxiekeji.com/download.html)  
  CAN 教程资料：百度网盘提取码 `ekbk`，压缩包解压密码 `can`。
- [Bilibili：CAN 总线入门教程-全面细致 面包板教学 多机通信](https://www.bilibili.com/list/383400717?bvid=BV1vu4m1F7Gt&oid=1303451568)
- [Bosch：CAN FD Protocol](https://www.bosch-semiconductors.com/products/ip-modules/can-protocols/can-fd/)
- [Bosch：M_CAN Protocol Controller IP](https://www.bosch-semiconductors.com/products/ip-modules/can-ip-modules/m-can/)
- [TI：SN65HVD230 3.3 V CAN Transceiver](https://www.ti.com/product/SN65HVD230)
- [TI：What Do CAN Bus Signals Look like?](https://www.ti.com/document-viewer/lit/html/SSZTCN3)
- [ST：STM32F10x Standard Peripheral Library](https://www.st.com/en/embedded-software/stsw-stm32054.html)

## 16. 和项目原有文档的关系

项目根目录的 `CAN_Communication_Guide.md` 更像 CAN 百科：包含 CAN FD、CANopen、J1939、SocketCAN、Python、Arduino、调试工具等内容。

本文更像课程复盘：优先解决“我刚学完课程，如何从硬件接线、协议帧、仲裁错误，到 STM32 bxCAN 实验完整串起来”的问题。

建议：

- 入门和复盘：先看本文。
- 想扩展到 CAN FD、CANopen、J1939、Linux SocketCAN：再看 `CAN_Communication_Guide.md`。
