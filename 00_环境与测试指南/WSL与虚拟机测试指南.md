# WSL 与虚拟机测试指南

> 面向：Windows 11 + WSL2 环境下的嵌入式 Linux 学习者
> 目标：让仓库里 **每一类实验代码都有明确的、可落地的测试环境**，不再纠结"这段代码到底在哪跑"。
> 原则：**能在 WSL2 测的绝不开虚拟机，能在虚拟机测的绝不上真板子**——把宝贵的真板时间留给真正需要硬件的实验。

---

## 一、总览：实验类型 → 测试环境对照表（全文核心）

先记住一个大分界线：**代码是否需要"自己的内核"**。

- 用户态代码（普通 C 程序、系统调用、网络、多线程）只依赖 Linux 内核提供的**标准系统调用接口**，WSL2 的微软定制内核完全满足，直接测。
- 内核态代码（.ko 驱动模块）必须和**正在运行的内核版本严格匹配**才能编译加载，而 WSL2 没有配套的内核头文件包，所以内核/驱动实验必须换环境。

| 仓库目录 | 内容类型 | 推荐测试环境 | 理由 |
|---|---|---|---|
| 01_C语言与CPP | 纯用户态 C/C++ | **WSL2 直接测** | 只用到编译器和 libc，任何 Linux 都一样 |
| 02_算法 | 纯用户态代码 | **WSL2 直接测** | 同上，还能顺手用 valgrind/ASan 查内存问题 |
| 03_单片机与RTOS | STM32/FreeRTOS 裸机代码 | **必须真板子**（PC 上仅读代码/参考） | 依赖 Cortex-M 外设寄存器和中断向量表，PC 没有这些硬件；QEMU 虽有 STM32 机型但外设支持残缺，不推荐初学者折腾 |
| 04_通信协议/Modbus RTU | termios 串口用户态代码 | **WSL2 + socat 虚拟串口对**；接真设备时用 usbipd 透传 USB 串口 | termios API 是纯用户态接口，pty 伪终端能完整模拟串口读写行为 |
| 04_通信协议/MQTT | mosquitto C 客户端 | **WSL2 直接测**（本机起 broker） | 纯 TCP 网络程序，WSL2 有完整网络栈 |
| 05_Linux基础与工具链 | GCC/Make/CMake/Unity 单元测试 | **WSL2 直接测** | 构建系统与单元测试全是用户态工具 |
| 06_Linux系统编程 | 文件IO/进程/线程/epoll/共享内存/TCP/UDP/inotify/unix socket/supervisor | **WSL2 直接测** | 全部是标准 POSIX/Linux 系统调用；串口练习用 socat；systemd 练习在 WSL2 开启 systemd 后可测 |
| 07_Linux内核与驱动 | 字符设备/中断按键/I2C(SHT30)/SPI/misc/sysfs/input/mmap 驱动 | **Ubuntu 虚拟机（入门首选）或 QEMU ARM64（进阶）**；涉及真实外设时序时才需真板 | WSL2 无法编译加载自定义 .ko（原因见第三章）；虚拟机里用 gpio-mockup/i2c-stub 可模拟大部分"假硬件" |
| 08_UBoot与系统构建 | U-Boot 命令/内核编译/BusyBox rootfs/Buildroot/Yocto | **QEMU ARM64**（U-Boot、内核、BusyBox、Buildroot 全流程可跑）；Yocto 编译在大磁盘的 WSL2 或 VM 里做 | QEMU 的 virt 机型是官方支持最好的 ARM64 虚拟平台，U-Boot/内核都有现成 defconfig；烧写 eMMC/SPI Flash 这类操作才需要真板 |
| 09_体系结构与调试 | gdb/coredump/gdbserver/valgrind/ASan + 内核 oops/ftrace | 用户态部分 **WSL2**；gdbserver 远程调试与内核 oops/ftrace 用 **QEMU ARM64 或 Ubuntu VM** | coredump/valgrind/ASan 都是用户态工具；ftrace 和 oops 需要能自由折腾的内核，WSL2 内核不适合当"实验品" |
| 10_应用项目实战/temperature_monitor | 读文件模拟传感器的 C 应用 | **WSL2 直接测**；交叉编译产物放进 **QEMU ARM64** 验证 | 本身是用户态程序；它的"交叉编译 + 目标板运行"正好用 QEMU 演练完整交付流程 |

一句话总结：

- **WSL2**：01、02、04、05、06、09（用户态部分）、10 —— 覆盖仓库 70% 以上内容，日常主力。
- **Ubuntu 虚拟机**：07 驱动开发入门（本机内核模块 + 模拟硬件）。
- **QEMU ARM64**：07 进阶（交叉编译 .ko）、08 全部、09 的 gdbserver/内核调试。
- **真板子**：03 全部；07/08 中涉及真实外设电气特性、烧写、引脚的部分。

---

## 二、WSL2 作为主力用户态实验场

### 2.1 环境一次性配齐

打开 WSL2（Ubuntu），一次装齐本仓库用户态实验需要的所有工具：

```bash
sudo apt update && sudo apt upgrade -y

# 编译与构建
sudo apt install -y build-essential gdb cmake git make pkg-config

# 内存/线程调试
sudo apt install -y valgrind

# 静态分析与格式化（clang-tidy / clang-format）
sudo apt install -y clang clang-tools clang-tidy clang-format

# MQTT：broker + 命令行客户端 + C 开发库
sudo apt install -y mosquitto mosquitto-clients libmosquitto-dev

# Modbus：libmodbus 开发库（自己用 termios 实现时可作对照参考）
sudo apt install -y libmodbus-dev

# 虚拟串口 / 网络调试瑞士军刀
sudo apt install -y socat

# CAN 工具（candump/cansend 等，配合 vcan 用）
sudo apt install -y can-utils

# 其他实用工具
sudo apt install -y dos2unix tree htop strace ltrace net-tools tcpdump
```

**为什么一次装齐**：apt 安装是幂等的（重复执行无害），把命令固化下来，重装 WSL 发行版时 5 分钟恢复环境。建议把这段存成 `setup.sh` 放在仓库里。

验证关键工具：

```bash
gcc --version && gdb --version | head -1 && valgrind --version && cmake --version | head -1
mosquitto -h | head -1
socat -V | head -1
```

### 2.2 多终端技巧：测 TCP/UDP 服务器必备

网络编程练习（06 的 TCP/UDP/epoll 服务器）至少要两个终端：一个跑服务器，一个当客户端。epoll 并发服务器更要三四个客户端同时压。

**方法一：Windows Terminal 分屏（推荐）**

| 快捷键 | 作用 |
|---|---|
| `Alt+Shift+D` | 自动方向分屏（新窗格同为 WSL） |
| `Alt+Shift+-` | 水平分屏 |
| `Alt+Shift+=` | 垂直分屏 |
| `Alt+方向键` | 在窗格间切换 |
| `Ctrl+Shift+W` | 关闭当前窗格 |

**方法二：tmux（SSH 到虚拟机/真板时同样好用，值得早学）**

```bash
sudo apt install -y tmux
tmux                     # 进入 tmux
# Ctrl+B 然后按 %   → 左右分屏
# Ctrl+B 然后按 "   → 上下分屏
# Ctrl+B 然后按 方向键 → 切换窗格
# Ctrl+B 然后按 d   → 脱离会话（程序继续跑）
tmux attach              # 重新接回
```

**典型工作流**（epoll 服务器）：

```bash
# 窗格1：起服务器
./epoll_server 8888

# 窗格2/3/4：多个客户端并发连接
nc 127.0.0.1 8888
# 或者用循环快速制造 100 个连接测试 epoll 的并发处理
for i in $(seq 1 100); do (echo "hello $i" | nc -q1 127.0.0.1 8888 &) ; done
```

### 2.3 没有真串口怎么办：socat 虚拟串口对（pty）

**原理**：termios API 操作的是"终端设备"，而 Linux 的 pty（伪终端）与真实串口走同一套 tty 子系统、同一套 termios 接口。`socat` 可以创建一对互连的 pty——一端写入的数据从另一端读出，完美模拟"串口线两端各接一个程序"的场景。**你的 termios 代码不需要任何修改**，只是打开的设备路径从 `/dev/ttyUSB0` 换成 pty 路径。

**第一步：创建虚拟串口对**（终端 1，保持运行）

```bash
socat -d -d pty,raw,echo=0,link=/tmp/ttyV0 pty,raw,echo=0,link=/tmp/ttyV1
```

参数解释：
- `-d -d`：打印调试信息，会显示实际分配的 pty 设备（如 `/dev/pts/3` 和 `/dev/pts/4`）
- `pty`：创建一个伪终端
- `raw`：原始模式，不做行缓冲和特殊字符处理（模拟串口的裸字节流）
- `echo=0`：关闭回显（否则你写进去的字节会被弹回来，造成"自问自答"假象）
- `link=/tmp/ttyV0`：创建固定名字的符号链接，避免每次 pts 编号变化

**第二步：两端各接一个程序测试**（终端 2、3）

```bash
# 终端2：你的 termios 串口程序打开一端
./uart_test /tmp/ttyV0

# 终端3：用 socat 当"对端设备"，把键盘输入发过去
socat - /tmp/ttyV1
# 或者发送十六进制数据（测 Modbus RTU 帧很有用）
echo -ne '\x01\x03\x00\x00\x00\x02\xC4\x0B' > /tmp/ttyV1
# 抓对端吐出来的字节（十六进制显示）
cat /tmp/ttyV1 | xxd
```

**测 Modbus RTU 主从**：主机程序打开 `/tmp/ttyV0`，从机程序（或模拟器）打开 `/tmp/ttyV1`，一对 pty 就是一条"485 总线"：

```bash
# 终端2：Modbus 从机（自己实现的，或 pip 装 pymodbus 快速搭一个从站作陪练）
./modbus_slave /tmp/ttyV1

# 终端3：Modbus 主机发读保持寄存器请求
./modbus_master /tmp/ttyV0
```

**pty 与真串口的差异**（心里要有数）：
- pty 没有真实波特率——`cfsetispeed()` 调用会成功但不产生实际限速，所以**波特率配置错误在 pty 上测不出来**，要留到真板/真 USB 串口验证。
- pty 没有硬件流控（RTS/CTS）、没有奇偶校验错、没有电气层面的噪声——帧超时、CRC 容错逻辑只能构造错误数据来测。

### 2.4 CAN 练习：vcan 虚拟 CAN 接口

Linux 的 SocketCAN 框架提供 `vcan`（虚拟 CAN）内核模块，行为等同一条没有物理收发器的 CAN 总线。

**标准用法**（在支持 vcan 的内核上）：

```bash
sudo modprobe vcan                          # 加载虚拟CAN模块
sudo ip link add dev vcan0 type vcan        # 创建 vcan0 接口
sudo ip link set up vcan0                   # 启用
ip link show vcan0                          # 确认 UP

# 终端1：监听总线
candump vcan0

# 终端2：发一帧（ID=0x123，数据 DE AD BE EF）
cansend vcan0 123#DEADBEEF
```

**先检查你的 WSL2 内核是否带 vcan**：

```bash
# WSL2 内核开启了 IKCONFIG，可直接查编译配置
zcat /proc/config.gz | grep -E 'CONFIG_CAN=|CONFIG_CAN_VCAN'
# 期望看到 CONFIG_CAN=y/m 和 CONFIG_CAN_VCAN=y/m
# 直接试也行：
sudo modprobe vcan && echo OK || echo "内核不支持 vcan 模块"
```

微软的 WSL2 内核默认配置**多数版本不带 CAN 子系统**（`modprobe vcan` 会报 "module not found"，因为 `/lib/modules/$(uname -r)` 目录根本不存在）。两条出路：

- **办法一（推荐）**：CAN 练习挪到 Ubuntu 虚拟机做。标准 Ubuntu 内核自带 vcan 模块，上面的命令原样可用，零折腾。
- **办法二（进阶，仅给思路）**：自己编译 WSL2 内核并开启 CAN 配置。微软开源了 WSL2 内核源码：<https://github.com/microsoft/WSL2-Linux-Kernel>。大致流程是 clone 源码 → 在 `Microsoft/config-wsl` 基础上 `menuconfig` 打开 `CONFIG_CAN/CONFIG_CAN_VCAN` → `make -j$(nproc)` → 在 Windows 侧 `%USERPROFILE%\.wslconfig` 里用 `kernel=` 指向编译出的 bzImage → `wsl --shutdown` 重启。可行但维护成本高（每次 WSL 内核更新都要重编），**只为 vcan 不值得，学到自编内核章节时再顺手做**。

### 2.5 MQTT：本机 broker + C 客户端闭环

**第一步：启动 mosquitto broker**

```bash
# 方式A：systemd 托管（需先按 2.7 节开启 systemd）
sudo systemctl enable --now mosquitto
systemctl status mosquitto

# 方式B：前台直接跑（-v 打印所有收发消息，学习期强烈推荐，能看清协议交互）
mosquitto -v
```

**第二步：命令行 pub/sub 验证 broker 正常**

```bash
# 终端1：订阅
mosquitto_sub -h 127.0.0.1 -t "sensors/temp" -v

# 终端2：发布
mosquitto_pub -h 127.0.0.1 -t "sensors/temp" -m "25.6"
# 终端1 应立刻打印: sensors/temp 25.6
```

**第三步：编译你的 C 客户端**

```bash
# 关键是链接 libmosquitto（头文件 mosquitto.h 由 libmosquitto-dev 提供）
gcc mqtt_client.c -o mqtt_client -lmosquitto

# CMake 写法
# target_link_libraries(mqtt_client PRIVATE mosquitto)

./mqtt_client   # 用 mosquitto_sub 当观察者验证你的程序确实发出了消息
```

**为什么这样测就够了**：MQTT 是纯 TCP 应用层协议，客户端代码不关心 broker 在本机还是在云端。本机闭环验证逻辑正确后，把 `-h` 换成任意公网 broker（如自建服务器）即可，代码零修改。

### 2.6 真实 USB 串口透传进 WSL2：usbipd-win

将来接开发板（调试串口、USB 转 TTL、DAP 调试器）时，需要把 Windows 上的 USB 设备"借"给 WSL2。官方方案是 **usbipd-win**（基于 USB/IP 协议）。

**第一步：Windows 侧安装**（PowerShell，管理员）

```powershell
winget install --interactive --exact dorssel.usbipd-win
# 安装后重开终端使 usbipd 命令生效
```

**第二步：查看并共享设备**（PowerShell，管理员）

```powershell
usbipd list
# 输出类似：
# BUSID  VID:PID    DEVICE                     STATE
# 4-2    1a86:7523  USB-SERIAL CH340 (COM5)    Not shared

# 首次共享该设备（每个设备只需一次，需管理员）
usbipd bind --busid 4-2
```

**第三步：附加到 WSL**（普通 PowerShell 即可，需 WSL 正在运行）

```powershell
usbipd attach --wsl --busid 4-2
```

**第四步：WSL 内验证**

```bash
lsusb                      # 应能看到 1a86:7523 QinHeng CH340
dmesg | tail -20           # 应有 "ch341-uart converter now attached to ttyUSB0"
ls -l /dev/ttyUSB0

# 加入 dialout 组免 sudo 访问串口（重新登录 shell 生效）
sudo usermod -aG dialout $USER

# 直接用你的 termios 程序打开真串口——和 socat 练习时只差一个设备路径
./uart_test /dev/ttyUSB0
```

**用完归还给 Windows**：

```powershell
usbipd detach --busid 4-2
```

注意事项：
- WSL2 内核 5.10.60.1 之后已内置 USB/IP 客户端和常见 USB 转串芯片驱动（CH340/CP210x/FTDI）。如果 attach 后 `/dev/ttyUSB0` 不出现，先 `wsl --update` 升级内核再试。
- attach 期间该设备在 Windows 侧不可用（COM5 会消失），detach 后恢复——这是"独占借用"，不是共享。
- 拔插设备后 BUSID 可能变化，重新 `usbipd list` 确认。

### 2.7 WSL2 的三个经典坑

**坑一：代码放在 /mnt/e 下编译慢且权限位失真**

`/mnt/e` 是通过 9P 协议访问的 Windows 文件系统（NTFS），跨系统调用开销大：大项目编译可能慢 5~10 倍；NTFS 没有 Unix 权限位，`chmod +x` 不生效或全员 777，git 会误报权限变更，configure 脚本可能行为异常。

**正确姿势：代码进 WSL 自己的 ext4 文件系统（~ 目录下）再编译**：

```bash
# 方案A：从 Windows 目录同步进来（保留一份 Windows 侧原稿时用）
rsync -av --exclude '.git' /mnt/e/vscode-file/mimopro/ ~/mimopro/

# 方案B（更推荐）：直接 git clone 到 WSL 里，两边各自是独立工作区
cd ~ && git clone <你的仓库地址> mimopro

# 之后所有编译/测试都在 ~/mimopro 下进行
# VS Code 用 "WSL: Connect to WSL" 打开 ~/mimopro，体验与本地无异
```

**坑二：CRLF 换行符导致脚本莫名报错**

Windows 编辑器保存的文件行尾是 `\r\n`，bash 会把 `\r` 当作命令的一部分，产生诸如 `/bin/bash^M: bad interpreter`、`command not found\r` 的报错。

```bash
# 一次性修复单个文件
sudo apt install -y dos2unix
dos2unix build.sh

# 根治：让 git 在检出时不做 CRLF 转换（Linux 侧仓库统一 LF）
git config --global core.autocrlf input

# 项目级根治：仓库根目录放 .gitattributes
# * text=auto eol=lf
```

**坑三：systemd 默认关闭，systemctl/journalctl 用不了**

06 章有 daemon/systemd 练习（写 unit 文件、journalctl 查日志），WSL2 **开启 systemd 后这些练习完全可测**：

```bash
# WSL 内编辑 /etc/wsl.conf，加入：
sudo tee /etc/wsl.conf > /dev/null <<'EOF'
[boot]
systemd=true
EOF
```

```powershell
# Windows 侧重启 WSL 生效
wsl --shutdown
# 重新打开 WSL 终端后验证：
# systemctl list-units --type=service | head
```

之后即可完整练习：把自己的服务写成 `/etc/systemd/system/myapp.service` → `sudo systemctl daemon-reload` → `systemctl start/enable` → `journalctl -u myapp -f`。

---

## 三、WSL2 测不了内核/驱动实验：原因与两条出路

### 3.1 为什么 WSL2 插不了自定义 .ko

编译内核模块必须有**与正在运行的内核完全同版本**的内核头文件和构建脚本（即 `linux-headers-$(uname -r)` 包）。在标准 Ubuntu 上这是一条 apt 命令的事；但 WSL2 的内核是**微软定制的**（`uname -r` 会显示类似 `5.15.167.4-microsoft-standard-WSL2`），Ubuntu/Debian 的软件仓库里**不存在**对应的 headers 包：

```bash
uname -r
# 5.15.167.4-microsoft-standard-WSL2
sudo apt install linux-headers-$(uname -r)
# E: Unable to locate package linux-headers-5.15.167.4-microsoft-standard-WSL2
```

理论上可以从 microsoft/WSL2-Linux-Kernel 仓库下载**完全对应版本**的源码自己编译出 headers（甚至整个内核）来编 .ko，但：内核版本随 `wsl --update` 漂移、每次都要重新对齐源码、微软配置裁剪激进（很多驱动子系统直接没编）——**为了学驱动而维护一套自编 WSL2 内核，得不偿失**。驱动实验请走下面两条路。

### 3.2 出路 A（推荐入门）：VirtualBox/VMware 装 Ubuntu Server 虚拟机

一台 Ubuntu Server 24.04 LTS 虚拟机（无桌面，省资源，2 核 4G 内存 40G 磁盘足够），拥有**标准发行版内核 + 完整 headers + 全部内核模块**，是本机内核模块开发的理想环境。装好后用 SSH 从 Windows Terminal 连进去操作，体验与 WSL 无异：

```powershell
# Windows 侧（假设 VM 网络为 NAT + 端口转发，或桥接后直接用 VM 的 IP）
ssh user@192.168.x.x
```

#### 3.2.1 内核模块开发环境与 hello.ko 完整流程

```bash
# 一条命令装齐：编译器 + 当前内核的头文件
sudo apt update
sudo apt install -y build-essential linux-headers-$(uname -r)

# 确认 headers 就位（这是 WSL2 做不到的一步）
ls /lib/modules/$(uname -r)/build
```

最小模块 `hello.c`：

```c
#include <linux/init.h>
#include <linux/module.h>

static int __init hello_init(void)
{
    pr_info("hello: module loaded\n");
    return 0;
}

static void __exit hello_exit(void)
{
    pr_info("hello: module unloaded\n");
}

module_init(hello_init);
module_exit(hello_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("you");
MODULE_DESCRIPTION("minimal hello module");
```

配套 `Makefile`（注意命令行前必须是 **Tab**，不是空格）：

```makefile
obj-m += hello.o

KDIR := /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
```

完整编译-加载-观察-卸载闭环：

```bash
make                       # 产出 hello.ko
modinfo hello.ko           # 查看模块元信息
sudo insmod hello.ko       # 加载
sudo dmesg | tail -3       # 看到 "hello: module loaded"
lsmod | grep hello         # 确认在内核中
sudo rmmod hello           # 卸载
sudo dmesg | tail -3       # 看到 "hello: module unloaded"
```

07 章里**不依赖真实硬件**的驱动全部可以在这台 VM 里测：字符设备（自己 register_chrdev）、misc 设备、sysfs 属性文件、input 子系统（虚拟按键上报）、等待队列、内核定时器、mmap 映射内核缓冲区——它们操作的都是内核软件框架，不碰任何物理外设。

#### 3.2.2 没有真实 GPIO：gpio-mockup 模拟 GPIO 控制器

`gpio-mockup` 是内核自带的**假 GPIO 控制器**，专为测试 GPIO 驱动框架设计，还支持通过 debugfs 从用户态"拨动"输入引脚——正好用来给"中断按键驱动"喂中断。

```bash
# 先确认内核编了这个模块（Ubuntu 标准内核为 m）
grep CONFIG_GPIO_MOCKUP /boot/config-$(uname -r)
# CONFIG_GPIO_MOCKUP=m  → 可用

# 加载：创建 1 个含 8 条线的假 GPIO 芯片（-1 表示动态分配基号）
sudo modprobe gpio-mockup gpio_mockup_ranges=-1,8

# 用 libgpiod 工具观察（没有则 sudo apt install -y gpiod）
gpiodetect
# gpiochip0 [gpio-mockup-A] (8 lines)

# 挂 debugfs 后可以从用户态改变某条线的输入电平
sudo mount -t debugfs none /sys/kernel/debug 2>/dev/null
ls /sys/kernel/debug/gpio-mockup/
# 把 gpio-mockup-A 芯片的 0 号线拉高（模拟按键按下）→ 触发你驱动里注册的中断
echo 1 | sudo tee "/sys/kernel/debug/gpio-mockup/gpiochip0/0"
echo 0 | sudo tee "/sys/kernel/debug/gpio-mockup/gpiochip0/0"
```

你的按键驱动把 `gpiod_to_irq()` 拿到的中断号注册好后，用上面的 echo 制造上升/下降沿，`dmesg` 里就能看到中断处理函数被调用——**整个 GPIO 中断驱动框架（申请 GPIO、转 IRQ、注册 ISR、防抖、上报 input 事件）在无硬件条件下完整闭环**。

#### 3.2.3 没有真实 I2C 器件：i2c-stub 模拟 I2C 从设备

`i2c-stub` 创建一个假的 I2C 适配器，其上"挂"着你指定地址的假芯片，它会记住写入的寄存器值并在读取时返回——足以测试 SHT30 驱动的 probe、寄存器读写路径（但**不会模拟 SHT30 的真实测量行为**，返回值是你自己预先写进去的）。

```bash
grep CONFIG_I2C_STUB /boot/config-$(uname -r)     # =m 即可用

# 创建地址 0x44 的假芯片（SHT30 默认地址）
sudo modprobe i2c-stub chip_addr=0x44

sudo apt install -y i2c-tools
i2cdetect -l                     # 找到 "SMBus stub driver" 的总线号，假设是 i2c-5
sudo i2cdetect -y 5              # 0x44 处应显示 44

# 用户态直接预置/读取寄存器，验证总线通路
sudo i2cset -y 5 0x44 0x00 0x61 0x2b i    # 向假芯片写数据
sudo i2cget -y 5 0x44 0x00                # 读回

# 让你的 SHT30 驱动绑定到这个假设备（运行时 instantiate，无需设备树）
sudo insmod sht30_drv.ko
echo sht30 0x44 | sudo tee /sys/bus/i2c/devices/i2c-5/new_device
dmesg | tail   # 应看到你驱动的 probe 被调用
```

**能测什么 / 不能测什么**：i2c-stub 能验证驱动的注册、匹配、probe、smbus/i2c 传输调用路径是否正确；但 SHT30 的时钟拉伸、测量延时、CRC 校验行为它模拟不了——这部分逻辑留到真板 + 真传感器验证。这正是分层测试的思想：**框架逻辑在模拟环境测干净，硬件时序问题到真机上就只剩很小的排查面**。

#### 3.2.4 通用技巧：查内核 CONFIG 的三种方法

```bash
# 方法1：发行版内核的配置文件（Ubuntu/Debian）
grep CONFIG_GPIO_MOCKUP /boot/config-$(uname -r)

# 方法2：内核自带压缩配置（需 CONFIG_IKCONFIG_PROC=y，WSL2 内核就是这种）
zcat /proc/config.gz | grep CONFIG_CAN

# 方法3：直接找模块文件
find /lib/modules/$(uname -r) -name 'gpio-mockup*'
```

### 3.3 出路 B（进阶，最贴近真实嵌入式）：QEMU aarch64 全流程实验

这是**最有含金量的一节**：亲手走一遍"交叉工具链 → 编内核 → 做根文件系统 → 启动"的完整链路，这就是嵌入式 Linux 工程师日常工作的骨架。QEMU 的 `virt` 机型是内核和 U-Boot 官方长期支持的虚拟 ARM64 平台，不需要任何真实开发板。

以下步骤可以在 Ubuntu VM 里做，也可以直接在 WSL2 里做（**QEMU 是用户态程序，模拟出来的虚拟机里跑的是你自己编译的内核，与 WSL2 内核无关**——所以 WSL2 反而是跑 QEMU 的合格宿主）。

#### 3.3.1 安装 QEMU 与交叉工具链

```bash
sudo apt update
sudo apt install -y qemu-system-arm gcc-aarch64-linux-gnu \
    flex bison libssl-dev libelf-dev bc libncurses-dev cpio

# 验证
qemu-system-aarch64 --version
aarch64-linux-gnu-gcc --version | head -1
```

`qemu-system-arm` 这个包在 Ubuntu 上同时提供 `qemu-system-aarch64` 可执行文件；交叉编译器前缀是 `aarch64-linux-gnu-`。

#### 3.3.2 编译 ARM64 内核 Image

```bash
mkdir -p ~/qemu-lab && cd ~/qemu-lab

# 下载 LTS 内核源码（版本号可换成 kernel.org 上最新的 6.6.x）
wget https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.6.30.tar.xz
tar xf linux-6.6.30.tar.xz && cd linux-6.6.30

# defconfig 是 arm64 的默认配置，对 QEMU virt 机型开箱即用
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- defconfig

# 编译（半小时级别，视机器性能）
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j$(nproc) Image

ls -lh arch/arm64/boot/Image    # 内核镜像产物
```

为什么是 `ARCH=arm64` + `CROSS_COMPILE=aarch64-linux-gnu-`：前者告诉内核构建系统目标架构（选择 arch/arm64 下的代码和配置），后者是交叉编译器前缀（构建系统会调用 `aarch64-linux-gnu-gcc`）。**这两个变量将来在任何嵌入式项目里都会反复出现。**

#### 3.3.3 BusyBox 静态编译制作 initramfs

initramfs 是内核启动后挂载的第一个（内存中的）根文件系统。用静态链接的 BusyBox 做一个最小系统——静态链接是为了**不必往根文件系统里塞一堆动态库**，一个二进制搞定所有基本命令。

```bash
cd ~/qemu-lab
wget https://busybox.net/downloads/busybox-1.36.1.tar.bz2
tar xf busybox-1.36.1.tar.bz2 && cd busybox-1.36.1

make defconfig
# 打开静态链接选项（等价于 menuconfig 里 Settings → Build static binary）
sed -i 's/^# CONFIG_STATIC is not set/CONFIG_STATIC=y/' .config

make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j$(nproc)
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- install
# 产物在 _install/ 目录：bin/ sbin/ usr/ 以及一堆指向 busybox 的符号链接

file _install/bin/busybox
# ELF 64-bit LSB executable, ARM aarch64, statically linked  ← 必须是 statically linked
```

组装 initramfs：

```bash
cd ~/qemu-lab
mkdir -p rootfs && cd rootfs
cp -a ../busybox-1.36.1/_install/* .
mkdir -p proc sys dev etc

# init 是内核启动后执行的第一个用户态程序（PID 1）
cat > init <<'EOF'
#!/bin/sh
mount -t proc  none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev
echo
echo "=== Welcome to your hand-made ARM64 Linux ==="
echo
exec /bin/sh
EOF
chmod +x init

# 打包成内核认识的 cpio(newc) 格式并压缩
find . -print0 | cpio --null -ov --format=newc | gzip -9 > ../initramfs.cpio.gz
cd .. && ls -lh initramfs.cpio.gz
```

#### 3.3.4 启动！qemu-system-aarch64 命令逐参数解释

```bash
cd ~/qemu-lab
qemu-system-aarch64 \
    -M virt \
    -cpu cortex-a53 \
    -smp 2 \
    -m 512M \
    -kernel linux-6.6.30/arch/arm64/boot/Image \
    -initrd initramfs.cpio.gz \
    -append "console=ttyAMA0 rdinit=/init" \
    -nographic
```

| 参数 | 含义 | 为什么这么选 |
|---|---|---|
| `-M virt` | 机型（Machine）为 virt | QEMU 专为虚拟化设计的 ARM 平台，无真实原型机包袱，内核/U-Boot 官方支持最好 |
| `-cpu cortex-a53` | 模拟 Cortex-A53 核心 | 嵌入式最常见的 ARM64 核（树莓派3、i.MX8、全志 H 系列都是它） |
| `-smp 2` | 2 个 CPU 核 | 顺便能观察 SMP 启动日志，测多线程程序 |
| `-m 512M` | 内存 512MB | 最小系统绰绰有余 |
| `-kernel` | 直接加载内核镜像 | QEMU 内置 bootloader 功能，跳过引导环节直接启动内核（学 U-Boot 时才换成 -bios） |
| `-initrd` | 指定 initramfs | 内核挂它当根文件系统 |
| `-append` | 内核命令行参数 | `console=ttyAMA0`：virt 机型的串口是 PL011（ttyAMA0），控制台输出到它；`rdinit=/init`：指定 initramfs 里的 init 程序路径 |
| `-nographic` | 不开图形窗口 | 串口重定向到当前终端——这正是嵌入式开发的日常形态（串口控制台） |

启动成功后你会看到内核日志滚过，最后出现 `=== Welcome to your hand-made ARM64 Linux ===` 和 `#` 提示符。试试 `uname -a`（显示 aarch64 和你编的 6.6.30）、`cat /proc/cpuinfo`。

**退出 QEMU：按 `Ctrl+A`，松开，再按 `X`**（-nographic 模式下的逃逸键）。

#### 3.3.5 进阶一：交叉编译自己的 .ko 放进 initramfs 加载

这就是 07 章驱动在"目标板"上的完整交付流程——只是目标板换成了 QEMU。

```bash
# 1. 先为模块编译准备内核树（Image 编译时已顺带完成大部分）
cd ~/qemu-lab/linux-6.6.30
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules_prepare

# 2. 交叉编译模块（hello.c 同 3.2.1，Makefile 的 KDIR 指向这棵内核源码树）
cd ~/qemu-lab/hello_mod
make -C ~/qemu-lab/linux-6.6.30 M=$(pwd) \
     ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules
file hello.ko    # ELF 64-bit ... ARM aarch64  ← 确认是 ARM64 产物

# 3. 塞进 initramfs 重新打包
cp hello.ko ~/qemu-lab/rootfs/
cd ~/qemu-lab/rootfs
find . -print0 | cpio --null -ov --format=newc | gzip -9 > ../initramfs.cpio.gz

# 4. 重新启动 QEMU（同 3.3.4 命令），在虚拟机里加载
# / # insmod /hello.ko
# / # dmesg | tail -2        ← hello: module loaded
# / # rmmod hello
```

**关键认知**：.ko 必须用**目标机内核的同一棵源码树**编译——这里 QEMU 里跑的内核就是你编的 6.6.30，所以模块用这棵树编就能加载。这与 3.1 节 WSL2 的困境形成对照：WSL2 你拿不到与运行内核精确对应的树。

#### 3.3.6 进阶二：-s -S 配合 gdb 调试内核

```bash
# 内核需要调试信息：menuconfig → Kernel hacking → 开启 CONFIG_DEBUG_INFO_DWARF5，重编
# 启动命令追加两个参数：
qemu-system-aarch64 -M virt -cpu cortex-a53 -m 512M \
    -kernel linux-6.6.30/arch/arm64/boot/Image \
    -initrd initramfs.cpio.gz \
    -append "console=ttyAMA0 rdinit=/init nokaslr" \
    -nographic -s -S
```

- `-s`：在 1234 端口开 gdb 调试服务（`-gdb tcp::1234` 的缩写）
- `-S`：启动后**先冻结 CPU**，等 gdb 连上并下达继续命令才开始跑
- `nokaslr`：关闭内核地址随机化，否则 gdb 的符号地址对不上实际加载地址

另开终端：

```bash
sudo apt install -y gdb-multiarch
gdb-multiarch ~/qemu-lab/linux-6.6.30/vmlinux
(gdb) target remote :1234
(gdb) b start_kernel          # 在内核 C 入口下断点
(gdb) c                       # QEMU 里的 CPU 开始跑，命中断点
(gdb) bt                      # 看内核启动早期的调用栈
```

能单步内核启动流程——这是**任何真板 JTAG 调试器都要花钱才能给你的能力**，QEMU 免费提供。

#### 3.3.7 进阶三：U-Boot 也能在 QEMU virt 上跑

08 章的 U-Boot 命令练习（printenv/setenv/bootm/loadb 等）不需要真板：

```bash
cd ~/qemu-lab
git clone --depth 1 https://source.denx.de/u-boot/u-boot.git
cd u-boot
make qemu_arm64_defconfig                          # 官方自带 QEMU virt 配置
make CROSS_COMPILE=aarch64-linux-gnu- -j$(nproc)

# 用 -bios 让 QEMU 从 U-Boot 引导（而不是 -kernel 直接跳内核）
qemu-system-aarch64 -M virt -cpu cortex-a53 -m 512M \
    -nographic -bios u-boot.bin
```

几秒后出现 `=>` 提示符，即 U-Boot 命令行。练习：

```text
=> printenv                 # 查看环境变量
=> setenv myvar hello ; printenv myvar
=> bdinfo                   # 板级信息（内存布局、设备树地址）
=> help booti               # ARM64 启动内核的命令
```

进一步可以把内核 Image 和 initramfs 通过 `-device loader` 或 virtio 磁盘喂给 U-Boot，练习手动 `booti` 引导内核——完整复现"真板上 U-Boot 加载内核"的流程。

### 3.4 三条路线能测什么：对照表

| 实验内容 | Ubuntu VM（本机内核） | QEMU ARM64（自编内核） | 真板 |
|---|---|---|---|
| hello.ko / 字符设备 / misc / sysfs | ✅ 最快路径 | ✅（多一步交叉编译） | ✅ |
| GPIO 中断按键驱动 | ✅ gpio-mockup 模拟 | ✅（需在内核开 GPIO_MOCKUP） | ✅ 真按键真电平 |
| I2C SHT30 驱动 | ⚠️ i2c-stub 只测框架路径 | ⚠️ 同左 | ✅ 真传感器数据/时序 |
| SPI 设备驱动 | ⚠️ 缺好用的通用模拟器，主要靠 spidev 读代码 | ⚠️ 同左 | ✅ |
| 设备树（DTS）修改与匹配 | ❌ x86 无设备树 | ✅ virt 机型有完整 DTB，可 dump 可改 | ✅ |
| U-Boot 命令 / 引导流程 | ❌ | ✅ qemu_arm64_defconfig | ✅ |
| 内核编译 / BusyBox / Buildroot | ✅ 可编译（产物给 QEMU 用） | ✅ 运行验证 | ✅ |
| 交叉编译 + gdbserver 远程调试 | ⚠️ 无 ARM 环境 | ✅ 完整演练 | ✅ |
| 内核 oops 分析 / ftrace | ✅（敢折腾就行） | ✅ 更安全（崩了重启秒级） | ✅ |
| 烧写 eMMC/SPI Flash、引脚复用、电气时序 | ❌ | ❌ | ✅ 只能真板 |

结论：**VM 负责"快"（本机内核模块秒级迭代），QEMU 负责"真"（完整交叉链路），真板负责"硬"（电气与外设）**。

---

## 四、调试工具在各环境的可用性速查

### 4.1 速查表

| 工具 | WSL2 (x86_64) | Ubuntu VM (x86_64) | QEMU ARM64 目标机 | 说明 |
|---|---|---|---|---|
| gdb | ✅ | ✅ | ✅（板端 gdbserver + 主机 gdb-multiarch） | 远程调试见 4.2 |
| valgrind | ✅ | ✅ | ⚠️ 官方支持 arm64，但要为目标编译/安装，BusyBox 最小系统里通常没有；QEMU 系统模拟下运行奇慢 | 内存检查尽量在 x86_64 上先做 |
| ASan (`-fsanitize=address`) | ✅ | ✅ | ✅ gcc-aarch64 支持，交叉编译时加 `-fsanitize=address -static-libasan` | 比 valgrind 快 10 倍且支持交叉场景，嵌入式侧首选 |
| TSan (`-fsanitize=thread`) | ✅ | ✅ | ✅ 仅 64 位平台（arm64 支持，armv7 32 位不支持） | 数据竞争检测 |
| UBSan (`-fsanitize=undefined`) | ✅ | ✅ | ✅ | 开销极小，建议测试构建常开 |
| strace / ltrace | ✅ | ✅ | ⚠️ 需交叉编译或 Buildroot 勾选 | 系统调用追踪 |
| perf / ftrace | ⚠️ WSL2 内核部分事件缺失 | ✅ | ✅ 自编内核可全开 | 内核观测在 VM/QEMU 做 |
| coredump | ⚠️ 需改 core_pattern（见 4.3） | ✅ | ✅ | |

**实践策略**：内存错误、数据竞争这类**平台无关的逻辑 bug，先在 WSL2 x86_64 上用 ASan/valgrind 抓干净**，再交叉编译到 ARM——不要把宝贵的目标机调试时间浪费在本可以在主机上发现的问题上。

### 4.2 gdbserver 远程调试实战：QEMU 场景演练

这是嵌入式调试的标准姿势（真板上完全一样，只是 IP 不同）。目标：主机 gdb 带着源码和符号，目标机只跑一个轻量 gdbserver。

**第一步：交叉编译被调程序（带调试信息）和 gdbserver 进 initramfs**

```bash
# 被调程序：-g 保留调试信息，-static 免去目标机上找动态库的麻烦
aarch64-linux-gnu-gcc -g -O0 -static -o myapp myapp.c
cp myapp ~/qemu-lab/rootfs/

# gdbserver：Ubuntu 的 gdb-multiarch 包不含 arm64 gdbserver，
# 简单起见用 Buildroot/静态编译获取，或从 Ubuntu ports 的 arm64 gdb 包里提取。
# Buildroot 用户：make menuconfig → Target packages → Debugging → gdb → gdbserver
cp gdbserver ~/qemu-lab/rootfs/
cd ~/qemu-lab/rootfs && find . -print0 | cpio --null -ov --format=newc | gzip -9 > ../initramfs.cpio.gz
```

**第二步：QEMU 启动时把目标机端口转发出来**

```bash
qemu-system-aarch64 -M virt -cpu cortex-a53 -m 512M \
    -kernel linux-6.6.30/arch/arm64/boot/Image \
    -initrd initramfs.cpio.gz \
    -append "console=ttyAMA0 rdinit=/init" \
    -nographic \
    -netdev user,id=n0,hostfwd=tcp::12345-:12345 \
    -device virtio-net-device,netdev=n0
```

`hostfwd=tcp::12345-:12345`：把宿主机的 12345 端口转发到虚拟机的 12345——gdb 就靠这条通道连进去。

**第三步：目标机（QEMU 内）起 gdbserver**

```sh
# QEMU 虚拟机内：
ip link set eth0 up && udhcpc -i eth0     # BusyBox 的 DHCP 客户端拿地址
gdbserver :12345 /myapp
# Listening on port 12345
```

**第四步：主机 gdb 连接**

```bash
gdb-multiarch ./myapp                # 注意：加载的是本地这份带符号的 ELF
(gdb) target remote :12345           # 经 hostfwd 通道连进 QEMU
(gdb) b main
(gdb) c                              # 命中断点，正常单步/看变量/看栈
```

**为什么主机也要一份 myapp**：gdbserver 只转发执行控制和内存读写，**符号解析全在主机侧**完成——所以主机的 ELF 必须和目标机运行的完全是同一次编译产物。真板调试时若用了动态库，还需 `set sysroot /path/to/target_rootfs` 告诉 gdb 去哪找目标机的库。

### 4.3 coredump 在 WSL2：core_pattern 被接管的问题

WSL2（带 WSLg 的版本）默认把 core_pattern 指到了 WSLg 的收集目录，且默认 core 大小限制为 0，导致"程序崩了但找不到 core 文件"：

```bash
cat /proc/sys/kernel/core_pattern
# 可能显示 /mnt/wslg/dumps/core.%e 之类的路径（被接管）
ulimit -c
# 0  ← 默认不生成 core
```

修复为经典行为：

```bash
# 1. 放开大小限制（当前 shell 生效；永久可写入 ~/.bashrc 或 /etc/security/limits.conf）
ulimit -c unlimited

# 2. core 文件生成在程序当前目录，带程序名和 PID
sudo sysctl -w kernel.core_pattern='core.%e.%p'

# 永久生效：
echo "kernel.core_pattern=core.%e.%p" | sudo tee /etc/sysctl.d/60-coredump.conf

# 3. 验证闭环
cat > crash.c <<'EOF'
int main(void){ int *p = 0; *p = 42; return 0; }
EOF
gcc -g crash.c -o crash && ./crash
# Segmentation fault (core dumped)
gdb ./crash core.crash.*     # bt 直接看到崩溃行号
```

注意：如果开启了 systemd（2.7 节）且系统装有 systemd-coredump，core_pattern 会是 `|/lib/systemd/systemd-coredump ...`（管道接管），此时改用 `coredumpctl list` 和 `coredumpctl gdb` 查看——两种方式都是工程实践中会遇到的，都值得会用。

---

## 五、建议的实验环境组合与磁盘规划

### 5.1 三件套定位

| 环境 | 定位 | 用于章节 | 建议配置 |
|---|---|---|---|
| **WSL2**（日常主力，常开） | 用户态开发、构建、单元测试、网络/串口(socat)/MQTT 实验、QEMU 宿主 | 01/02/04/05/06/09/10 | 代码放 `~` 下；开启 systemd |
| **Ubuntu Server VM**（VirtualBox/VMware，用时开） | 本机内核模块开发（headers 齐全）、vcan、gpio-mockup/i2c-stub | 07 入门、04 的 CAN | 2 核 / 4GB 内存 / 40~60GB 动态磁盘 / 无桌面 + SSH |
| **QEMU ARM64**（跑在 WSL2 或 VM 里） | 交叉编译验证、U-Boot、内核启动流程、gdbserver 演练、内核调试 | 07 进阶、08、09 | 无额外"机器"，就是一条命令 |

**为什么不是"全用虚拟机"**：WSL2 启动秒级、与 Windows 文件互通顺滑、VS Code 集成好，日常摩擦力最小；VM 胜在内核可控但重。各用其长。

### 5.2 磁盘规划（重点：Yocto 是磁盘杀手）

| 用途 | 空间需求 | 建议位置 |
|---|---|---|
| WSL2 发行版 + 日常代码 | 20~40GB | 系统默认（C 盘 vhdx），不够时可迁移到大盘 |
| Ubuntu VM 磁盘 | 40~60GB | 放在剩余空间充裕的机械盘/大 SSD 上，选"动态分配" |
| QEMU 实验目录（内核源码+产物） | 15~25GB | WSL2 的 `~/qemu-lab` |
| Buildroot 一次构建 | 15~20GB | WSL2 或 VM 内 |
| **Yocto 一次完整构建** | **100GB+（downloads + sstate-cache + tmp）** | 见下 |

**Yocto 放哪**：
- 必须在 **ext4 文件系统内**构建（`/mnt/e` 这类 9P/NTFS 挂载会因权限位/性能问题直接构建失败或慢到不可用）。
- 首选：WSL2 内 `~/yocto`，但先确认 vhdx 有扩容空间。WSL2 虚拟磁盘按需增长，新版本上限 1TB；C 盘紧张时把整个发行版迁到 E 盘：

```powershell
# 把 WSL 发行版从 C 盘搬到 E 盘（数据不丢，需数分钟）
wsl --shutdown
wsl --export Ubuntu E:\wsl-backup\ubuntu.tar
wsl --unregister Ubuntu
wsl --import Ubuntu E:\wsl\Ubuntu E:\wsl-backup\ubuntu.tar --version 2
# 导入后默认用户可能变 root，在 /etc/wsl.conf 里加 [user] default=你的用户名
```

- 备选：给 Ubuntu VM 单独挂一块 150GB 的虚拟磁盘专门跑 Yocto。
- 省空间技巧：Yocto 构建后 `rm_work` 类方案、以及把 `DL_DIR`（下载缓存）和 `SSTATE_DIR`（共享状态缓存）放到独立目录跨项目复用，避免每个项目各存一份。

---

## 六、常见坑排错表（环境类问题）

| 症状 | 原因 | 解决 |
|---|---|---|
| `wsl` 命令报错/内核特性缺失/usbipd attach 后无设备 | WSL 内核或组件过旧 | 管理员 PowerShell：`wsl --update`，然后 `wsl --shutdown` 重启 |
| 装 WSL2/VirtualBox 报"虚拟化未启用"、VM 启动报 VT-x/AMD-V 不可用 | BIOS 里没开硬件虚拟化 | 重启进 BIOS，开启 Intel VT-x 或 AMD SVM；Windows 里任务管理器 → 性能 → CPU 查看"虚拟化：已启用"确认 |
| VirtualBox 虚拟机极慢、状态栏出现绿色乌龟图标 | VirtualBox 运行在 Hyper-V 之上（WSL2 依赖 Hyper-V 平台，两者共存时 VirtualBox 被迫用 Hyper-V 后端，性能大降） | 共存方案：①忍受降速（学习用通常够）；②换 VMware Workstation（17 版对 Hyper-V 共存优化更好）；③彻底二选一：`bcdedit /set hypervisorlaunchtype off` 关掉 Hyper-V 换取 VirtualBox 满速——**代价是 WSL2 也没了**，不推荐 |
| WSL2 里 `modprobe vcan` 报 module not found | 微软内核未编译 CAN，且无 /lib/modules 目录 | 见 2.4：CAN 实验挪到 Ubuntu VM，或自编 WSL2 内核 |
| `apt install linux-headers-$(uname -r)` 找不到包 | WSL2 定制内核无对应 headers | 这是设计如此，见 3.1；驱动实验去 VM/QEMU |
| 脚本报 `bad interpreter: /bin/bash^M` | CRLF 换行符 | `dos2unix 脚本名`；根治用 `git config --global core.autocrlf input` |
| /mnt/e 下 `make` 奇慢、git status 满屏权限变更 | 9P 跨文件系统 + NTFS 无 Unix 权限位 | 代码搬进 `~` 下再干活（见 2.7 坑一） |
| `systemctl` 报 "System has not been booted with systemd" | WSL2 默认不启 systemd | `/etc/wsl.conf` 加 `[boot] systemd=true` 后 `wsl --shutdown`（见 2.7 坑三） |
| 程序段错误但没有 core 文件 | ulimit 为 0 或 core_pattern 被 WSLg 接管 | 见 4.3 |
| QEMU 启动后黑屏无输出 | `-append` 里 console 参数不对 | virt 机型必须 `console=ttyAMA0`；确认加了 `-nographic` |
| QEMU 里 initramfs 起不来：`Failed to execute /init` | init 无执行权限，或 BusyBox 是动态链接的 | `chmod +x init` 重新打包；`file busybox` 确认 statically linked |
| 交叉编译的 .ko insmod 报 `invalid module format` | 模块与运行内核版本/配置不匹配 | .ko 必须用目标机正在运行的那棵内核源码树编译（见 3.3.5） |
| usbipd attach 报错或 WSL 里没有 /dev/ttyUSB0 | 未先 bind / WSL 未运行 / 内核缺 usb 串口驱动 | 按 2.6 顺序：先管理员 `bind`，保持一个 WSL 终端开着再 `attach`；`wsl --update` 升内核 |
| VS Code 打开 WSL 项目卡顿 | 打开的是 /mnt/ 下的目录 | 用 "WSL: Connect to WSL" 打开 `~` 下的项目路径 |

---

## 七、自测题（10 题）

先自己作答，再对照参考答案。考察对照表的理解和关键命令。

**Q1.** 06 章的 epoll 并发服务器和 07 章的字符设备驱动，分别应该在哪个环境测试？为什么不能都在 WSL2？

**Q2.** 你的 termios 串口程序手头没有任何真实串口硬件，写出创建一对虚拟串口并让程序可以打开 `/tmp/ttyV0` 测试的完整命令。

**Q3.** 在 WSL2 里执行 `sudo apt install linux-headers-$(uname -r)` 会发生什么？根本原因是什么？

**Q4.** Ubuntu 虚拟机里没有真实按键，如何测试 GPIO 中断按键驱动的中断处理逻辑？写出加载模拟模块和触发一次"按下"的命令。

**Q5.** 写出 QEMU 启动自编 ARM64 内核 + initramfs 的完整命令，并解释 `-append "console=ttyAMA0 rdinit=/init"` 中两个参数的作用。

**Q6.** 交叉编译出的 hello.ko 在 QEMU 虚拟机里 insmod 报 `invalid module format`，最可能的原因是什么？

**Q7.** WSL2 中程序段错误后找不到 core 文件，列出让 coredump 恢复正常的两条关键命令。

**Q8.** U-Boot 命令练习需要买开发板吗？如果不用，写出获得 U-Boot 命令行的关键命令（从拿到源码开始，三条以内）。

**Q9.** 为什么建议把仓库代码 clone 进 WSL2 的 `~` 目录而不是直接在 `/mnt/e` 下编译？（至少两个理由）

**Q10.** gdbserver 远程调试时，为什么主机侧的 gdb 也需要一份被调程序的 ELF 文件？目标机上的那份和主机上的这份有什么关系？

### 参考答案

**A1.** epoll 服务器是纯用户态程序（socket/epoll 都是标准系统调用），WSL2 直接测；字符设备驱动是内核模块，必须与运行内核版本匹配的 headers 才能编译，WSL2 的微软定制内核没有配套 headers 包，所以要去 Ubuntu VM（本机内核）或 QEMU（自编内核）测。

**A2.**
```bash
socat -d -d pty,raw,echo=0,link=/tmp/ttyV0 pty,raw,echo=0,link=/tmp/ttyV1
# 程序打开 /tmp/ttyV0；另开终端用 socat - /tmp/ttyV1 或 cat/echo 操作对端
```
要点：`raw` 关闭行处理、`echo=0` 关回显、`link=` 固定设备名。

**A3.** 报 "Unable to locate package"。因为 WSL2 内核是微软定制版（uname -r 带 `-microsoft-standard-WSL2` 后缀），Ubuntu 软件仓库中不存在与之对应的 linux-headers 包；没有匹配的头文件和构建脚本就无法编译内核模块。

**A4.**
```bash
sudo modprobe gpio-mockup gpio_mockup_ranges=-1,8
sudo mount -t debugfs none /sys/kernel/debug
echo 1 | sudo tee /sys/kernel/debug/gpio-mockup/gpiochip0/0   # 拉高，模拟按下
echo 0 | sudo tee /sys/kernel/debug/gpio-mockup/gpiochip0/0   # 拉低，模拟松开
```
驱动中把该 GPIO 转成 IRQ 注册中断处理函数，echo 制造的电平沿即可触发中断。

**A5.**
```bash
qemu-system-aarch64 -M virt -cpu cortex-a53 -smp 2 -m 512M \
    -kernel arch/arm64/boot/Image -initrd initramfs.cpio.gz \
    -append "console=ttyAMA0 rdinit=/init" -nographic
```
`console=ttyAMA0`：把内核控制台指向 virt 机型的 PL011 串口（配合 -nographic 输出到当前终端）；`rdinit=/init`：指定 initramfs 中第一个用户态进程（PID 1）的路径。

**A6.** 模块不是用目标机正在运行的那棵内核源码树编译的（版本号或关键配置不一致）。.ko 与内核的 vermagic/符号 CRC 必须匹配；重新用 QEMU 里那个内核对应的源码树、相同的 ARCH/CROSS_COMPILE 编译即可。

**A7.**
```bash
ulimit -c unlimited
sudo sysctl -w kernel.core_pattern='core.%e.%p'
```
（背景：WSL2 默认 core 大小限制为 0，且 core_pattern 常被 WSLg 指到 /mnt/wslg/dumps。）

**A8.** 不需要。
```bash
make qemu_arm64_defconfig
make CROSS_COMPILE=aarch64-linux-gnu- -j$(nproc)
qemu-system-aarch64 -M virt -cpu cortex-a53 -m 512M -nographic -bios u-boot.bin
```

**A9.** ① `/mnt/e` 走 9P 协议访问 NTFS，跨系统 IO 开销大，编译慢数倍；② NTFS 没有 Unix 权限位，chmod 失真、git 误报权限变更、脚本可执行位丢失；（附加：CRLF 问题也更容易发生在 Windows 侧编辑的文件上。）

**A10.** gdbserver 只负责执行控制（断点、单步）和读写目标进程内存/寄存器，**符号和源码信息的解析完全在主机 gdb 侧**完成，所以主机必须有带调试信息的 ELF。两份必须来自**同一次编译**（同一构建产物），否则地址与符号对不上，断点会下错位置。

---

## 附：快速决策流程图

```text
要测的代码是什么？
│
├─ 纯用户态 C/C++（算法/系统编程/网络/MQTT）──────────→ WSL2 直接测
│
├─ 串口 termios / Modbus RTU
│    ├─ 无硬件 ──→ WSL2 + socat 虚拟串口对
│    └─ 有 USB 转串口 ──→ WSL2 + usbipd 透传
│
├─ CAN ──→ Ubuntu VM 的 vcan（WSL2 内核默认不带）
│
├─ 内核模块 / 驱动
│    ├─ 入门迭代（字符设备/misc/sysfs/input/定时器）──→ Ubuntu VM 本机内核
│    ├─ 无硬件模拟（GPIO 按键 / I2C 器件）──→ VM + gpio-mockup / i2c-stub
│    └─ 完整交叉流程 / 设备树 ──→ QEMU ARM64
│
├─ U-Boot / 内核启动 / BusyBox / Buildroot ──→ QEMU ARM64
│
├─ Yocto 构建 ──→ 大磁盘的 WSL2 或 VM（构建），产物可进 QEMU 验证
│
├─ STM32 / FreeRTOS ──→ 真板（PC 上仅阅读代码）
│
└─ 真实外设电气特性 / 烧写 / 引脚 ──→ 真板
```

把这张图贴在显示器边上，直到它长进脑子里。
