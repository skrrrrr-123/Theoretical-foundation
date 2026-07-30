# 嵌入式 Linux 整体架构指南

这篇文档用于建立全局认知：嵌入式 Linux 系统从上电到应用运行，中间到底经过了哪些阶段，每一层负责什么，学习时应该按什么顺序推进。

已有的 C 语言、GCC、Makefile、Linux 系统编程属于基础层。真正进入嵌入式 Linux 后，需要继续理解：

- 启动链：BootROM、SPL、U-Boot、Kernel。
- 硬件描述：Device Tree。
- 内核能力：进程、内存、驱动、文件系统、网络协议栈。
- 根文件系统：BusyBox、Buildroot、Yocto。
- 板级调试：串口、TFTP、NFS、dmesg、strace、gdbserver。

---

## 一、什么是嵌入式 Linux

嵌入式 Linux 是把 Linux 内核运行在特定硬件设备上，并围绕该设备裁剪启动程序、内核、驱动、文件系统和应用程序。

典型设备：

| 类型 | 例子 |
|------|------|
| 工业控制 | PLC、网关、采集器 |
| 消费电子 | 路由器、机顶盒、智能音箱 |
| 视觉设备 | 摄像头、NVR、门禁 |
| 车载设备 | 中控、T-BOX、仪表 |
| 物联网设备 | 边缘网关、智能电表 |

和普通 PC Linux 的区别：

| 对比项 | PC Linux | 嵌入式 Linux |
|--------|----------|--------------|
| 硬件 | 标准化程度高 | 板级差异大 |
| 启动 | BIOS/UEFI + bootloader | BootROM + SPL + U-Boot |
| 文件系统 | 大容量磁盘 | Flash、eMMC、SD、NFS |
| 驱动 | 多数已有 | 经常需要适配或开发 |
| 资源 | CPU/内存/存储较充足 | 资源受限 |
| 调试 | 屏幕、键盘、SSH | 串口、JTAG、网络、日志 |

---

## 二、整体分层结构

一套嵌入式 Linux 系统可以分成下面几层：

```text
用户应用
  ↓
系统服务 / Shell / BusyBox / systemd
  ↓
C 库 glibc / musl / uClibc
  ↓
Linux 系统调用
  ↓
Linux Kernel
  ↓
驱动模型 / 文件系统 / 网络协议栈 / 内存管理 / 调度器
  ↓
Device Tree 描述硬件
  ↓
SoC / DDR / Flash / GPIO / I2C / SPI / UART / Ethernet
```

从开发角度看：

```text
应用开发：open/read/write/ioctl/socket/pthread
驱动开发：file_operations/platform_driver/i2c_driver/spi_driver
内核移植：defconfig/dts/clock/pinctrl/rootfs
启动适配：U-Boot/bootargs/TFTP/NFS/eMMC
板级调试：串口日志/dmesg/示波器/逻辑分析仪/JTAG
```

学习时不要一开始就扎进驱动代码。先知道整体链路，否则遇到启动失败、设备节点没有生成、应用打开设备失败时，很难判断问题在哪一层。

---

## 三、从上电到应用运行

典型 ARM Linux 启动流程：

```text
1. 上电复位
2. CPU 从芯片内部 BootROM 开始执行
3. BootROM 根据启动脚选择启动介质
4. BootROM 加载 SPL 到片内 SRAM
5. SPL 初始化 DDR，把 U-Boot proper 加载到 DDR
6. U-Boot 初始化外设、读取环境变量
7. U-Boot 加载 Kernel Image 和 DTB
8. U-Boot 设置 bootargs，跳转到 Kernel
9. Kernel 解压或自搬移，解析 Device Tree
10. Kernel 初始化驱动、挂载 RootFS
11. Kernel 启动第一个用户态进程 init
12. init 启动系统服务和业务应用
```

对应关系：

| 阶段 | 常见产物 | 常见问题 |
|------|----------|----------|
| SPL | `spl/u-boot-spl.bin` | DDR 初始化失败，无后续日志 |
| U-Boot | `u-boot.bin`、`u-boot.itb` | 读不到存储、网络不通 |
| Kernel | `Image`、`zImage` | 卡在 Starting kernel |
| Device Tree | `xxx.dtb` | 驱动 probe 不执行 |
| RootFS | ext4、squashfs、NFS root | No working init found |
| App | 可执行文件、脚本、服务 | 缺库、权限、设备节点不存在 |

---

## 四、启动介质和分区

常见启动介质：

- SD 卡：开发阶段常用，方便反复烧录。
- eMMC：产品常用，稳定、容量较大。
- NAND Flash：老项目常见，需要考虑坏块。
- SPI NOR Flash：常放 SPL/U-Boot/小型系统。
- 网络启动：TFTP 加载内核，NFS 挂载 RootFS，适合开发调试。

一个简化 eMMC 分区示例：

```text
/dev/mmcblk0
├── boot0/boot1        # 某些 SoC 从这里加载 bootloader
├── p1 boot            # FAT/ext4，放 Image、dtb
├── p2 rootfs          # ext4，根文件系统
└── p3 data            # 用户数据
```

U-Boot 启动命令可能类似：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait'
load mmc 0:1 ${loadaddr} Image
load mmc 0:1 ${fdt_addr_r} board.dtb
booti ${loadaddr} - ${fdt_addr_r}
```

说明：

- `console=ttyS0,115200`：内核日志输出到串口。
- `root=/dev/mmcblk0p2`：根文件系统在 eMMC 第 2 分区。
- `rootwait`：等待存储设备初始化完成。
- `booti`：启动 ARM64 的 Image。

---

## 五、开发阶段常用启动方式

### 5.1 TFTP + NFS

开发时最方便的方式：

```text
U-Boot 通过 TFTP 下载 Image 和 dtb
Kernel 通过 NFS 挂载开发机上的 RootFS
应用直接放到 NFS RootFS 里
```

优点：

- 不需要频繁烧写 Flash。
- 改应用、库、脚本后重启即可验证。
- RootFS 可以直接在开发机上编辑。

启动参数示例：

```bash
setenv serverip 192.168.1.10
setenv ipaddr 192.168.1.100

setenv bootargs 'console=ttyS0,115200 root=/dev/nfs rw \
nfsroot=192.168.1.10:/nfs/rootfs,tcp,v3 \
ip=192.168.1.100:192.168.1.10:192.168.1.1:255.255.255.0::eth0:off'

tftp ${loadaddr} Image
tftp ${fdt_addr_r} board.dtb
booti ${loadaddr} - ${fdt_addr_r}
```

### 5.2 SD/eMMC 本地启动

产品或接近产品阶段常用：

```text
U-Boot 从 SD/eMMC 分区读取 Image、dtb
Kernel 挂载 SD/eMMC 上的 RootFS
```

启动参数示例：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait'
load mmc 0:1 ${loadaddr} Image
load mmc 0:1 ${fdt_addr_r} board.dtb
booti ${loadaddr} - ${fdt_addr_r}
```

---

## 六、主机与开发板工作流

典型开发环境：

```text
Windows / Linux PC
  ├── 交叉编译工具链
  ├── U-Boot 源码                                                 //启动阶段，进行各种初始化
  ├── Linux Kernel 源码
  ├── Buildroot / Yocto
  ├── TFTP 目录
  └── NFS RootFS

开发板
  ├── 串口连接 PC
  ├── 网线连接 PC 或路由器
  ├── SD/eMMC/Flash
  └── 运行 U-Boot + Kernel + RootFS
```

推荐目录规划：

```text
embedded-work/
├── toolchain/
├── u-boot/
├── linux-kernel/
├── buildroot/                        //组装工具目录，统一打包编译生成固件
├── rootfs/
├── tftpboot/
├── apps/
└── docs/
```

常见开发循环：

```text
修改应用代码
  ↓
交叉编译
  ↓
复制到 NFS RootFS
  ↓
开发板运行测试
  ↓
查看日志 / strace / gdbserver
```

驱动开发循环：

```text
修改驱动代码
  ↓
编译 .ko
  ↓
复制到板子
  ↓
insmod 加载
  ↓
dmesg 查看 probe 和错误日志
  ↓
用户态程序访问 /dev 或 /sys 节点
```

---

## 七、根文件系统基本目录

RootFS 不是简单的文件夹集合，它需要满足 Linux 用户态启动要求。

最小目录：

```text
/
├── bin        # 基础命令
├── sbin       # 系统管理命令
├── lib        # 运行库
├── etc        # 配置文件
├── dev        # 设备节点
├── proc       # procfs 挂载点
├── sys        # sysfs 挂载点
├── tmp        # 临时文件
├── usr
└── var
```

最小 init 脚本示例：

```sh
#!/bin/sh

# 挂载内核伪文件系统
mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev

echo "RootFS started"

# 启动交互 shell
exec /bin/sh
```

如果内核能启动但 panic，常见原因：

- `/sbin/init` 不存在或不可执行。
- init 依赖的动态库缺失。
- `root=` 指向错误分区。
- RootFS 文件系统类型内核不支持。

---

## 八、常见调试入口

### 8.1 串口

串口是最重要的板级调试入口。即使网络没起来，串口通常也能看到 U-Boot 和内核日志。

常见参数：

```text
115200 8N1
```

内核启动参数：

```bash
console=ttyS0,115200
```

### 8.2 dmesg

查看内核日志：

```bash
dmesg
dmesg | grep -i error
dmesg | grep -i eth
dmesg | grep -i mmc
```

驱动里常用日志：

```c
dev_info(&pdev->dev, "probe ok\n");
dev_err(&pdev->dev, "failed to get gpio\n");
pr_info("module loaded\n");
```

### 8.3 proc 和 sys

常用检查：

```bash
cat /proc/cmdline
cat /proc/meminfo
cat /proc/interrupts
cat /proc/devices
ls /sys/bus/platform/devices
ls /sys/class
```

### 8.4 strace

应用打不开设备或找不到文件时：

```bash
strace ./app
strace -o log.txt ./app
```

重点看：

- `openat` 是否找到了文件。
- `ioctl` 是否返回错误。
- `connect` 是否失败。
- 哪个动态库加载失败。

---

## 九、学习路线

建议你现在按下面顺序学：

```text
1. 嵌入式 Linux 整体架构
2. U-Boot 启动流程
3. Linux 内核编译与部署
4. Device Tree
5. RootFS / BusyBox / Buildroot
6. 字符设备驱动
7. platform 驱动模型
8. GPIO / I2C / SPI / UART 驱动
9. 网络、存储、USB 等子系统
10. Yocto、OTA、量产烧录、系统裁剪
```

不要跳过前三步。它们决定你能不能把板子跑起来，也决定后面驱动调试时能不能判断问题出在 U-Boot、设备树、内核配置、驱动代码还是 RootFS。

---

## 十、问题定位总表

| 现象 | 优先怀疑 | 常用命令 |
|------|----------|----------|
| 无任何串口输出 | 电源、串口接线、BootROM/SPL | 检查硬件和串口参数 |
| 只有 SPL 日志 | DDR 初始化、U-Boot 加载失败 | 看 SPL 日志 |
| U-Boot 网络不通 | IP、网线、PHY、MAC、网络环境 | `ping`、`mii info` |
| Kernel 不启动 | Image 地址、dtb 地址、启动命令 | `booti`、`bootz` |
| 卡在 Starting kernel | 串口 console、设备树、内核配置 | `bootargs` |
| Kernel panic 找不到 init | RootFS 错误、init 缺失、缺库 | `/proc/cmdline`、RootFS 检查 |
| 设备节点没有出现 | 驱动没 probe、设备树不匹配 | `dmesg`、`/sys/bus/platform` |
| 应用运行提示 not found | 动态链接器或库缺失 | `readelf -l`、`ldd` |
| ioctl 失败 | 命令不匹配、权限、驱动逻辑 | `strace`、`dmesg` |
