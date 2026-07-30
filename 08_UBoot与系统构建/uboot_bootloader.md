# U-Boot 启动加载器指南

U-Boot 是嵌入式 Linux 中最常见的 bootloader。它的主要任务是初始化必要硬件，加载 Linux 内核和设备树，把启动参数传给内核，然后跳转到内核入口。

学习 U-Boot 的目标不是马上改源码，而是先能看懂启动日志、环境变量、启动命令和常见启动方式。

---

## 一、U-Boot 在启动链中的位置

典型 ARM 启动链：

```text
BootROM
  ↓
SPL
  ↓
U-Boot proper
  ↓
Linux Kernel
  ↓
RootFS
```

各阶段说明：

| 阶段 | 说明 |
|------|------|
| BootROM | 芯片内部固化代码，选择启动介质并加载第一阶段程序 |
| SPL | Secondary Program Loader，初始化 DDR、时钟、电源等 |
| U-Boot proper | 完整 U-Boot，支持命令行、网络、文件系统、加载内核 |
| Kernel | Linux 内核 |

为什么要 SPL：

- 芯片刚上电时 DDR 还不能用。
- BootROM 通常只能加载很小的程序到片内 SRAM。
- SPL 负责初始化 DDR，然后加载完整 U-Boot 到 DDR。

---

## 二、进入 U-Boot 命令行

开发板启动时，串口会打印类似信息：

```text
U-Boot 2024.01

DRAM:  1 GiB
MMC:   mmc@fe2b0000: 0, mmc@fe2c0000: 1
Loading Environment from MMC... OK
Hit any key to stop autoboot:  3
```

在倒计时期间按任意键进入命令行：

```text
=>
```

常用命令：

```bash
help                 # 查看命令
printenv             # 查看所有环境变量
printenv bootcmd     # 查看某个变量
setenv name value    # 设置变量
saveenv              # 保存变量到存储介质
reset                # 重启开发板
```

---

## 三、环境变量

U-Boot 的启动行为主要由环境变量决定。

常见变量：

| 变量 | 说明 |
|------|------|
| `bootcmd` | 自动启动时执行的命令 |
| `bootargs` | 传给 Linux 内核的命令行 |
| `baudrate` | 串口波特率 |
| `ipaddr` | 开发板 IP |
| `serverip` | TFTP 服务器 IP |
| `gatewayip` | 网关 |
| `netmask` | 子网掩码 |
| `loadaddr` | 内核加载地址 |
| `fdt_addr_r` | 设备树加载地址 |
| `kernel_addr_r` | 内核推荐加载地址 |
| `ramdisk_addr_r` | initramfs 加载地址 |

查看示例：

```bash
printenv bootcmd
printenv bootargs
printenv ipaddr
```

设置网络：

```bash
setenv ipaddr 192.168.1.100
setenv serverip 192.168.1.10
setenv gatewayip 192.168.1.1
setenv netmask 255.255.255.0
saveenv
```

注意：`saveenv` 会写入 Flash/eMMC/EEPROM 等环境存储区。调试时可以先不保存，确认可用后再保存。

---

## 四、内存地址变量

U-Boot 加载文件时，需要把文件放到 DDR 的某个地址。

常见变量：

```bash
printenv loadaddr
printenv kernel_addr_r
printenv fdt_addr_r
printenv ramdisk_addr_r
```

示例：

```bash
setenv kernel_addr_r 0x80200000
setenv fdt_addr_r    0x83000000
setenv ramdisk_addr_r 0x84000000
```

原则：

- 内核、设备树、initramfs 的地址不能重叠。
- 地址要在有效 DDR 范围内。
- 不同 SoC 和板子推荐地址不同，优先参考厂商默认环境变量。

查看内存信息：

```bash
bdinfo
```

---

## 五、从 MMC/SD/eMMC 启动

查看 MMC 设备：

```bash
mmc list
mmc dev 0
mmc part
```

查看分区文件：

```bash
ls mmc 0:1
```

加载内核和设备树：

```bash
load mmc 0:1 ${kernel_addr_r} Image
load mmc 0:1 ${fdt_addr_r} board.dtb
```

启动 ARM64 内核：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait'
booti ${kernel_addr_r} - ${fdt_addr_r}
```

说明：

- `mmc 0:1` 表示第 0 个 MMC 设备的第 1 个分区。
- `Image` 是 ARM64 常见内核镜像。
- `board.dtb` 是设备树。
- `-` 表示没有 initramfs。

ARM32 常见启动：

```bash
load mmc 0:1 ${loadaddr} zImage
load mmc 0:1 ${fdt_addr_r} board.dtb
bootz ${loadaddr} - ${fdt_addr_r}
```

---

## 六、从 TFTP 启动

开发阶段经常使用 TFTP 加载内核和设备树。

### 6.1 配置网络

```bash
setenv ipaddr 192.168.1.100
setenv serverip 192.168.1.10
ping ${serverip}
```

如果 `ping` 不通：

- 检查网线和交换机。
- 检查开发机防火墙。
- 检查 IP 是否在同一网段。
- 检查 PHY/MAC 驱动是否正常。

### 6.2 TFTP 加载

```bash
tftp ${kernel_addr_r} Image
tftp ${fdt_addr_r} board.dtb
```

启动：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait'
booti ${kernel_addr_r} - ${fdt_addr_r}
```

### 6.3 TFTP + NFS RootFS

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/nfs rw \
nfsroot=192.168.1.10:/nfs/rootfs,tcp,v3 \
ip=192.168.1.100:192.168.1.10:192.168.1.1:255.255.255.0::eth0:off'

tftp ${kernel_addr_r} Image
tftp ${fdt_addr_r} board.dtb
booti ${kernel_addr_r} - ${fdt_addr_r}
```

这种方式适合开发应用和驱动，因为 RootFS 在开发机上，修改文件后开发板立刻能看到。

---

## 七、bootargs 详解

`bootargs` 是 U-Boot 传给 Linux 内核的命令行参数。

查看内核实际收到的参数：

```bash
cat /proc/cmdline
```

常见参数：

| 参数 | 说明 |
|------|------|
| `console=ttyS0,115200` | 内核日志输出串口 |
| `root=/dev/mmcblk0p2` | 根文件系统设备 |
| `rootwait` | 等待 root 设备出现 |
| `rw` | 根文件系统读写挂载 |
| `ro` | 根文件系统只读挂载 |
| `init=/linuxrc` | 指定 init 程序 |
| `rootfstype=ext4` | 指定根文件系统类型 |
| `loglevel=8` | 提高内核日志等级 |
| `earlycon` | 早期串口输出 |

eMMC RootFS：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait'
```

NFS RootFS：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/nfs rw \
nfsroot=192.168.1.10:/nfs/rootfs,tcp,v3 \
ip=192.168.1.100:192.168.1.10:192.168.1.1:255.255.255.0::eth0:off'
```

调试更详细日志：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait loglevel=8'
```

---

## 八、bootcmd 自动启动

`bootcmd` 是倒计时结束后自动执行的命令。

简单示例：

```bash
setenv bootcmd 'load mmc 0:1 ${kernel_addr_r} Image; load mmc 0:1 ${fdt_addr_r} board.dtb; booti ${kernel_addr_r} - ${fdt_addr_r}'
saveenv
```

更清晰的写法是拆成多个变量：

```bash
setenv bootargs_mmc 'console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait'
setenv load_kernel 'load mmc 0:1 ${kernel_addr_r} Image'
setenv load_fdt 'load mmc 0:1 ${fdt_addr_r} board.dtb'
setenv boot_mmc 'setenv bootargs ${bootargs_mmc}; run load_kernel; run load_fdt; booti ${kernel_addr_r} - ${fdt_addr_r}'
setenv bootcmd 'run boot_mmc'
saveenv
```

这样后续可以单独测试：

```bash
run load_kernel
run load_fdt
run boot_mmc
```

---

## 九、FIT 镜像

有些项目不用单独的 `Image + dtb`，而是使用 FIT 镜像，把内核、设备树、ramdisk 打包到一个 `.itb` 文件。

启动示例：

```bash
tftp ${loadaddr} fitImage.itb
bootm ${loadaddr}
```

FIT 镜像优点：

- 一个文件包含多个组件。
- 支持校验、签名。
- 支持多个配置，比如同一内核配不同 dtb。

常见于产品化和安全启动场景。

---

## 十、编译 U-Boot

基本流程：

```bash
export ARCH=arm
export CROSS_COMPILE=arm-linux-gnueabihf-

make board_defconfig
make -j$(nproc)
```

ARM64 示例：

```bash
export ARCH=arm64
export CROSS_COMPILE=aarch64-linux-gnu-

make board_defconfig
make -j$(nproc)
```

常见产物：

| 文件 | 说明 |
|------|------|
| `u-boot.bin` | U-Boot 二进制 |
| `u-boot.img` | 带 U-Boot 镜像头 |
| `u-boot.itb` | FIT 格式 U-Boot |
| `spl/u-boot-spl.bin` | SPL |
| `.config` | 当前配置 |

常用配置：

```bash
make menuconfig
make savedefconfig
```

注意：不同芯片厂商的 U-Boot 烧录格式差异很大，量产烧录前必须看芯片手册和板级 SDK 文档。

---

## 十一、常见启动问题

### 11.1 TFTP 超时

现象：

```text
TFTP error: timeout
```

排查：

```bash
printenv ipaddr
printenv serverip
ping ${serverip}
```

检查：

- 开发机和开发板是否同网段。
- TFTP 服务目录是否正确。
- 防火墙是否拦截 UDP 69。
- 文件名是否正确。

### 11.2 Bad Linux ARM64 Image magic

可能原因：

- 用 `booti` 启动了错误格式文件。
- 文件没加载成功。
- 地址被覆盖。

排查：

```bash
iminfo ${kernel_addr_r}
md ${kernel_addr_r} 10
```

ARM64 `Image` 用 `booti`，ARM32 `zImage` 用 `bootz`，传统 uImage/FIT 用 `bootm`。

### 11.3 Starting kernel 后无输出

常见原因：

- `console=` 串口号不对。
- 内核未开启对应串口驱动。
- dtb 不匹配。
- 内核崩在早期初始化。

尝试：

```bash
setenv bootargs 'console=ttyS0,115200 earlycon loglevel=8 root=/dev/mmcblk0p2 rw rootwait'
```

也可能需要根据芯片指定 earlycon 地址，例如：

```bash
earlycon=uart8250,mmio32,0xff1a0000
```

具体地址要看芯片手册或设备树。

### 11.4 Kernel panic: No working init found

说明内核已经挂载 RootFS，但找不到可执行的 init。

检查：

- `/sbin/init` 是否存在。
- `/bin/sh` 是否存在。
- init 是否有执行权限。
- 动态库是否完整。
- `root=` 是否指向正确分区。

---

## 十二、建议掌握程度

初学阶段需要做到：

- 能进入 U-Boot 命令行。
- 能看懂 `printenv` 中的关键变量。
- 能手动 TFTP 加载 `Image` 和 `dtb`。
- 能配置 eMMC/SD 和 NFS 两种启动方式。
- 能通过 `bootargs` 判断 RootFS 和串口参数。
- 能根据启动日志判断问题大致在哪一层。

暂时不急着深入：

- U-Boot 驱动模型。
- SPL DDR 初始化细节。
- 安全启动和签名。
- 厂商私有烧录格式。

这些等内核、设备树、RootFS、驱动基础建立后再学更合适。
