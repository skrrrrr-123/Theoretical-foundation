# 网络抓包分析：tcpdump 与 Wireshark

> **本文定位**：承接 `09_体系结构与调试/调试实战_用户态与内核态.md`。那篇已经讲透了 strace——但 strace 的视野止步于系统调用边界：`send()` 返回成功只说明数据进了内核发送缓冲区，**对端收没收到、中间重传了几次、是谁先断的连接，strace 一概不知道**。本文补上最后一块拼图：直接看 wire 上的字节。
>
> 练手对象就用你已经写过的两个东西：`06_Linux系统编程/epoll并发服务器与TCP分帧.md` 里的 echo_heartbeat_server（18888 端口，长度前缀分帧），以及 `04_通信协议/RS485_ModbusRTU_MQTT.md` 里的 mosquitto/MQTT 客户端。那两篇反复强调的"TCP 是字节流没有消息边界""MQTT keepalive 要短于 NAT 超时"，本文全部用抓包实锤。
>
> 阅读前提：写过 epoll 服务器、懂三次握手四次挥手的教科书版本、会交叉编译、在 Windows + WSL2 环境开发，目标部署到 aarch64 板子。

---

## 目录

1. [为什么抓包：抓包点在协议栈的哪一层](#一为什么抓包抓包点在协议栈的哪一层)
2. [tcpdump 实用教学](#二tcpdump-实用教学)
3. [Wireshark 核心技能](#三wireshark-核心技能)
4. [TCP 观察实战：把协议课本对到真实字节](#四tcp-观察实战把协议课本对到真实字节)
5. [实战 1：抓自己的 epoll 服务器——"粘包"在 wire 上的真相](#五实战-1抓自己的-epoll-服务器粘包在-wire-上的真相)
6. [实战 2：MQTT 明文与 TLS 抓包](#六实战-2mqtt-明文与-tls-抓包)
7. [实战 3：网络故障诊断决策树【面试高频】](#七实战-3网络故障诊断决策树面试高频)
8. [配套工具：ss、conntrack 与 WSL2 注意事项](#八配套工具ssconntrack-与-wsl2-注意事项)
9. [自测题](#九自测题)
10. [自测题参考答案](#十自测题参考答案)

---

## 一、为什么抓包：抓包点在协议栈的哪一层

### 1.1 strace 看不到的东西

回忆 strace 的原理：ptrace 在**系统调用边界**拦截。所以它能告诉你 `send(fd, buf, 100, 0) = 100`，但这个"成功"的真实含义只是：**100 字节拷进了内核发送缓冲区**。之后发生的一切——TCP 分段、Nagle 攒批、重传、对端 ACK、拥塞窗口收缩——全部在内核协议栈里，应用层和 strace 都看不见。

三个只有抓包能回答的问题：

- `send` 成功了，对端却说没收到——数据到底发出去没有？发了几次？
- 客户端说"连不上"——SYN 到底出没出网卡？对端回了什么？
- 连接莫名断了——是谁先发的 FIN？还是 RST？还是根本没有挥手（沉默死亡）？

### 1.2 抓包点位置【面试高频】

tcpdump/Wireshark（Linux 上）都基于 **AF_PACKET** 套接字，内核在**网络设备层**（L2）给它们开了一个旁路观察点（tap）。这个位置决定了几条重要性质：

```
出方向（本机发包）:
  应用 send()
    ↓ 系统调用边界 ——— strace 的视野到此为止
  socket 发送缓冲区
    ↓ TCP/IP 协议栈（分段/Nagle/重传/拥塞控制,应用不可见）
  netfilter(iptables OUTPUT 链) ——— 这里被 DROP 的包 tcpdump 看不到
    ↓
  ★ AF_PACKET tap ——— tcpdump 出方向观察点
    ↓
  qdisc 排队 → 网卡驱动 → 硬件

入方向（本机收包）:
  网卡 → 驱动
    ↓
  ★ AF_PACKET tap ——— tcpdump 入方向观察点（在 netfilter 之前！）
    ↓
  netfilter(iptables INPUT 链) ——— 这里被 DROP 的包 tcpdump 已经看到了
    ↓
  TCP 协议栈 → socket 接收缓冲区 → 应用 recv()
```

由此推出两条排障金律：

1. **入方向：tcpdump 在 iptables 之前**。如果 tcpdump 看到了对端发来的 SYN，但本机没有回 SYN-ACK、应用也没收到连接——头号嫌疑人是**本机防火墙 DROP 了它**。这是"防火墙问题 vs 应用问题"的分界实验。
2. **出方向：tcpdump 在 iptables 之后**。本机 OUTPUT 链丢掉的包，tcpdump 抓不到——tcpdump 里没有 ≠ 应用没发。

其他要点：

- 抓包需要 `CAP_NET_RAW` 能力，普通用户直接 `sudo tcpdump`；
- 回环流量（`-i lo`）同样能抓——调自己的服务器最常用；
- **checksum offload 假象**：现代网卡由硬件算校验和，而 tap 点在硬件之前，所以抓本机发出的包常显示 `cksum incorrect`——这不是错误，是包还没经过网卡；
- **GRO/GSO 假象**：内核为省 CPU 会把多个段合并/延迟拆分，抓到的"一个包"可能长达 64KB，远超 MTU——它不代表 wire 上真实的段边界（第五章实战会再遇到）。

### 1.3 抓包位置的选择

| 抓在哪 | 能看到什么 | 适用场景 |
|--------|-----------|---------|
| 服务端本机（板子） | 到达/发出板子的包 | 板端服务问题，最常用 |
| 客户端本机（PC/WSL2） | 到达/发出 PC 的包 | 客户端问题 |
| **两端同时抓** | 对比可精确定位丢包发生在哪一段 | "夹逼定位法"，网络路径问题必用 |
| 交换机端口镜像/旁路 | 第三方视角 | 两端都不方便动时 |

**夹逼定位法**是抓包排障的核心思想：客户端抓到 SYN 发出、服务端抓不到 SYN 到达 → 丢在中间网络；服务端抓到 SYN 也回了 SYN-ACK、客户端收不到 → 回程被丢。一次对比实验就把"网络问题"从一整条路径缩小到一半。

---

## 二、tcpdump 实用教学

### 2.1 最小可用命令与常用参数

```bash
# 最常用的一条：指定网卡、不做名字解析、过滤端口
sudo tcpdump -i eth0 -n port 18888

# 参数速查（按使用频率排序）
# -i eth0     指定网卡；-i any 抓所有网卡（用 Linux cooked 伪链路层头）
# -n          不把 IP 反解析成域名（-nn 连端口号也不解析成服务名）
#             ★必带：反向 DNS 查询又慢又会产生额外流量污染现场
# -w x.pcap   原始包写入文件（不解析不打印,开销最小）,供 Wireshark 分析
# -r x.pcap   读回文件重新过滤/显示
# -s 0        snaplen=完整抓取每个包（现代版本默认 262144 已够大）
# -c 100      抓够 100 个包自动退出
# -X          同时打印 hex + ASCII（看应用层载荷）
# -A          只打印 ASCII（看 HTTP/MQTT 明文最直观）
# -e          打印链路层头（MAC 地址,排查 ARP/交换机问题时用）
# -v/-vv      更详细（TTL、IP id、校验和、完整 TCP 选项）
# -U          配合 -w：每个包立刻刷盘（实时管道给 Wireshark 时必带）
# -D          列出所有可抓的接口
# -tttt       打印完整日期时间戳（默认只有时分秒）
```

先学会**读懂 tcpdump 的一行输出**——这行格式的每个字段都会在第四章反复用到：

```
21:05:32.123503 IP 192.168.1.50.51234 > 192.168.1.100.18888: Flags [P.], seq 1:8, ack 1, win 512, options [nop,nop,TS val 111 ecr 222], length 7
└──时间戳──┘    └────源IP.源端口────┘ └────目的IP.目的端口───┘ └─标志─┘ └─序号范围┘ └确认号┘ └窗口┘ └────TCP选项────────────┘ └载荷长度┘
```

`Flags` 的记号表（背下来，读包速度差十倍）：

| 记号 | 含义 | 说明 |
|------|------|------|
| `[S]` | SYN | 发起连接 |
| `[S.]` | SYN+ACK | `.` 表示 ACK 置位 |
| `[.]` | 纯 ACK | 最常见的包 |
| `[P.]` | PSH+ACK | 带数据且要求尽快交付应用 |
| `[F.]` | FIN+ACK | 关闭写方向 |
| `[R]` / `[R.]` | RST / RST+ACK | 复位，异常断开 |

注意：**tcpdump 默认显示相对序号**——握手之后 seq/ack 都从 1 开始计，`seq 1:8` 表示本段携带相对序号 1~7 共 7 字节（左闭右开）。加 `-S` 才显示绝对序号。

### 2.2 BPF 过滤器语法【面试高频】

tcpdump 的过滤表达式会被编译成 **BPF（Berkeley Packet Filter）字节码，加载进内核，在 tap 点就地执行**——不匹配的包根本不会拷贝到用户态。这是它能在繁忙的板子上低开销抓包的根本原因（也是面试聊 eBPF 的天然引子：cBPF 过滤包，eBPF 把"内核里跑受限用户程序"泛化到了跟踪、网络、安全所有领域）。

三类原语 + 逻辑组合：

```bash
# ---- 类型原语: host / net / port / portrange ----
sudo tcpdump -i eth0 -n host 192.168.1.100          # 源或目的是这个 IP
sudo tcpdump -i eth0 -n net 192.168.1.0/24          # 整个网段
sudo tcpdump -i eth0 -n port 1883                   # 源或目的端口
sudo tcpdump -i eth0 -n portrange 8000-8100

# ---- 方向原语: src / dst ----
sudo tcpdump -i eth0 -n src host 192.168.1.50       # 只要它发出的
sudo tcpdump -i eth0 -n dst port 18888              # 只要发往 18888 的

# ---- 协议原语: tcp / udp / icmp / arp ----
sudo tcpdump -i eth0 -n icmp                        # ping 不通时先抓这个
sudo tcpdump -i eth0 -n arp                         # "同网段却不通"先怀疑 ARP

# ---- 逻辑组合: and / or / not（也可写 && || !）----
sudo tcpdump -i eth0 -n 'tcp and host 192.168.1.100 and not port 22'
#                                                   ↑ ssh 登录板子抓包时必须
#                                                     排除 22,否则抓包输出经 ssh
#                                                     发送→又被抓到→无限自激
sudo tcpdump -i eth0 -n 'port 1883 or port 8883'    # 明文和 TLS 的 MQTT 都要

# 复杂表达式用单引号包起来,防止 shell 吃掉括号和感叹号
sudo tcpdump -i eth0 -n 'src net 192.168.1.0/24 and (dst port 80 or dst port 443)'
```

**按 TCP 标志位过滤**——BPF 允许直接索引包内字节，`tcp[13]` 是 TCP 头第 13 字节（偏移从 0 起），即标志位字节；新版 tcpdump 提供 `tcp[tcpflags]` 别名和 `tcp-syn` 等常量：

```
TCP 第 13 字节的位布局:
  bit7  bit6  bit5  bit4  bit3  bit2  bit1  bit0
  CWR   ECE   URG   ACK   PSH   RST   SYN   FIN
                    (16)  (8)   (4)   (2)   (1)
```

```bash
# 只抓 SYN(不含 SYN-ACK): 标志字节恰好等于 SYN
sudo tcpdump -i eth0 -n 'tcp[tcpflags] == tcp-syn'

# 抓所有握手包(SYN 或 SYN-ACK): SYN 位置位即可
sudo tcpdump -i eth0 -n 'tcp[tcpflags] & tcp-syn != 0'

# 抓连接建立与拆除(SYN/FIN/RST),排除海量数据包——观察连接生命周期神器
sudo tcpdump -i eth0 -n 'tcp[tcpflags] & (tcp-syn|tcp-fin|tcp-rst) != 0'

# 只抓 RST: 谁在复位连接?
sudo tcpdump -i eth0 -n 'tcp[tcpflags] & tcp-rst != 0'

# 老式写法(等价,面试可能拿这个考你): 13 字节与 0x02 相与
sudo tcpdump -i eth0 -n 'tcp[13] & 2 != 0'
```

### 2.3 板子抓包 → PC 分析的标准工作流

板子上通常只有 BusyBox 或精简版 tcpdump，没有图形界面，标准流程是**板端抓、PC 端看**：

```bash
# ===== 板端(串口或 ssh 登录) =====
# 1. 确认板子有 tcpdump(buildroot: BR2_PACKAGE_TCPDUMP; yocto: 加 tcpdump 到 IMAGE_INSTALL)
which tcpdump

# 2. 抓包写文件。注意三点:
#    ① 写到 /tmp(内存盘)或大分区,别写 flash 根目录——写爆只读分区或磨损 flash
#    ② 一定带过滤器,板子 CPU 弱,全量抓会丢包
#    ③ 用 -c 或 Ctrl-C 控制时长
tcpdump -i eth0 -n -s 0 -w /tmp/mqtt.pcap 'port 1883 and host 192.168.1.10'
# ^C 停止时注意末尾统计:
# 1024 packets captured
# 1030 packets received by filter
# 0 packets dropped by kernel        ← 这行必须看!非 0 说明抓丢了,分析结论不可信

# ===== PC 端(WSL2 里执行) =====
scp root@192.168.1.100:/tmp/mqtt.pcap .
# WSL2 的文件 Windows 侧 Wireshark 直接开: \\wsl$\Ubuntu\home\you\mqtt.pcap
# 或者拷到 Windows 目录再双击
cp mqtt.pcap /mnt/c/Users/you/Desktop/
```

**进阶：ssh 管道实时抓包**——不落盘，板端 tcpdump 的原始输出直接流进 PC 的 Wireshark 实时显示：

```bash
# Windows 侧 PowerShell(装了 Wireshark 后 wireshark.exe 在 PATH 里):
# -U 逐包刷新, -w - 写到 stdout; Wireshark 的 -i - 从 stdin 读, -k 立即开始
ssh root@192.168.1.100 "tcpdump -i eth0 -n -U -s 0 -w - 'port 1883 and not port 22'" | wireshark -k -i -
```

这套管道的价值：改一行代码 → 板上重启服务 → PC 上实时看到协议行为变化，调协议时效率极高。切记过滤器里**排除 ssh 自己的 22 端口**，否则抓包数据经 ssh 传输又被抓到，正反馈把带宽吃满。

### 2.4 抓包对性能的影响与 snaplen 取舍

抓包不是免费的。每个匹配 BPF 的包都要：克隆 skb → 拷贝 snaplen 字节到环形缓冲 → 用户态 tcpdump 读走。开销来源排序与对策：

| 开销来源 | 对策 |
|---------|------|
| 不带过滤器全量抓 | **永远带 BPF 过滤器**（内核态过滤,不匹配的包近乎零开销） |
| 每包拷贝完整载荷 | 只关心协议行为时缩小 snaplen：`-s 96`（以太+IP+TCP 头+少量载荷） |
| 实时解析打印（-X/-v 更甚） | 用 `-w` 写原始文件,事后再看 |
| 反向 DNS 解析 | `-n` |
| 磁盘写满 | 环形文件：`-C 10 -W 5`（每 10MB 换一个文件,循环保留 5 个） |

**snaplen 取舍**：`-s 96` 能把每包拷贝量减一个数量级，适合长时间挂着等偶发问题；代价是 Wireshark 里看不到完整载荷（显示 "Packet size limited during capture"），Follow TCP Stream 拼不出完整数据。经验法则：**查协议行为（握手/重传/RST/窗口）用小 snaplen；查应用层内容（分帧/MQTT 字段）必须 `-s 0`**。

长时间蹲守偶发问题的完整姿势：

```bash
# 环形缓冲抓 MQTT:每文件 10MB,循环 5 个文件,问题复现后 Ctrl-C,
# 最近约 50MB 现场一定还在
tcpdump -i eth0 -n -s 0 -C 10 -W 5 -w /tmp/mqtt_ring.pcap 'port 1883'
# 生成 mqtt_ring.pcap0 ~ mqtt_ring.pcap4 循环覆盖
```

### 2.5 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 输出很慢、时有时无 | 没加 `-n`，每个包都在等反向 DNS | 永远 `-n` |
| ssh 登录板子抓包，屏幕疯狂刷屏带宽占满 | 抓到了 ssh 自己的流量，正反馈自激 | 过滤器加 `not port 22` |
| 退出时 `dropped by kernel` 非 0 | 流量太大/CPU 弱/解析太慢，环形缓冲溢出 | 加过滤器、缩 snaplen、`-w` 不解析、加 `-B` 调大缓冲 |
| Wireshark 打开提示包被截断 | snaplen 太小 | 需要载荷时 `-s 0` 重抓 |
| 抓到 >MTU 的"巨包" | GRO/GSO 合并，不是 wire 真实形态 | 知道即可；需精确段边界时 `ethtool -K eth0 gro off gso off tso off`（测完恢复） |
| 本机发的包显示 cksum incorrect | 校验和 offload 到网卡，tap 点在网卡前 | 正常现象，忽略（Wireshark 可关校验和验证） |
| 过滤表达式报错或行为怪异 | shell 吃了括号/感叹号 | 整个表达式用单引号包住 |
| `-i any` 抓的包 Wireshark 里链路层怪怪的 | any 用 Linux cooked(SLL) 伪头，无真实 MAC | 需要 L2 信息时指定具体网卡 |
| 明明有流量却什么都抓不到 | 抓错网卡；或流量走了 lo | `-D` 列接口；本机自连测试要 `-i lo` |

---

## 三、Wireshark 核心技能

tcpdump 负责"在现场把证据带回来"，Wireshark 负责"在实验室做鉴定"。你在 Windows 侧装好 Wireshark（自带 Npcap 驱动），分析 WSL2/板子抓回来的 pcap。

### 3.1 捕获过滤器 vs 显示过滤器【面试高频】

这是 Wireshark 新手第一大坑：**两套过滤器，语法完全不同，用途完全不同**。

| | 捕获过滤器 (Capture Filter) | 显示过滤器 (Display Filter) |
|---|---|---|
| 语法 | **BPF**（与 tcpdump 相同）：`port 1883` | Wireshark 专有：`tcp.port == 1883` |
| 作用时机 | 抓包时，内核态，不匹配的**永久丢弃** | 分析时，只是隐藏，随时改 |
| 能力 | 只能按包头字节过滤 | 能按**解析后的任意协议字段**过滤（`mqtt.topic`、`tcp.analysis.retransmission`） |
| 使用原则 | 尽量宽（现场只有一次） | 尽量精（可反复试） |

实战原则：**抓包时宁滥勿缺**（只按 host/port 粗筛，防止丢掉关键上下文包），**分析时用显示过滤器精确聚焦**。

常用显示过滤器速查（本文后面全部会用到）：

```
ip.addr == 192.168.1.100            # 任一方向含此 IP（注意 != 有陷阱,见坑表）
tcp.port == 18888                   # 端口
tcp.stream eq 3                     # 只看第 3 条 TCP 连接（流编号从 0 起）
tcp.flags.syn == 1 && tcp.flags.ack == 0     # 只看 SYN
tcp.flags.reset == 1                # 只看 RST
tcp.analysis.flags                  # 所有被 Wireshark 判定"有问题"的包(必学!)
tcp.analysis.retransmission         # 重传
tcp.analysis.fast_retransmission    # 快速重传
tcp.analysis.duplicate_ack          # 重复 ACK
tcp.analysis.zero_window            # 零窗口
tcp.analysis.out_of_order           # 乱序
tcp.len > 0                         # 只看带数据的段(滤掉纯 ACK)
mqtt                                # 所有 MQTT 报文
mqtt.msgtype == 3                   # 只看 PUBLISH
tls.handshake.type == 1             # TLS ClientHello
tls.handshake.extensions_server_name  # 含 SNI 的包
```

两个提效设置（Edit → Preferences → Protocols → TCP）：

- **Relative sequence numbers**：默认开着，序号从 1 计——和 tcpdump 默认行为一致；
- **Calculate conversation timestamps**：开启后每个包多一列"本流内相对时间"，看单连接时序极方便。

再加一个：View → Time Display Format → **Seconds Since Previous Displayed Packet**——包间隔一目了然，40ms 延迟 ACK、200ms RTO、1s SYN 重传这些"特征时间"直接跳出来（第四章全靠它认时序）。

### 3.2 Follow TCP Stream：把字节流拼回来

右键任意 TCP 包 → Follow → TCP Stream。Wireshark 把这条连接**双向的应用层字节流**按顺序拼好：一个方向红色、一个方向蓝色，去掉了所有 TCP 头、重传和乱序。

三个用法：

1. 看明文协议对话（MQTT/HTTP/自定义协议）最直观的方式；
2. 右下角 "Show data as" 切成 **Hex Dump**——验证二进制协议（比如你的长度前缀帧）逐字节对不对；
3. 弹窗同时把显示过滤器自动设成了 `tcp.stream eq N`——记住这个流号，后面所有分析都可以用它聚焦单条连接。

**关键认知**：Follow TCP Stream 展示的是**应用层视角的字节流**，它已经抹掉了段边界——这恰好证明了"TCP 没有消息边界"：流里根本不存在"这是第一次 send、那是第二次 send"的痕迹。想看段边界，回包列表看每个段的 `tcp.len`。

### 3.3 专家信息：一键体检

Analyze → **Expert Information**。Wireshark 在解析时给每个可疑现象打了标记，按严重程度分组：

| 级别 | 典型条目 | 含义 |
|------|---------|------|
| Error | Malformed Packet | 协议解析失败（截断/真的畸形） |
| Warning | Zero Window、Out-of-Order、Previous segment not captured | 传输异常 |
| Note | Retransmission、Duplicate ACK、Fast Retransmission、Window Update | 恢复类事件 |
| Chat | SYN、FIN、连接建立拆除 | 正常里程碑 |

拿到一个陌生 pcap 的标准动作：**先开专家信息扫一眼**——重传多不多、有没有零窗口、有没有 RST——30 秒对整体健康状况有数，再决定往哪深挖。点击任何条目直接跳到对应包。

配套的全局概览还有两个：Statistics → **Protocol Hierarchy**（流量的协议构成，发现"怎么混进来这么多重传/未知协议"）、Statistics → **Conversations**（按连接列流量排行，TCP 页签右键任一行可直接套用过滤器）。

### 3.4 IO Graph：把问题画在时间轴上

Statistics → **I/O Graph**。横轴时间、纵轴包数/字节数，可叠加多条曲线，每条曲线可绑定显示过滤器。经典配置——"吞吐 vs 重传"两线图：

```
曲线1: 过滤器留空,          Y 轴 Bits,    样式 Line   → 总吞吐
曲线2: tcp.analysis.retransmission, Y 轴 Packets, 样式 Bar → 重传
```

一眼看出："吞吐每次跌坑都伴随一簇重传"（网络丢包）还是"吞吐周期性归零但无重传"（应用层卡顿，比如对端 GC/写 flash 阻塞）。这两种病抓包曲线长得完全不同，但用户的描述都是"卡"。

### 3.5 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 捕获过滤器写 `tcp.port == 80` 报错 | 捕获过滤器只认 BPF 语法 | 捕获用 `port 80`，显示才用 `tcp.port == 80` |
| `ip.addr != 1.2.3.4` 没把该 IP 滤掉 | 包里有源和目的两个 IP 字段，"任一字段 ≠" 几乎恒真 | 用 `!(ip.addr == 1.2.3.4)` |
| 自定义端口的 MQTT 不解析 | 解析器按端口注册，非 1883 不认 | 右键包 → Decode As → 该端口 → MQTT |
| Follow Stream 内容缺一段 | 抓包时 snaplen 截断或真丢包 | 看专家信息 "Previous segment not captured"；重抓 `-s 0` |
| 打开几百 MB pcap 卡死 | 全量解析内存爆炸 | 先用 tcpdump/tshark 切小：`tcpdump -r big.pcap -w small.pcap 'host x'` |
| 每个包都标 Checksum error | 发送侧 offload 假象 | Preferences → TCP/IPv4 关闭 checksum validation |
| 重传统计里混着大量 "spurious" | GRO 合并或抓包点重复看到同一包 | 换抓包点/关 offload 再抓 |
| 时间列全是当天时刻不好算间隔 | 默认绝对时间 | Time Display Format → Seconds Since Previous Displayed Packet |

---

## 四、TCP 观察实战：把协议课本对到真实字节

> 本章是全文核心。教科书上的状态机图你早就背了，这里的任务是：**给你一段真实 tcpdump 输出，你能指认出每一个协议事件**。以下输出均来自 `-i lo -n port 18888`（第五章的 epoll 服务器）或等价场景，字段做了对齐美化。

### 4.1 三次握手长什么样

```
# 客户端 127.0.0.1.51234 连接服务器 127.0.0.1.18888
21:05:32.100000 IP 127.0.0.1.51234 > 127.0.0.1.18888: Flags [S],  seq 1122334455,
    win 65495, options [mss 65495,sackOK,TS val 100 ecr 0,nop,wscale 7], length 0
21:05:32.100031 IP 127.0.0.1.18888 > 127.0.0.1.51234: Flags [S.], seq 2998877665,
    ack 1122334456, win 65483, options [mss 65495,sackOK,TS val 100 ecr 100,nop,wscale 7], length 0
21:05:32.100047 IP 127.0.0.1.51234 > 127.0.0.1.18888: Flags [.],  ack 1, win 512, length 0
```

逐行解读：

- **第 1 行 `[S]`**：客户端 SYN，携带初始序号 ISN=1122334455（随机，防序号预测攻击）。`length 0` 但 **SYN 本身消耗一个序号**——这就是第 2 行 ack 是 1122334456（ISN+1）的原因【面试高频】。
- **选项字段是握手的精华**：`mss 65495`（回环 MTU 65536 减去 40 字节头；以太网上是 1460）、`sackOK`（支持选择性确认，重传分析要用）、`wscale 7`（窗口缩放因子 2^7——后续包里 `win 512` 实际是 512×128=65536 字节）【面试高频：为什么需要 wscale？16 位窗口字段最大 65535，长肥管道不够用】。**选项只在 SYN 里协商，抓包没抓到握手就永远不知道 wscale，Wireshark 的窗口计算会全错**——所以说"抓包要从连接建立前开始抓"。
- **第 2 行 `[S.]`**：服务器 SYN+ACK。注意此刻**应用还没 accept**——握手完全由内核完成，连接进全连接队列等 accept 取走（epoll 笔记 4.2 节的知识在抓包里得到印证：backlog 满时你会看到握手正常完成但应用毫无动静）。
- **第 3 行 `[.]`**：客户端 ACK。从这行起 tcpdump 切换成**相对序号**显示（`ack 1`），此后 `seq 1:8` 这种都是相对值。

### 4.2 序号与 ACK 的对应关系【面试高频】

一条 ECHO 请求/响应在抓包里：

```
21:05:35.200000 IP 127.0.0.1.51234 > 127.0.0.1.18888: Flags [P.], seq 1:8,  ack 1,  win 512, length 7
21:05:35.200080 IP 127.0.0.1.18888 > 127.0.0.1.51234: Flags [P.], seq 1:8,  ack 8,  win 512, length 7
21:05:35.200095 IP 127.0.0.1.51234 > 127.0.0.1.18888: Flags [.],  seq 8,    ack 8,  win 512, length 0
```

铁律只有一条：**ACK 号 = 我已连续收到的最后一个字节序号 + 1 = 我期待你发的下一个字节**。

- 第 1 行：客户端发相对序号 1~7 的 7 字节（一个 `[4B 长度][1B type][2B payload]` 的帧）；
- 第 2 行：服务器 `ack 8`——"1~7 我全收到了，下一个给我发 8"。同时捎带自己的 7 字节响应（捎带确认，piggyback）；
- 第 3 行：客户端确认服务器的响应。

推论（都是面试题）：

- 收到 `ack N` 意味着 **N-1 及之前所有字节**都确认了（累积确认）；
- 同一个 `ack N` 反复出现 = **重复 ACK** = 对端在喊"我还在等第 N 字节"——中间丢包了；
- SYN 和 FIN 各占一个序号，纯 ACK 不占——所以四次挥手里 FIN 的确认号也要 +1。

### 4.3 四次挥手长什么样

```
# 客户端先关闭(主动方)
21:06:01.000000 IP 127.0.0.1.51234 > 127.0.0.1.18888: Flags [F.], seq 8,  ack 8,  length 0
21:06:01.000021 IP 127.0.0.1.18888 > 127.0.0.1.51234: Flags [.],  ack 9,          length 0
21:06:01.000350 IP 127.0.0.1.18888 > 127.0.0.1.51234: Flags [F.], seq 8,  ack 9,  length 0
21:06:01.000362 IP 127.0.0.1.51234 > 127.0.0.1.18888: Flags [.],  ack 9,          length 0
```

- 行 1：客户端 FIN（`ack 9` 里的 9 = 数据 8 + FIN 占的 1）。**FIN 只表示"我不再发了"，不妨碍继续收**——这正是 `shutdown(SHUT_WR)` 半关闭、你的服务器 `recv 返回 0` 的 wire 层对应物；
- 行 2：服务器 ACK 客户端的 FIN——此时服务器应用还可以继续发数据（epoll 服务器此刻正是 `recv()==0` 触发关闭流程）；
- 行 3：服务器也发 FIN；
- 行 4：客户端最后的 ACK，然后进入 **TIME_WAIT** 等 2MSL。

两个抓包常见变体：

- **行 2 和行 3 合并成一个 `[F.]`**：被动方收到 FIN 后立刻也关闭，ACK 和 FIN 合在一个段里——于是看起来是"三次挥手"，完全正常【面试高频：四次挥手一定是四个包吗？】；
- **主动方是谁看 FIN 谁先发**——第七章"连接被莫名断开"的第一个检查点。

### 4.4 重传、快速重传、乱序怎么认

**超时重传（RTO）**——同一段序号隔了明显时间再次出现：

```
21:07:00.000000 IP A.51234 > B.18888: Flags [P.], seq 100:200, ack 1, length 100
21:07:00.204000 IP A.51234 > B.18888: Flags [P.], seq 100:200, ack 1, length 100   ← 204ms 后原样重发
21:07:00.612000 IP A.51234 > B.18888: Flags [P.], seq 100:200, ack 1, length 100   ← 再翻倍 ~408ms
```

认法：**seq 范围完全相同 + 时间间隔呈指数退避**（Linux 最小 RTO 200ms 起，逐次翻倍）。Wireshark 标 `[TCP Retransmission]`。

**快速重传**——不等超时，收到 3 个重复 ACK 就补发：

```
21:08:00.000000 IP A > B: Flags [.], seq 1000:2000, length 1000     ← 这段丢了(抓包点在A侧仍可见)
21:08:00.000100 IP A > B: Flags [.], seq 2000:3000, length 1000
21:08:00.000200 IP A > B: Flags [.], seq 3000:4000, length 1000
21:08:00.010000 IP B > A: Flags [.], ack 1000, options [... sack 1 {2000:3000}], length 0  ← dup ACK #1
21:08:00.010100 IP B > A: Flags [.], ack 1000, options [... sack 1 {2000:4000}], length 0  ← dup ACK #2
21:08:00.010200 IP B > A: Flags [.], ack 1000, options [... sack 1 {2000:4000}], length 0  ← dup ACK #3
21:08:00.010300 IP A > B: Flags [.], seq 1000:2000, length 1000     ← 立即重传,没等 RTO
21:08:00.020000 IP B > A: Flags [.], ack 4000, length 0             ← 补洞成功,一次确认到 4000
```

三个特征连起来认：**ack 号原地踏步 + SACK 块报告"洞后面的我收到了" + 紧跟的重传离首发时间远小于 RTO**。Wireshark 标 `[TCP Dup ACK]` ×3 和 `[TCP Fast Retransmission]`。

**乱序 vs 重传的区分**（Wireshark 的判定逻辑，面试可讲）：一个 seq 小于当前最高 seq 的段到达时——如果它到得**很快**（微秒~毫秒级，且没有对应 dup ACK 在前）判 `Out-of-Order`（多半是网络路径不同/多队列网卡导致，无害）；如果它到达前有 dup ACK、或与首次传输间隔接近 RTO，判 `Retransmission`。判定是启发式的，会出错——**结论存疑时看两端对比抓包**：发送端抓到发了两次 = 真重传；发送端只发一次接收端收到两次 = 网络复制（罕见）；发送端一次接收端乱序 = 乱序。

**重传率怎么算**：显示过滤器 `tcp.analysis.retransmission` 的包数 ÷ 总数据包数。经验值：**< 0.1% 健康；> 1% 传输性能明显受损；> 3% 网络基本不可用**（无线/劣质链路常见）。

### 4.5 RST 的几种来源【面试高频】

RST 是"这条连接我不认/不要了"的暴力信号。抓到 RST 先问：**谁发的、在连接生命周期的哪个阶段发的**——不同位置指向完全不同的病因：

| 阶段 | 抓包形态 | 原因 |
|------|---------|------|
| 回应 SYN | `SYN → RST+ACK`（ack=ISN+1） | **端口没监听**（服务没起/端口写错）；或防火墙 REJECT（DROP 是没有任何回应，REJECT 是 RST 或 ICMP 拒绝——从抓包就能区分防火墙策略） |
| 握手完成后不久 | 握手正常 → 客户端发数据 → `RST` | 全连接队列溢出且 `tcp_abort_on_overflow=1`；或应用 accept 后立刻 close（如 EMFILE 备用 fd 技巧踢连接） |
| 传输中途 | 数据流里突然一方发 `[R.]` | 对端进程崩溃（内核替它清理，发 RST 而非 FIN——**注意进程被 kill -9 是发 FIN**，因为内核正常走 close；崩溃时若接收缓冲还有未读数据才发 RST）；`SO_LINGER(l_onoff=1,l_linger=0)` 主动 RST 踢人；写已半关闭的连接 |
| 向"不存在的连接"发包 | 一方重启后，另一方还在发旧连接的数据 → 收到 `RST` | 对端**重启过**（内核没有这条连接的记忆）。IoT 设备断电重启后，服务器侧老连接第一次发数据就会撞上这个 |
| 中间设备发的 RST | RST 的 TTL/时序与正常流量不符 | 防火墙/IDS 主动阻断（某些网络环境的"连接重置"）。对比两端抓包：双方都声称没发过 RST，但都收到了——中间人所为 |

配套的一条内核语义【面试高频】：**close() 时接收缓冲区里还有未读数据 → 内核直接发 RST 而不是 FIN**（RFC 规定，防止对端以为数据都送达了）。你的服务器如果"没读完就 close"，客户端就会收到 connection reset——这也是 epoll 笔记强调"EPOLLRDHUP 后先读干净再关"的 wire 层理由。

### 4.6 零窗口与窗口更新

接收方应用**不读数据**（卡死/太慢），接收缓冲堆满，通告窗口一路缩到 0：

```
# B 的应用停止 recv,缓冲逐渐打满
22:00:01.000000 IP B > A: Flags [.], ack 50000, win 1200, length 0
22:00:01.100000 IP B > A: Flags [.], ack 52000, win 300,  length 0
22:00:01.200000 IP B > A: Flags [.], ack 52400, win 0,    length 0    ← [TCP ZeroWindow]
# A 被迫停发。但 A 不能干等——如果 B 之后的窗口更新包丢了,双方将永久死锁。
# 所以 A 启动"坚持定时器",周期性发 1 字节探测:
22:00:06.200000 IP A > B: Flags [.], seq 52400:52401, length 1        ← [TCP ZeroWindowProbe]
22:00:06.200030 IP B > A: Flags [.], ack 52400, win 0, length 0       ← 仍是 0,继续等
22:00:11.400000 IP A > B: Flags [.], seq 52400:52401, length 1        ← 探测间隔指数退避
22:00:14.000000 IP B > A: Flags [.], ack 52400, win 6000, length 0    ← [TCP Window Update]
22:00:14.000100 IP A > B: Flags [.], seq 52400:53400, length 1000     ← 恢复发送
```

诊断意义重大：**零窗口 = 接收端应用层的问题**（不读或读得慢），不是网络问题、不是发送端问题。看到 ZeroWindow，下一步不是查网络，而是去接收端查"应用为什么不 recv"——gdb attach 看线程卡哪了、strace 看它在忙什么（衔接调试文档第六章的套路）。而**坚持定时器**的存在回答了面试题"零窗口后窗口更新包丢了怎么办——为什么不会死锁"。

### 4.7 Nagle 与延迟 ACK 的相互等待【面试高频】

两个各自合理的优化，凑在一起制造经典的 40ms 级卡顿：

- **Nagle 算法**（发送侧，默认开）：有未确认的小段在途时，后续小段攒着，等 ACK 回来或攒满 MSS 再发——减少小包泛滥；
- **延迟 ACK**（接收侧，默认开）：收到数据不立刻 ACK，等 40ms 左右，指望捎带在响应数据上——减少纯 ACK。

**触发条件：发送方连续两次小 send，然后等响应（write-write-read 模式）**。抓包铁证：

```
# 客户端 send(头部 5 字节) 之后紧接 send(载荷 20 字节),服务器收齐 25 字节才回应
23:00:00.000000 IP C > S: Flags [P.], seq 1:6,   length 5     ← 第一次 send 立刻发出(线路上无未确认数据)
                                                                第二次 send 被 Nagle 扣住:等 ACK
23:00:00.040000 IP S > C: Flags [.],  ack 6,     length 0     ← 服务器延迟 ACK:等了 40ms 发现没数据可捎带
23:00:00.040100 IP C > S: Flags [P.], seq 6:26,  length 20    ← ACK 到了,Nagle 放行第二段
23:00:00.040200 IP S > C: Flags [P.], seq 1:26,  ack 26, length 25   ← 服务器凑齐一帧,回显
```

**每个请求平白多 40ms**：Nagle 在等延迟 ACK，延迟 ACK 在等 Nagle 扣住的数据——两个"等一等"优化互相等。请求-响应类协议 QPS 直接掉到 25 以下。识别特征：**IO Graph/时间列上反复出现 ~40ms 的等待，且等待前都是一个不满 MSS 的小段**。

解法（按优先级）：

```c
/* ① 根治:应用层一次 send 发完整帧(writev 聚合头和载荷),不给 Nagle 攒批机会 */
struct iovec iov[2] = {
    { .iov_base = header,  .iov_len = 5  },   /* 帧头 */
    { .iov_base = payload, .iov_len = 20 },   /* 载荷 */
};
writev(fd, iov, 2);          /* 一个系统调用,一个(组)段发出 */

/* ② 常规:关 Nagle。低延迟交互协议(MQTT/RPC/游戏)的标配 */
int on = 1;
setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
```

注意方向：TCP_NODELAY 解决的是**发送侧攒批**；它不关对端的延迟 ACK（那是对端内核的行为，TCP_QUICKACK 可以临时关但要每次 recv 后重设，实用性低）。**正确的一次 send 一帧 + TCP_NODELAY，两个都做**，是网络编程的默认姿势——你的 epoll 服务器 `queue_frame` 先组完整帧再 flush，天然满足①。

### 4.8 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| Wireshark 窗口大小明显不对 | 没抓到握手，不知道 wscale | 重抓，从连接建立前开始；或手动指定 scaling |
| 把乱序当重传报告网络故障 | 启发式判定误差 | 两端对比抓包定性 |
| 大量 dup ACK 但无重传，传输也正常 | GRO 合并造成的解析假象 | 关 offload 重抓 |
| "三次挥手"以为异常 | ACK+FIN 合并，正常优化 | 理解 4.3 变体 |
| 看到 RST 就认定对端服务挂了 | RST 来源有六七种 | 按 4.5 表格先定位阶段 |
| 零窗口后去查交换机/网线 | 零窗口是接收应用问题不是网络问题 | 去接收端 gdb/strace 查应用 |
| 请求响应总带 40ms 尾巴 | Nagle × 延迟 ACK | 一次 send 一帧 + TCP_NODELAY |
| 抓包里 seq 巨大不连续 | 忘了 tcpdump/Wireshark 默认相对序号，或流中途开始抓 | `-S` 看绝对值；从头抓 |

---

## 五、实战 1：抓自己的 epoll 服务器——"粘包"在 wire 上的真相

> 目标：亲眼看到"两次 send 在 wire 上变成一个段"，以及"就算 wire 上是两个段，一次 recv 也可能全吐出来"——从而彻底理解：**粘包不是 TCP 的 bug，'包边界'从来就不存在，分帧是应用层自己的责任**。

### 5.1 环境准备

```bash
# 终端 1: 起 epoll 笔记第 9 章的服务器(WSL2 里)
./echo_heartbeat_server 18888

# 终端 2: 抓回环流量。lo 上没有别的干扰,过滤器从简
sudo tcpdump -i lo -n -s 0 -X port 18888
```

### 5.2 制造"粘包"：两次 send，一个段

```python
#!/usr/bin/env python3
# sticky_test.py —— 演示两次 send 在 wire 上合并成一个段
import socket, struct, time

def frame(t, payload: bytes) -> bytes:
    """按服务器协议组帧: [4B 大端 body_len][1B type][payload]"""
    return struct.pack(">IB", 1 + len(payload), t) + payload

s = socket.create_connection(("127.0.0.1", 18888))
# 注意:这里故意 **不开** TCP_NODELAY,让 Nagle 发挥作用

s.send(frame(1, b"AA"))     # 第一次 send: 7 字节 ECHO 帧
s.send(frame(1, b"BB"))     # 紧接着第二次 send: 又 7 字节
time.sleep(0.5)
print(s.recv(4096))         # 收回显
s.close()
```

tcpdump 里最典型的形态（`-X` 显示载荷）：

```
IP 127.0.0.1.51234 > 127.0.0.1.18888: Flags [P.], seq 1:8, ack 1, length 7
        0x0030:  0000 0003 0141 41                        .....AA
IP 127.0.0.1.18888 > 127.0.0.1.51234: Flags [.], ack 8, length 0
IP 127.0.0.1.51234 > 127.0.0.1.18888: Flags [P.], seq 8:15, ack 1, length 7
        0x0030:  0000 0003 0142 42                        .....BB
```

——咦，这次是两个段？**对，而且这不是实验失败**。回环 RTT 是微秒级，第一段的 ACK 在第二次 send 之前就回来了，Nagle 没扣住。这正是这个实验最有价值的一课：**wire 上的段划分是内核按当时的 ACK 时序、缓冲状态动态决定的，你无法控制也不应依赖**。多跑几次、或者两次 send 之间毫无间隙，你就能抓到合并形态：

```
IP 127.0.0.1.51234 > 127.0.0.1.18888: Flags [P.], seq 1:15, ack 1, length 14
        0x0030:  0000 0003 0141 4100 0000 0301 4242       .....AA......BB
```

一个段，14 字节，**两个应用层帧首尾相接**——"粘包"现场。想稳定复现合并，可以显式攒批（这也顺带教会你 TCP_CORK）：

```python
# TCP_CORK: 明确告诉内核"塞住,等我拔塞子再发"——可靠复现合并
s.setsockopt(socket.IPPROTO_TCP, socket.TCP_CORK, 1)
s.send(frame(1, b"AA"))
s.send(frame(1, b"BB"))
s.setsockopt(socket.IPPROTO_TCP, socket.TCP_CORK, 0)   # 拔塞:两帧一个段发出
```

### 5.3 另一半真相：段边界 ≠ recv 边界

反过来做：**保证 wire 上是两个段**（两次 send 之间 sleep 0.2 秒），但让服务器"忙一会儿"再读（或干脆用 `sleep 1` 模拟）。此时在服务器侧 strace：

```bash
sudo strace -e trace=recvfrom -p $(pidof echo_heartbeat_server)
# recvfrom(7, "\0\0\0\3\1AA\0\0\0\3\1BB", 65536, 0, NULL, NULL) = 14
#              └────两个段的数据,一次 recv 全部返回────┘
```

抓包明明是两个段，`recv` 却一次返回 14 字节——因为两个段先后到达后都进了**同一个内核接收缓冲区**，recv 只管把缓冲区里现有的字节尽量搬走。结论闭环：

> **发送端（Nagle/cork/MSS 分段）和接收端（缓冲区累积）都会破坏"一次 send 对应一次 recv"的幻觉。TCP 从协议设计上就只承诺字节流。** 所谓"粘包"，是拿 UDP 的报文思维错误地套在 TCP 上产生的伪概念。

### 5.4 验证长度前缀分帧扛得住

现在验证你的服务器不吃这一套。把 epoll 笔记 9.3 的测试思路搬到抓包视角：

```python
# 半包酷刑: 一个 7 字节帧劈成 3 段慢慢发,每段间隔 0.3s
f = frame(1, b"CC")
for chunk in (f[:2], f[2:5], f[5:]):
    s.send(chunk)
    time.sleep(0.3)      # 强制内核分段发出(间隔远大于 RTT,必然独立成段)
print(s.recv(4096))      # 服务器应当在收齐后回一个完整 ECHO 帧
```

Wireshark 里 Follow TCP Stream → Hex Dump，客户端→服务器方向：

```
00 00 00 03 01 43 43     ← 流视角完整无缝——TCP 保证的是这个
```

而包列表里是 `length 2` / `length 3` / `length 2` 三个段。服务器日志毫无异常、回显正确——`consume_frames` 的"攒不够一帧就等"逻辑在真实分段下通过验证。再发一个恶意长度帧（`struct.pack(">IB", 0xFFFFFFFF, 1)`），抓包能看到服务器立刻回 FIN（协议违规主动断开）——长度防护也在 wire 上得到确认。

### 5.5 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 抓不到回环流量 | 抓了 eth0 | 本机自连必须 `-i lo` |
| lo 上一个段 6 万多字节 | lo 的 MTU 是 65536（还有 GSO） | 正常；想看真实分段行为去 eth0 或调小 MTU 测试 |
| 复现不出"两次 send 一个段" | 回环 ACK 太快，Nagle 没生效 | 用 TCP_CORK 稳定复现；或到真实网络(板子↔PC)测 |
| 复现不出"一次 recv 两个段" | 服务器读得太快 | 给服务器读路径临时加延时，或用 sleep 的假服务器 |
| 以为开了 TCP_NODELAY 就"没有粘包了" | NODELAY 只关发送攒批，接收累积依旧 | 分帧逻辑一个字都不能少 |

---

## 六、实战 2：MQTT 明文与 TLS 抓包

> 前置：`04_通信协议/RS485_ModbusRTU_MQTT.md` 第五、六章（mosquitto 实操、C 客户端、TLS 配置）。这里把那篇讲过的协议字段在抓包里逐字节对上。

### 6.1 抓明文 MQTT（1883）

```bash
# 终端 1: 抓包(-A 看 ASCII 已经能认出 topic 和 payload; 精确分析用 -w 存文件)
sudo tcpdump -i lo -n -s 0 -w /tmp/mqtt.pcap port 1883

# 终端 2: broker 已跑,发一条
mosquitto_sub -t 'sensors/#' -v &
mosquitto_pub -t 'sensors/room1/temp' -m '23.5' -q 1
```

Wireshark 打开 `/tmp/mqtt.pcap`，显示过滤器 `mqtt`，能看到完整报文序列：`Connect Command → Connect Ack → Subscribe Request → Suback → Publish Message → Puback → ... → Ping Request → Ping Response → Disconnect Req`。逐个对照协议：

**CONNECT 报文**（选中后看字节面板，MQTT 3.1.1）：

```
10 1b 00 04 4d 51 54 54 04 02 00 3c 00 0f 62 6f 61 72 64 2d 73 65 6e 73 6f 72 2d 30 31

10          固定头: 报文类型 1(CONNECT)<<4 | 标志 0
1b          剩余长度 = 27 字节(变长编码,见下)
00 04       协议名长度 4
4d 51 54 54 "MQTT"
04          协议级别 4 = MQTT 3.1.1(5.0 是 05)
02          连接标志: bit1 Clean Session=1(无遗嘱、无用户名密码)
00 3c       Keepalive = 60 秒 ← 第八章 conntrack 部分回来看这个数
00 0f       Client ID 长度 15
62 6f ...   "board-sensor-01"
```

**剩余长度的变长编码**【面试高频】：每字节低 7 位是数值，最高位=1 表示后面还有字节。128~16383 用两字节，如 321 = `0xC1 0x02`（321 = 65×1 + 2×128... 即 0xC1 去掉高位是 65，0x02 是 2，65 + 2×128 = 321）。最多 4 字节，上限约 256MB。

**PUBLISH 报文**（QoS 0）：

```
30 15 00 0f 73 65 6e 73 6f 72 73 2f 72 6f 6f 6d 31 2f 74 65 6d 70 32 33 2e 35
   (注: 此处以 topic "sensors/room1/temp"、payload "23.5" 为例,长度按实际计算)

30          类型 3(PUBLISH)<<4 | DUP=0,QoS=0,RETAIN=0
            ← QoS1 是 32,QoS1+RETAIN 是 33;抓包看这半个字节就知道发布参数
15          剩余长度
00 0f + topic字节  topic(带 2 字节长度前缀——MQTT 的字符串一律长度前缀,
                   和你的自定义帧协议同一思想)
其后直到结尾       payload(没有长度字段!其长度 = 剩余长度 - 前面部分——
                   所以 MQTT 一个报文只能有一个 payload)
```

**PINGREQ / PINGRESP**：各 2 字节，`c0 00` / `d0 00`——keepalive 机制在 wire 上就这么朴素。在 IO Graph 上，一条静默的 MQTT 长连接就是每 60 秒一对 2 字节报文的心跳脉络，肉眼可辨。

**QoS 1 的确认闭环**也值得看一眼：`PUBLISH(带 Packet ID) → PUBACK(同 Packet ID)`。人为制造丢包（拔线/iptables DROP）能抓到 broker 重发时 **DUP 位置 1**——"至少一次"语义的实物证据。

### 6.2 开 TLS（8883）之后还能看到什么

按 MQTT 笔记 5.7 配好 TLS 后重抓，显示过滤器 `tls`：

**仍然明文可见的**：

- **TCP 层全部行为**：握手、RTT、重传、窗口、谁先断开——**加密不影响传输层诊断**，第七章的决策树对 TLS 流量照常适用；
- **TLS ClientHello 里的 SNI**（`tls.handshake.extensions_server_name`）：客户端想连的服务器名——明文！这既是排障利器（"客户端到底连的哪个域名"），也是隐私课（为什么有 ECH 提案）；
- TLS 版本、密码套件协商过程；TLS 1.2 时**服务器证书也是明文**（能看到 CN/SAN/有效期——现场排查"证书过期/域名不匹配"不用登服务器）；TLS 1.3 把证书也加密了，能看的更少；
- **流量的时序与长度模式**：Application Data 记录的大小和节奏。60 秒一对小记录 = 心跳，依然认得出来。

**看不到的**：Application Data 的内容——topic、payload 全部变成密文。

**TLS 握手失败的抓包定位**（常见故障速查）：

| 抓包形态 | 病因 |
|---------|------|
| ClientHello 后服务器直接 FIN/RST | 端口是 TLS 但配置拒绝了（协议版本/SNI 不认） |
| 服务器回 Alert (Handshake Failure) | 密码套件不匹配 |
| 证书传完客户端发 Alert (Unknown CA) | 客户端没装 CA 证书——嵌入式设备最常见（cafile 路径错/根证书没打进固件） |
| 客户端发 Alert (Certificate Expired) | 证书过期——设备 RTC 时间错了也会导致（板子没电池,时间回到 1970!） |

### 6.3 预主密钥解密：思路简述

Wireshark 想解密 TLS，不需要破解算法，只需要拿到**会话密钥**。主流做法是 **SSLKEYLOGFILE 机制**：

1. TLS 库（OpenSSL/GnuTLS 等）支持把每条连接的密钥材料（`CLIENT_RANDOM <随机数> <主密钥>` 格式）写进一个日志文件；
2. curl、Firefox/Chrome 等程序检测到环境变量 `SSLKEYLOGFILE` 就自动写；
3. Wireshark：Edit → Preferences → Protocols → TLS → **(Pre)-Master-Secret log filename** 指向该文件 → Application Data 直接解出明文，MQTT 解析器照常工作。

```bash
# PC 端验证 TLS broker 时最方便的路径:用支持 keylog 的客户端
export SSLKEYLOGFILE=/tmp/keys.log
mosquitto_sub --cafile ca.crt -h broker -p 8883 -t 'sensors/#'   # 新版 mosquitto 客户端支持
# 抓包 + keys.log 一起喂给 Wireshark 即可看到解密后的 MQTT 报文
```

嵌入式侧程序如果没实现 keylog 回调，可选：调试构建里用 `SSL_CTX_set_keylog_callback()` 加几行导出代码（OpenSSL 1.1.1+）；或干脆**在 PC 上用可解密的客户端复现问题**——协议层问题通常与跑在哪无关。两个原则性提醒：keylog 等于交出会话明文，**只能用于调试环境**；另外旧教材讲的"配服务器 RSA 私钥解密"对现代部署已失效——(EC)DHE 前向保密和 TLS 1.3 从设计上排除了这种解法【面试高频：什么是前向保密】。

### 6.4 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 1883 流量 Wireshark 不解析成 MQTT | 用了非标准端口 | Decode As → MQTT |
| PUBLISH 的 payload 找不到长度字段 | MQTT 设计如此：payload 长度 = 剩余长度 − 可变头 | 理解剩余长度编码 |
| TLS 抓包全是 Application Data 看不出协议 | 正常，内容已加密 | 用 SNI/时序/长度模式分析；或 keylog 解密 |
| 配了 keylog 还是解不开 | 抓包没包含该连接的握手；或文件里没有对应 CLIENT_RANDOM | 从握手前开始抓；确认客户端真的在写 keylog |
| 板子连 8883 立刻断 | 看 Alert 类型定位（CA/过期/套件） | 按 6.2 故障表；先核对板子系统时间 |
| broker 每 90 秒踢掉客户端 | keepalive 60s 但客户端没发 PINGREQ（阻塞在别处） | 抓包确认 PINGREQ 是否按时发出；检查客户端事件循环 |

---

## 七、实战 3：网络故障诊断决策树【面试高频】

> 面试题的标准形态："客户端连不上你的服务，你怎么排查？"背下这三棵树，每个分支都能给出下一步动作，就是满分答案。所有分支的第一步都一样：**在服务端（不行就两端）抓包**。

### 7.1 决策树一：连不上

```
症状: connect 超时 / Connection refused
在客户端抓: sudo tcpdump -i eth0 -n 'host <服务器IP> and port <端口>'
        │
        ├─【形态 A】SYN 反复重传(间隔 1s→2s→4s→8s...共 6 次),始终无回应
        │     → 包没到对端,或对端的回应回不来
        │     ① 中间防火墙 DROP(最常见)  ② 路由不通/IP 写错  ③ 对端宕机
        │     下一步: 服务端也抓 —— SYN 到了没?
        │        到了没回 → 服务端本机防火墙(iptables INPUT DROP,
        │                    tcpdump 在 netfilter 之前所以看得到,见 1.2 节)
        │        没到     → 丢在中间网络,逐跳排查(traceroute/网关抓包)
        │
        ├─【形态 B】SYN 发出,立刻收到 RST+ACK
        │     → 包到了对端主机,但端口没人听
        │     ① 服务没起/崩了  ② 端口号写错  ③ 服务只 bind 了 127.0.0.1
        │     ④ 防火墙 REJECT 策略(与①抓包形态相同)
        │     下一步: 服务端 ss -lnt | grep <端口> —— 有没有?监听地址是 0.0.0.0
        │              还是 127.0.0.1?
        │
        └─【形态 C】三次握手正常完成,发请求后对端不回应用层数据
              → 网络和端口都通!问题在应用层
              ① 服务 accept 后没读: 进程卡死/事件循环阻塞
                 → 服务端 ss -tnp 看该连接 Recv-Q 是否堆积,
                   再 gdb -p / strace -p 查进程卡在哪(衔接调试文档)
              ② 全连接队列满: 握手是内核完成的,应用根本没 accept
                 → ss -lnt 看监听口 Recv-Q 是否顶满 Send-Q(见 8.1)
              ③ 协议不匹配: 对端等 TLS 你发明文(或反之)、等 CONNECT 你发裸数据
```

形态 A 的 SYN 重传是有指纹的，抓包里长这样（背这个时序）：

```
10:00:00.000 IP C.40000 > S.18888: Flags [S], seq 305419896, ...
10:00:01.020 IP C.40000 > S.18888: Flags [S], seq 305419896, ...   ← +1s
10:00:03.060 IP C.40000 > S.18888: Flags [S], seq 305419896, ...   ← +2s
10:00:07.100 IP C.40000 > S.18888: Flags [S], seq 305419896, ...   ← +4s
（默认 tcp_syn_retries=6,约 127 秒后 connect 返回 ETIMEDOUT）
```

### 7.2 决策树二：传输慢

```
症状: 连着,能通,但吞吐低/延迟大
抓一段有代表性的流量,Wireshark 按顺序检查四件事:
        │
        ├─ ① 重传率: 过滤 tcp.analysis.retransmission
        │     > 1% → 链路质量问题(无线干扰/网线/网口降速/拥塞)
        │     配合 IO Graph 看重传是持续的(带宽瓶颈)还是突发的(瞬时拥塞)
        │     板端还可看 ethtool eth0 是否协商成了 10Mb 半双工
        │
        ├─ ② RTT: Statistics → TCP Stream Graphs → Round Trip Time
        │     RTT 本身大(几十上百 ms) → 路径问题,应用无解,考虑减少往返次数
        │     RTT 抖动剧烈 → 网络排队/无线重传
        │
        ├─ ③ 窗口: 过滤 tcp.analysis.zero_window
        │     有零窗口 → 接收端应用读得慢(见 4.6,去查对端应用)
        │     无零窗口但 win 持续很小 → 接收缓冲配置小,
        │        或没抓到握手导致显示错(先排除)
        │
        └─ ④ 以上都正常 → 慢在应用层"想"的时间
              看时序: 请求最后一个字节的 ACK 很快回来,但响应数据迟迟不发
              —— ACK 是内核回的,响应是应用回的,中间的 gap 就是服务端
                 处理耗时。转入 CPU 侧分析(perf/strace,回调试文档)
```

第④条是抓包排障最优雅的一招：**内核 ACK 时刻与应用响应时刻之间的空隙，把"网络慢"和"服务慢"干净地切开**——不用改代码不用加日志，一段 pcap 就能给出服务端处理耗时的分布。

### 7.3 决策树三：连接被莫名断开

```
症状: 长连接隔一阵就断(MQTT 掉线重连、调试通道断开...)
抓包蹲到断开时刻(环形缓冲,见 2.4),看断开是怎么发生的:
        │
        ├─ 对端发来 FIN → 对端"主动而体面"地关的
        │     ① 应用超时策略踢人(idle 超时,如 epoll 服务器 30s 踢除)
        │     ② 对端服务正常退出/重启(systemd restart)
        │     ③ MQTT: broker 因 keepalive 超时(1.5×keepalive 没收到 PINGREQ)
        │        断开——去查客户端为什么没按时发 PING(事件循环卡了?)
        │
        ├─ 对端发来 RST → 对端"暴力"清场
        │     ① 对端进程崩溃(接收缓冲有未读数据时内核发 RST)
        │     ② 对端重启过,你发数据撞上"无此连接"
        │     ③ SO_LINGER=0 主动踢
        │     ④ RST 其实是中间设备伪造(两端对比抓包可证)
        │
        ├─ 本端发出 FIN/RST → 别怪网络,查自己代码谁调了 close
        │     (gdb catch syscall close / strace -e close 抓现行)
        │
        └─ 什么都没有,流量静默后连接"名存实亡",下次发送才报错
              → 沉默死亡:对端断电/拔线/NAT 表项过期(见 8.3)
              TCP 没有心跳就发现不了(epoll 笔记 7.2 的结论在此得到抓包印证)
              对策: 应用层心跳 + 发送侧 keepalive 兜底
```

**核心方法论**：断开问题的第一问永远是"**谁先发的第一个 FIN/RST**"——先发者是"因"，另一侧是"果"。抓包时间轴 + 两端日志时间对表，几乎能终结一切"是你服务踢我 / 是你客户端自己断的"扯皮。

### 7.4 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| Connection refused 却坚信服务在跑 | 服务 bind 了 127.0.0.1，外部连不进 | `ss -lnt` 看监听地址列 |
| telnet 通了就认定"网络没问题" | 只证明了 TCP 可达，应用层问题全没排除 | 走形态 C 分支继续查 |
| 服务端日志没有任何连接记录就下结论"没人连我" | 握手由内核完成，backlog 满时应用无感知 | 抓包 + `ss -lnt` 看队列 |
| 把 NAT 超时断线当成服务端 bug 查了三天 | 断开时抓包无 FIN 无 RST，是沉默死亡 | 认"静默断开"形态；心跳间隔 < NAT 超时 |
| 只在一端抓包就断言丢包位置 | 单端只能看到"没收到"，不知道丢在哪段 | 夹逼定位法，两端对比 |
| 断开瞬间没抓到 | 问题偶发，抓包没蹲到 | 环形缓冲长期蹲守（2.4） |

---

## 八、配套工具：ss、conntrack 与 WSL2 注意事项

### 8.1 ss：不抓包先看状态

抓包是"录像"，ss 是"快照"——很多问题一条 ss 就有结论，不必开抓包。（netstat 是它的前身，输出类似但慢一个数量级——netstat 遍历 /proc/net/tcp 文本，ss 走 netlink 直接问内核；板子的 BusyBox 往往只有 netstat，语义相通。）

```bash
ss -tlnp                      # 监听中的 TCP: -t TCP -l 监听 -n 数字 -p 进程
ss -tnp                       # 已建立的连接及归属进程
ss -tn state time-wait        # 按状态过滤: 看 TIME_WAIT 堆积
ss -tnp dst 192.168.1.10      # 到某个对端的连接
ss -tni                       # -i: 显示每条连接的 TCP 内部状态(宝藏!)
```

**Recv-Q / Send-Q 的双重语义**【面试高频，必背】：

| socket 状态 | Recv-Q | Send-Q |
|-------------|--------|--------|
| LISTEN | **当前全连接队列长度**（已握手完成、等 accept 的连接数） | **全连接队列容量**（backlog 与 somaxconn 取小） |
| ESTABLISHED | 内核收了、应用还没 recv 的字节数 | 发出未被确认（或还没发出）的字节数 |

三条速判：

- 监听口 `Recv-Q` 逼近 `Send-Q` → **accept 不过来**（应用卡/太忙）→ 新连接将超时或被 RST，对应 7.1 形态 C②；
- 已建连接 `Recv-Q` 持续大 → 应用不读（对端很快会看到零窗口，对应 4.6）；
- `Send-Q` 持续大 → 对端不收或网络送不出去（配合抓包看是零窗口还是重传）。

`ss -tni` 每条连接的内核视角（等于把 Wireshark 的部分分析现成给你）：

```
ESTAB 0 0 192.168.1.100:18888 192.168.1.50:51234
     cubic wscale:7,7 rto:204 rtt:1.5/0.75 mss:1448 cwnd:10
     retrans:0/3 bytes_acked:15320 ...
#    rtt:平均/方差(ms)  cwnd:拥塞窗口(段)  retrans:当前/累计重传 ← 不抓包就能看重传数!
```

### 8.2 conntrack：中间设备的"连接记忆"

`nf_conntrack` 是 netfilter 的连接跟踪表：**任何做 NAT 或状态防火墙的设备**（家用路由器、4G 网关、公司防火墙、Docker/WSL2 的 NAT，全都是）都要为每条穿过的连接记一个表项，靠它把回程包翻译回去。两个工程后果：

```bash
# 本机查看(有 conntrack-tools 时)
sudo conntrack -L | grep 1883
# tcp 6 431999 ESTABLISHED src=172.20.4.7 dst=... sport=... dport=1883 ... [ASSURED]
#        └─ 该表项剩余生存秒数,每有流量就刷新

sysctl net.netfilter.nf_conntrack_max            # 表容量
# 表满时内核日志: "nf_conntrack: table full, dropping packet" —— 新连接随机失败
```

1. **表项有空闲超时**。Linux 默认 ESTABLISHED 表项 5 天，但**嵌入式路由器/运营商 NAT 常配 60s~30min**。空闲长连接的表项被悄悄回收后：双方 socket 都还是 ESTABLISHED（谁也没发 FIN/RST——**这就是 7.3 决策树"沉默死亡"的主要成因之一**），下一个数据包却被 NAT 丢弃或 RST。**所以 MQTT keepalive 必须显著短于路径上最小的 NAT 超时**——MQTT 笔记里"keepalive 别设太长"的完整原理在这里；
2. **表是资源**。设备做网关转发大量短连接时表会满；调大 `nf_conntrack_max` 或缩短超时是标准运维动作。

### 8.3 WSL2 抓包注意事项

WSL2 是**带独立虚拟网卡的轻量虚拟机**，默认 NAT 网络模式。这决定了它的抓包能力边界：

```
默认 NAT 模式拓扑:
  物理网络 ── Windows 主机(物理网卡) ── [NAT/虚拟交换机] ── WSL2 eth0(172.x.x.x)
                                                │
              Windows 侧虚拟网卡 "vEthernet (WSL)"(网关)
```

规则与坑逐条列：

1. **WSL2 里的 tcpdump 只能看到 WSL2 自己的流量**（自己的 eth0 和 lo）。**看不到** Windows 宿主机其他程序的流量、也看不到局域网里其他机器的广播——虚拟交换机不会把无关流量转给它。想抓 Windows 应用的流量，用 **Windows 侧的 Wireshark（Npcap）抓物理网卡**；想从宿主侧看 WSL2 进出流量，抓 **vEthernet (WSL)** 这块虚拟网卡。
2. **Windows → WSL2 的 localhost 流量不走 WSL2 的 lo**。Windows 侧访问 `127.0.0.1:18888` 能到 WSL2 里的服务，靠的是 WSL 的 localhost 端口转发；在 WSL2 里抓包，这些连接出现在 **eth0** 上、源地址是网关 IP（172.x.x.1）——在 lo 上蹲半天什么都没有是新手常态。WSL2 内部的自连自测（`./client 127.0.0.1`）才走 lo。
3. **板子默认连不进 WSL2**。板子在物理局域网，WSL2 在 NAT 后面的私网。两条路：
   - **端口转发**（保持 NAT 模式）：Windows 管理员 PowerShell 配 portproxy，把宿主机端口转给 WSL2：
     ```powershell
     # 把 Windows 的 18888 转发到 WSL2(IP 用 wsl hostname -I 查,注意它重启会变)
     netsh interface portproxy add v4tov4 listenport=18888 listenaddress=0.0.0.0 `
         connectport=18888 connectaddress=<WSL2的IP>
     # Windows 防火墙也要放行 18888
     ```
     板子连 `Windows宿主IP:18888`。注意此时 WSL2 里抓包看到的对端地址是**网关 IP 而不是板子 IP**（被代理了一层）——分析时别懵；
   - **mirrored 网络模式**（Win11 22H2+，推荐）：`%UserProfile%\.wslconfig` 写 `[wsl2]` + `networkingMode=mirrored`，WSL2 直接共享宿主机 IP，板子可直连，抓包里对端就是真实板子 IP。
4. **WSL2 → 板子方向没有障碍**（NAT 出站自由），ssh 上板抓包、scp 拉 pcap 的工作流（2.3 节）完全照常。这也是推荐的默认姿势：**协议服务跑在板子上，WSL2 只做交叉编译和分析，绕开 WSL2 入站的所有坑**。
5. 杂项：WSL2 内 tcpdump 照旧要 sudo；pcap 放到 `/mnt/c/...` 或经 `\\wsl$\` 给 Windows 侧 Wireshark 打开；WSL2 的 iptables/conntrack 是自己这台"虚拟机"的，与 Windows 防火墙互相独立——两道防火墙都可能拦你的包，排查时两边都要看。

### 8.4 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| WSL2 抓不到 Windows 浏览器的流量 | WSL2 是独立虚拟机，只见自己的网卡 | Windows 侧 Wireshark 抓物理网卡 |
| Windows 连 WSL2 服务，WSL2 里 lo 抓不到 | localhost 转发走的是 eth0 | 在 eth0 上抓，看网关 IP 来的连接 |
| 板子连不上 WSL2 里的服务 | NAT 模式无入站路由 | portproxy 或 mirrored 模式 |
| portproxy 配好过几天又失效 | WSL2 重启后 IP 变了 | 脚本动态取 IP 重配；或换 mirrored |
| ss 显示 ESTABLISHED 但对端早没了 | 沉默死亡（对端断电/NAT 过期） | 应用层心跳；`ss -tni` 看重传堆积佐证 |
| 监听口 Recv-Q 大于 0 且不动 | 应用没 accept（卡死） | `gdb -p` 查事件循环；对照 7.1 形态 C |
| 板子转发场景随机丢新连接 | conntrack 表满 | `dmesg | grep conntrack`；调大 nf_conntrack_max |
| netstat 和 ss 数字对不上 | 两者统计瞬间不同/实现差异 | 以 ss 为准（netlink 直取内核） |

---

## 九、自测题

1. `send()` 返回 100（成功），能否断定对端收到了这 100 字节？strace 和 tcpdump 在这个问题上的视野差别是什么？
2. 写出 BPF 过滤表达式：只抓 192.168.1.100 与本机之间、TCP 标志含 SYN 或 RST 的包，且排除 22 端口。
3. tcpdump 输出 `Flags [S.], seq 998877665, ack 1122334456` ——这是三次握手的第几个包？ack 为什么恰好是对方 ISN + 1？
4. 捕获过滤器和显示过滤器分别在什么时机生效？`tcp.port == 1883` 写进捕获过滤器会发生什么？
5. 抓包里同一个 seq 范围的段出现两次，间隔 3 毫秒；另一次实验中间隔 210 毫秒且前面有 3 个重复 ACK。分别判断它们是乱序、超时重传还是快速重传，依据是什么？
6. 客户端 connect 一个没有监听的端口、和 connect 一个被防火墙 DROP 的端口，抓包形态各是什么？被 REJECT 呢？
7. Wireshark 里看到 `[TCP ZeroWindow]`，问题出在发送端、网络、还是接收端？下一步用什么工具查？
8. 解释"两次 send 变成一个段"和"两个段被一次 recv 读走"各自的成因。为什么说 TCP_NODELAY 不能替代应用层分帧？
9. MQTT 开启 TLS 后，抓包还能看到哪些有排障价值的信息（至少三项）？Wireshark 解密 TLS 的预主密钥方法大致流程是什么？
10. `ss -lnt` 里监听 socket 的 Recv-Q=129、Send-Q=128 意味着什么？此时新客户端 connect 会经历什么？
11. 一条 MQTT 长连接每次静默约 5 分钟后就"名存实亡"：两端 socket 都显示 ESTABLISHED，抓包在断开时刻既无 FIN 也无 RST。最可能的原因和对策？
12. 在默认 NAT 模式的 WSL2 里运行 epoll 服务器，Windows 侧用 `127.0.0.1:18888` 连接测试。在 WSL2 里应该在哪块网卡上抓这些流量，为什么？

---

## 十、自测题参考答案

1. **不能**。send 成功只表示字节进入本机内核发送缓冲区。strace 的视野止于系统调用边界（能看到 send 返回 100）；之后的分段、重传、对端 ACK 都发生在协议栈内，只有 tcpdump（AF_PACKET 在设备层的 tap）能看到。数据是否真正送达，要看抓包里对端的 ACK 号是否推进过这 100 字节。

2. `sudo tcpdump -i eth0 -n 'host 192.168.1.100 and tcp[tcpflags] & (tcp-syn|tcp-rst) != 0 and not port 22'`。要点：`tcp[tcpflags]`（或 `tcp[13]`）按位与判断标志位；整个表达式用单引号防 shell 解析。

3. 第二个包（SYN+ACK，`[S.]` 的 `.` 即 ACK 置位）。因为 **SYN 本身消耗一个序号**，确认号 = 已收到的最后序号 + 1 = ISN + 1，表示"你的 SYN 我收到了，期待你从 ISN+1 开始发"。

4. 捕获过滤器（BPF 语法）在**抓包时内核态**生效，不匹配的包永久丢弃；显示过滤器在**分析时**生效，只是隐藏、可随时更改。`tcp.port == 1883` 是显示过滤器语法，写进捕获过滤器会直接报语法错误——捕获侧应写 `port 1883`。

5. 间隔 3ms、无 dup ACK 在前 → **乱序**（到达太快，不可能是重传定时器触发）；间隔 210ms ≈ Linux 最小 RTO 且有 3 个 dup ACK → 若重传在第 3 个 dup ACK 后立即发出是**快速重传**，若是定时器到期触发（无 dup ACK 或不足 3 个）是**超时重传**。拿不准时两端对比抓包：发送端抓到发两次才是真重传。

6. 无监听端口：SYN → 立刻收到 **RST+ACK**（connect 快速失败，ECONNREFUSED）。防火墙 DROP：SYN 发出后**杳无音信，按 1s/2s/4s… 指数退避重传约 6 次**后 ETIMEDOUT。REJECT：与"无监听"形态相同（回 RST 或 ICMP port unreachable）——所以"立刻被拒"不能区分是没服务还是防火墙 REJECT，需登对端 `ss -lnt` 确认。

7. **接收端应用层**：接收缓冲满是因为应用不调（或来不及调）recv。网络和发送端都无辜——发送端还在尽职地发零窗口探测。下一步到接收端：`ss -tnp` 确认 Recv-Q 堆积，`gdb -p` / `strace -p` 查进程卡在哪（死锁、阻塞在别的 IO、事件循环饿死等）。

8. 发送侧：Nagle 算法（有未确认小段在途时攒批）、TCP_CORK、MSS 分段都会重排 send 与段的对应关系；接收侧：先后到达的多个段进入同一接收缓冲区，recv 一次尽量搬空。TCP_NODELAY 只禁了发送侧攒批，**接收侧累积依然存在**（且中间设备、GRO 也可能合并），所以消息边界必须由应用层协议（长度前缀/分隔符/定长）自己恢复。

9. 可见项：TCP 层全部行为（握手/重传/RTT/窗口/谁先断开）；ClientHello 中的 **SNI**（明文域名）；TLS 版本与密码套件协商；TLS 1.2 下的服务器**证书**（可现场检查过期/域名不匹配）；Alert 报文类型（定位握手失败原因）；流量时序与长度模式（心跳可辨）。解密流程：让 TLS 客户端把会话密钥写入 keylog 文件（`SSLKEYLOGFILE` 环境变量或 `SSL_CTX_set_keylog_callback`），Wireshark 在 TLS 协议首选项里指向该文件，即可解出 Application Data。前提是抓到了该连接的握手；现代 (EC)DHE/TLS1.3 部署无法再用服务器私钥事后解密（前向保密）。

10. LISTEN 态下 Recv-Q 是**当前全连接队列长度**、Send-Q 是**队列容量**：129>128 说明 accept 队列已满（应用 accept 不过来/卡死）。新客户端：握手包可能被服务端忽略（SYN 重传后超时），或在 `tcp_abort_on_overflow=1` 时直接收到 RST。客户端侧的体感是"时通时不通、压力越大越差"。

11. 路径上有 NAT/状态防火墙，其 conntrack 表项空闲超时约 5 分钟被回收——回收动作不通知任何一方，所以两端都保持 ESTABLISHED 幻觉（沉默死亡），下次发数据才被丢弃或 RST。对策：应用层心跳周期显著短于路径最小 NAT 超时（MQTT 就把 keepalive 设小，比如 60s 甚至 30s），并辅以 TCP keepalive 兜底；从抓包上验证：心跳开启后每个周期都有流量刷新表项，连接不再死。

12. 在 **eth0** 上抓。Windows→WSL2 的 localhost 访问是经 WSL 的端口转发代理进来的，进入 WSL2 时表现为从网关 IP（172.x.x.1）发往 eth0 的普通 TCP 连接，不经过 WSL2 的 lo；WSL2 的 lo 只承载 WSL2 内部的自连流量。

---

## 附：与已有笔记的衔接图

```
05_Linux基础与工具链/gcc_and_g++.md          编译、交叉编译、gdbserver 入门
            │
06_Linux系统编程/epoll并发服务器与TCP分帧.md  写出被抓包对象(18888 服务器)
04_通信协议/RS485_ModbusRTU_MQTT.md          写出被抓包对象(MQTT 客户端/broker)
            │
09_体系结构与调试/调试实战_用户态与内核态.md   gdb/strace/perf —— 主机与进程内视角
            │
09_体系结构与调试/网络抓包分析_tcpdump与Wireshark.md   ★本文 —— wire 视角
            │
            └→ 合并成完整排障闭环:
               现象 → ss 快照 → 抓包定位(网络层?应用层?) →
               网络层: 决策树(第七章) / 应用层: gdb+strace(调试文档)
```
