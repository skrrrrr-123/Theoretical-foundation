# Linux 内核编译与部署指南

这篇文档讲嵌入式 Linux 内核从源码到开发板运行的基本流程。目标是让你能完成下面事情：

- 配置内核。
- 交叉编译内核、设备树、模块。
- 把产物部署到 TFTP、SD/eMMC 或 NFS RootFS。
- 看懂常见内核启动和模块加载问题。

---

## 一、内核源码目录结构

Linux 内核源码目录很多，先认识常见目录：

```text
linux/
├── arch/              # 架构相关代码，如 arm、arm64、riscv
├── block/             # 块设备层
├── crypto/            # 加密算法
├── drivers/           # 驱动，嵌入式开发最常接触
├── fs/                # 文件系统
├── include/           # 内核头文件
├── init/              # 内核启动入口相关
├── ipc/               # 进程间通信
├── kernel/            # 调度、进程、定时器等核心代码
├── lib/               # 通用库函数
├── mm/                # 内存管理
├── net/               # 网络协议栈
├── scripts/           # 构建脚本
├── sound/             # 音频子系统
├── tools/             # perf 等工具
└── usr/               # initramfs 相关
```

嵌入式初期最常看：

```text
arch/arm64/boot/dts/
drivers/gpio/
drivers/i2c/
drivers/spi/
drivers/tty/serial/
drivers/net/
drivers/mmc/
drivers/of/
```

---

## 二、准备交叉编译环境

ARM64 示例：

```bash
export ARCH=arm64
export CROSS_COMPILE=aarch64-linux-gnu-
```

ARM32 示例：

```bash
export ARCH=arm
export CROSS_COMPILE=arm-linux-gnueabihf-
```

检查工具链：

```bash
${CROSS_COMPILE}gcc --version
${CROSS_COMPILE}ld --version
```

也可以每次 make 时显式传参：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- defconfig
```

建议项目脚本里显式写 `ARCH` 和 `CROSS_COMPILE`，避免当前 shell 环境污染。

---

## 三、内核配置

内核配置最终保存在 `.config` 文件里。

常见方式：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- defconfig
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- menuconfig
```

厂商板子通常有自己的 defconfig：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- vendor_board_defconfig
```

查看可用 defconfig：

```bash
ls arch/arm64/configs/
ls arch/arm/configs/
```

保存精简配置：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- savedefconfig
```

这会生成 `defconfig`，只保留相对默认配置变化的选项，适合提交到项目中。

---

## 四、配置选项的三种状态

内核配置项常见三种状态：

| 状态 | 含义 |
|------|------|
| `y` | 编译进内核 |
| `m` | 编译成模块 `.ko` |
| `n` | 不编译 |

示例：

```text
CONFIG_GPIO_SYSFS=y
CONFIG_I2C_CHARDEV=m
CONFIG_SPI_SPIDEV=m
```

区别：

- `y`：启动时就可用，不能卸载。
- `m`：运行时用 `insmod`/`modprobe` 加载。
- `n`：不可用。

嵌入式产品中，启动必须依赖的驱动通常编译为 `y`，可选外设可以编译为 `m`。

---

## 五、编译内核、设备树和模块

ARM64 常用：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- Image -j$(nproc)
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- dtbs -j$(nproc)
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules -j$(nproc)
```

也可以一起编译：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- Image dtbs modules -j$(nproc)
```

ARM32 常用：

```bash
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- zImage dtbs modules -j$(nproc)
```

常见产物：

| 架构 | 内核镜像 | 路径 |
|------|----------|------|
| ARM64 | `Image` | `arch/arm64/boot/Image` |
| ARM32 | `zImage` | `arch/arm/boot/zImage` |
| 设备树 | `*.dtb` | `arch/arm64/boot/dts/...` |
| 模块 | `*.ko` | 各驱动目录 |

---

## 六、使用独立输出目录

推荐使用 `O=` 把编译产物放到单独目录，保持源码干净。

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- O=out defconfig
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- O=out Image dtbs modules -j$(nproc)
```

产物路径会变成：

```text
out/arch/arm64/boot/Image
out/arch/arm64/boot/dts/xxx.dtb
```

后续所有 make 命令都要带同一个 `O=out`，否则会混用配置。

---

## 七、安装内核模块到 RootFS

模块需要安装到目标 RootFS 的 `/lib/modules/<kernel-version>/`。

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- \
  INSTALL_MOD_PATH=/nfs/rootfs \
  modules_install
```

安装后目录类似：

```text
/nfs/rootfs/lib/modules/5.10.160/
├── kernel/
├── modules.alias
├── modules.dep
└── modules.order
```

开发板上查看内核版本：

```bash
uname -r
```

模块目录版本必须和 `uname -r` 匹配，否则 `modprobe` 可能找不到模块，或者加载时报 `vermagic` 不匹配。

---

## 八、部署到 TFTP

开发阶段常把内核和设备树放到 TFTP 目录：

```bash
cp arch/arm64/boot/Image /var/lib/tftpboot/
cp arch/arm64/boot/dts/vendor/board.dtb /var/lib/tftpboot/
```

如果使用 `O=out`：

```bash
cp out/arch/arm64/boot/Image /var/lib/tftpboot/
cp out/arch/arm64/boot/dts/vendor/board.dtb /var/lib/tftpboot/
```

U-Boot 中加载：

```bash
tftp ${kernel_addr_r} Image
tftp ${fdt_addr_r} board.dtb
booti ${kernel_addr_r} - ${fdt_addr_r}
```

---

## 九、部署到 boot 分区

如果从 SD/eMMC 启动，可以把 Image 和 dtb 复制到 boot 分区。

示例挂载后复制：

```bash
cp Image /media/user/boot/
cp board.dtb /media/user/boot/
sync
```

U-Boot 中加载：

```bash
load mmc 0:1 ${kernel_addr_r} Image
load mmc 0:1 ${fdt_addr_r} board.dtb
booti ${kernel_addr_r} - ${fdt_addr_r}
```

注意：

- `sync` 确保数据写入存储设备。
- 复制前确认分区号，避免改错卡或分区。
- 产品升级时要考虑断电保护和 A/B 分区。

---

## 十、内核启动日志怎么看

启动日志大致分几段：

```text
Booting Linux on physical CPU...
Linux version ...
Machine model: ...
earlycon ...
Memory: ...
Kernel command line: ...
VFS: Mounted root ...
Run /sbin/init as init process
```

重点信息：

| 日志 | 意义 |
|------|------|
| `Linux version` | 内核版本和编译器 |
| `Machine model` | 设备树根节点 model |
| `Kernel command line` | U-Boot 传入的 bootargs |
| `Memory` | 内存识别情况 |
| `VFS: Mounted root` | RootFS 挂载成功 |
| `Run /sbin/init` | 开始用户态 |

查看当前系统：

```bash
uname -a
cat /proc/cmdline
dmesg | head
dmesg | grep -i "Machine model"
```

---

## 十一、常用内核配置项

初学和调试常用：

```text
CONFIG_PRINTK=y
CONFIG_EARLY_PRINTK=y
CONFIG_SERIAL_8250=y
CONFIG_SERIAL_8250_CONSOLE=y
CONFIG_DEVTMPFS=y
CONFIG_DEVTMPFS_MOUNT=y
CONFIG_PROC_FS=y
CONFIG_SYSFS=y
CONFIG_TMPFS=y
CONFIG_EXT4_FS=y
CONFIG_NFS_FS=y
CONFIG_ROOT_NFS=y
CONFIG_PACKET=y
CONFIG_UNIX=y
CONFIG_INET=y
```

说明：

- `CONFIG_DEVTMPFS_MOUNT`：内核自动挂载 `/dev`，减少手工创建设备节点。
- `CONFIG_ROOT_NFS`：支持 NFS 根文件系统。
- `CONFIG_EXT4_FS`：支持 ext4 根文件系统。
- `CONFIG_PRINTK`：内核日志。

驱动调试常用：

```text
CONFIG_DYNAMIC_DEBUG=y
CONFIG_DEBUG_FS=y
CONFIG_KALLSYMS=y
CONFIG_KALLSYMS_ALL=y
```

---

## 十二、编译外部内核模块

驱动开发中常把模块放在内核源码外部编译。

目录：

```text
hello_module/
├── hello.c
└── Makefile
```

`hello.c`：

```c
#include <linux/init.h>
#include <linux/module.h>

static int __init hello_init(void) {
    pr_info("hello module init\n");
    return 0;
}

static void __exit hello_exit(void) {
    pr_info("hello module exit\n");
}

module_init(hello_init);
module_exit(hello_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("demo");
MODULE_DESCRIPTION("Simple hello module");
```

Makefile：

```makefile
KDIR ?= /path/to/linux
PWD  := $(shell pwd)

obj-m += hello.o

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
```

交叉编译：

```bash
make KDIR=/path/to/linux \
     ARCH=arm64 \
     CROSS_COMPILE=aarch64-linux-gnu-
```

开发板测试：

```bash
insmod hello.ko
dmesg | tail
rmmod hello
dmesg | tail
```

---

## 十三、模块加载问题

### 13.1 vermagic 不匹配

现象：

```text
invalid module format
```

查看：

```bash
modinfo hello.ko
uname -r
dmesg | tail
```

常见原因：

- 模块不是用当前运行内核源码编译的。
- `.config` 不一致。
- `LOCALVERSION` 不一致。
- 目标板运行的内核和你编译的内核不是同一个版本。

### 13.2 Unknown symbol

现象：

```text
Unknown symbol xxx
```

原因：

- 依赖模块未加载。
- 内核没有导出该符号。
- 配置项没有打开。

处理：

```bash
modprobe dependency_module
dmesg | tail
```

如果板子没有 `modprobe`，需要手动按依赖顺序 `insmod`。

---

## 十四、内核和设备树版本要匹配

内核驱动依赖设备树提供硬件资源。如果内核和 dtb 不匹配，常见问题：

- 驱动不 probe。
- GPIO 编号或 pinctrl 错误。
- 中断号错误。
- 时钟获取失败。
- 网口、MMC、USB 不工作。

检查当前设备树：

```bash
ls /proc/device-tree
cat /proc/device-tree/model
tr '\0' '\n' < /proc/device-tree/compatible
```

反编译 dtb：

```bash
dtc -I dtb -O dts board.dtb -o board.dts
```

检查驱动匹配：

```bash
dmesg | grep -i probe
ls /sys/bus/platform/devices
ls /sys/bus/platform/drivers
```

---

## 十五、常见启动失败排查

### 15.1 卡在 Starting kernel

优先检查：

- `console=` 是否正确。
- 设备树是否匹配。
- 内核是否启用串口 console。
- 是否需要 `earlycon`。

尝试：

```bash
setenv bootargs 'console=ttyS0,115200 earlycon loglevel=8 root=/dev/mmcblk0p2 rw rootwait'
```

### 15.2 VFS 无法挂载 root

典型日志：

```text
VFS: Cannot open root device "mmcblk0p2" or unknown-block(0,0)
Kernel panic - not syncing: VFS: Unable to mount root fs
```

排查：

- `root=` 是否正确。
- MMC/NAND/SATA/USB 驱动是否编译进内核。
- 对应文件系统是否编译进内核。
- 是否需要 `rootwait`。

如果 RootFS 是 ext4，确保：

```text
CONFIG_EXT4_FS=y
```

注意：根文件系统依赖的存储驱动和文件系统最好编译为 `y`，不要编译成模块。因为挂载 RootFS 前还无法从 RootFS 加载模块。

### 15.3 No working init found

说明 RootFS 已挂载，但找不到 init。

检查：

```bash
ls -l /sbin/init
ls -l /bin/sh
file /sbin/init
readelf -l /sbin/init
```

常见原因：

- `/sbin/init` 不存在。
- init 没有执行权限。
- 动态链接器缺失。
- C 库不匹配。

---

## 十六、建议练习

### 练习 1：编译并启动一次内核

目标：

- 编译 `Image` 和 `dtb`。
- 通过 TFTP 从 U-Boot 启动。
- 在 Linux 中查看 `/proc/cmdline`。

记录：

```bash
uname -a
cat /proc/cmdline
dmesg | grep -i "Machine model"
```

### 练习 2：打开一个内核配置项

目标：

- 用 `menuconfig` 打开一个驱动或文件系统选项。
- 重新编译。
- 确认 `.config` 中配置变化。

命令：

```bash
grep CONFIG_EXT4_FS .config
```

### 练习 3：编译外部 hello 模块

目标：

- 编译 `hello.ko`。
- 加载到开发板。
- 用 `dmesg` 看到 init/exit 日志。

命令：

```bash
insmod hello.ko
dmesg | tail
rmmod hello
dmesg | tail
```

---

## 十七、下一步学习方向

内核能编译和启动后，下一步应该学：

```text
Device Tree
  ↓
字符设备驱动
  ↓
platform 驱动
  ↓
GPIO / I2C / SPI / UART 驱动
  ↓
RootFS 构建和系统服务
```

设备树是内核和板级硬件之间的桥。驱动开发之前必须先理解设备树，否则经常会遇到 probe 不执行、资源获取失败、引脚不生效的问题。
