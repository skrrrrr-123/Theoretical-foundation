# RootFS 根文件系统构建指南

RootFS 是 Root File System，根文件系统。Linux 内核启动后，必须挂载一个根文件系统，并执行第一个用户态程序 `init`。如果没有 RootFS，内核只能启动到一半，无法进入正常用户态。

学习目标：

- 理解 RootFS 必须包含哪些目录和文件。
- 能用 BusyBox 手工制作一个最小 RootFS。
- 能配置 `/dev`、`/proc`、`/sys`、`/tmp` 等运行环境。
- 能使用 NFS RootFS 做开发调试。
- 能理解 Buildroot 的基本工作流。
- 能排查常见 RootFS 启动失败。

---

## 一、RootFS 在系统中的位置

启动链：

```text
U-Boot                              
  ↓
Linux Kernel
  ↓
挂载 RootFS
  ↓
执行 /sbin/init
  ↓
启动 Shell / 服务 / 应用
```

```
u-boot
- 初始化硬件（时钟、DDR、串口、网卡等）
- 从 Flash/SD/网络 加载内核镜像（Image）到内存
- 加载设备树（DTB）到内存
- 设置 bootargs 启动参数（告诉内核：根文件系统在哪、串口用哪个）
- 跳转到内核入口地址

Linux Kernel
- 解压自身（如果是 zImage）
- 解析 DTB，了解这板子上有什么硬件
- 初始化内核子系统（内存管理、调度器、中断等）
- 驱动 probe（根据设备树匹配并初始化各个硬件驱动）
- 准备挂载根文件系统

挂载 RootFS
-内核根据 bootargs 中的 root= 参数，找到并挂载根文件系统：
-root=/dev/mmcblk0p2    → 从 eMMC 第 2 分区挂载 ext4
-root=/dev/nfs          → 通过 NFS 从开发机挂载（开发阶段）
-挂载成功后，内核就能访问 /bin、/lib、/sbin 等目录了。
-如果挂载失败 → kernel panic，提示找不到 RootFS。

执行 /sbin/init
-这是整个系统中第一个用户态进程（PID = 1）。
-内核做完自己的初始化后，最后一招就是：
-try to run /sbin/init
  失败 → try to run /etc/init
  失败 → try to run /bin/sh
  都失败 → kernel panic: "No working init found"
-init 的身份很特殊：
-PID 永远是 1
-内核会"保护"它，它不能被 kill
-如果 init 进程死了，整个系统直接崩溃

启动 Shell / 服务 / 应用
-init 进程启动后，由它来拉起整个用户态世界。根据系统复杂度，有几种情况：
-最简单（BusyBox init）：
-/sbin/init → 执行 /etc/init.d/rcS → 启动脚本 → 最后 exec /bin/sh
-你得到一个 shell，手动运行程序。
-中等（sysvinit）：
-/sbin/init → 读取 /etc/inittab → 按 runlevel 执行 /etc/init.d/ 下的脚本
-复杂（systemd）：
-systemd → 并行启动各种 service（网络、日志、dbus、业务应用等）
```

RootFS 提供：

- 基础命令：`ls`、`sh`、`mount`、`ifconfig` 等。
- C 运行库：`libc.so`、动态链接器。
- 设备节点：`/dev/console`、`/dev/null`、`/dev/ttyS0`。
- 配置文件：`/etc/inittab`、网络配置、启动脚本。
- 应用程序和服务。

如果内核提示：

```text
Kernel panic - not syncing: No working init found
```

说明内核已经尝试进入用户态，但找不到可执行的 init。

---

## 二、RootFS 必要目录

最小 RootFS 目录：

```text
rootfs/
├── bin        # 普通用户命令，如 sh、ls、cat
├── sbin       # 系统管理命令，如 init、mount
├── lib        # 动态库
├── etc        # 配置文件
├── dev        # 设备节点
├── proc       # procfs 挂载点
├── sys        # sysfs 挂载点
├── tmp        # 临时目录
├── usr
│   ├── bin
│   └── sbin
└── var
```

创建目录：

```bash
mkdir -p rootfs/{bin,sbin,lib,etc,dev,proc,sys,tmp,usr/bin,usr/sbin,var}
chmod 1777 rootfs/tmp
```

`chmod 1777 /tmp` 的含义：

- 所有人可读写。
- sticky bit 防止普通用户删除别人的文件。

---

## 三、BusyBox 简介

BusyBox 把很多常用 Linux 命令集成到一个可执行文件里，适合嵌入式系统。

它可以提供：

```text
sh ls cp mv rm cat echo mount init ifconfig udhcpc ps top dmesg ...
```

典型结构：

```text
/bin/busybox
/bin/sh -> busybox
/bin/ls -> busybox
/sbin/init -> busybox
```

当执行 `/bin/ls` 时，其实运行的是 BusyBox，但 BusyBox 会根据 `argv[0]` 判断要执行哪个 applet。

---

## 四、编译 BusyBox

下载并配置：

```bash
tar xf busybox-1.36.1.tar.bz2
cd busybox-1.36.1

make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- defconfig
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- menuconfig
```

常见配置：

```text
Settings  --->
  [*] Build static binary (no shared libs)
```

静态链接优点：

- RootFS 不需要复制动态库。
- 最小系统更容易启动。

缺点：

- BusyBox 文件更大。
- 某些功能依赖动态库时不方便。

编译安装：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- -j$(nproc)
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- CONFIG_PREFIX=/path/to/rootfs install
```

安装后会生成：

```text
rootfs/bin/busybox
rootfs/bin/sh
rootfs/bin/ls
rootfs/sbin/init
...
```

---

## 五、动态链接 RootFS

如果 BusyBox 或应用是动态链接，需要把目标板运行库复制到 RootFS。

查看程序依赖：

```bash
aarch64-linux-gnu-readelf -l busybox | grep interpreter
aarch64-linux-gnu-readelf -d busybox | grep NEEDED
```

示例输出：

```text
[Requesting program interpreter: /lib/ld-linux-aarch64.so.1]
0x0000000000000001 (NEEDED) Shared library: [libc.so.6]
```

RootFS 中必须有：

```text
/lib/ld-linux-aarch64.so.1
/lib/libc.so.6
```

可以从工具链 sysroot 复制：

```bash
SYSROOT=$(aarch64-linux-gnu-gcc -print-sysroot)

cp -a $SYSROOT/lib/ld-linux-aarch64.so.1 rootfs/lib/
cp -a $SYSROOT/lib/libc.so.6 rootfs/lib/
```

如果程序运行时报：

```text
not found
```

但文件明明存在，常见原因就是动态链接器路径不存在。

---

## 六、设备节点

最小 RootFS 至少需要几个基础设备节点。

手工创建：

```bash
sudo mknod -m 600 rootfs/dev/console c 5 1
sudo mknod -m 666 rootfs/dev/null c 1 3
sudo mknod -m 666 rootfs/dev/zero c 1 5
sudo mknod -m 666 rootfs/dev/tty c 5 0
```

说明：

| 节点 | 类型 | 作用 |
|------|------|------|
| `/dev/console` | 字符设备 | 内核控制台 |
| `/dev/null` | 字符设备 | 丢弃输出 |
| `/dev/zero` | 字符设备 | 读出 0 |
| `/dev/tty` | 字符设备 | 当前终端 |

更推荐的方式是开启内核配置：

```text
CONFIG_DEVTMPFS=y
CONFIG_DEVTMPFS_MOUNT=y
```

这样内核会自动挂载 devtmpfs 并创建设备节点。

---

## 七、挂载 proc、sys、devtmpfs

RootFS 启动后需要挂载伪文件系统：

```bash
mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev
mount -t tmpfs none /tmp        #这些挂载是在init时自动挂载的
```

它们的作用：

| 挂载点 | 说明 |
|--------|------|
| `/proc` | 进程、内核参数、命令行、中断等 |
| `/sys` | 设备模型、驱动、总线、class |
| `/dev` | 设备节点 |
| `/tmp` | 临时文件，通常放在内存中 |

如果没有 `/proc`，很多命令无法正常工作：

```bash
ps
top
mount
```

---

## 八、BusyBox init 配置

BusyBox init 默认读取：

```text
/etc/inittab
```

示例：

```text
# 系统启动时执行 rcS
::sysinit:/etc/init.d/rcS

# 打开串口登录 Shell
ttyS0::respawn:/bin/sh

# Ctrl+Alt+Del 时重启
::ctrlaltdel:/sbin/reboot

# 关机前卸载文件系统
::shutdown:/bin/umount -a -r
```

字段大致格式：

```text
id:runlevels:action:process
```

嵌入式 BusyBox 中常用：

- `sysinit`：启动时执行一次。
- `respawn`：进程退出后自动重启。
- `shutdown`：关机时执行。

---

## 九、启动脚本 rcS

创建目录：

```bash
mkdir -p rootfs/etc/init.d
```

`rootfs/etc/init.d/rcS`：

```sh
#!/bin/sh

# 挂载内核伪文件系统
mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev
mount -t tmpfs none /tmp

#挂载点	类型	本质	存什么
/proc	procfs	    虚拟，内核实时生成	 内核运行信息（CPU、内存、进程）
/sys	sysfs	    虚拟，内核实时生成	硬件设备模型（设备、总线、驱动）
/dev	devtmpfs	虚拟，自动生成	      设备节点（用户态访问硬件的接口）
/tmp	tmpfs	    基于内存	        临时文件，断电丢失


# 设置主机名
hostname demo-board

# 启动网络，具体网卡名可能是 eth0、end0、enp1s0 等
ifconfig lo up
ifconfig eth0 up

# 使用 DHCP 获取 IP，若没有 udhcpc 可先注释
udhcpc -i eth0 &

echo "RootFS boot complete"
```

加执行权限：

```bash
chmod +x rootfs/etc/init.d/rcS
```

注意：脚本第一行必须是有效解释器，例如 `#!/bin/sh`。如果 `/bin/sh` 不存在，脚本无法执行。

---

## 十、最小 RootFS 示例

假设 BusyBox 已经安装到 `rootfs`：

```bash
mkdir -p rootfs/{proc,sys,dev,tmp,etc/init.d}
chmod 1777 rootfs/tmp
```

`rootfs/etc/inittab`：

```text
::sysinit:/etc/init.d/rcS
ttyS0::respawn:/bin/sh
::shutdown:/bin/umount -a -r
```

`rootfs/etc/init.d/rcS`：

```sh
#!/bin/sh

mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev
mount -t tmpfs none /tmp

echo "Welcome to minimal embedded Linux"
```

权限：

```bash
chmod +x rootfs/etc/init.d/rcS
```

如果用静态 BusyBox，这个 RootFS 已经可以作为最小系统启动。

---

## 十一、NFS RootFS

开发阶段常用 NFS RootFS：

```text
开发机导出 /nfs/rootfs
开发板通过网络挂载它作为 /
```

优点：

- 不用频繁烧录。
- 修改文件后开发板立即可见。
- 适合调试应用和驱动模块。

开发机 `/etc/exports` 示例：

```text
/nfs/rootfs *(rw,sync,no_root_squash,no_subtree_check)
```

重启 NFS 服务：

```bash
sudo exportfs -ra
sudo systemctl restart nfs-kernel-server
```

U-Boot `bootargs`：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/nfs rw \
nfsroot=192.168.1.10:/nfs/rootfs,tcp,v3 \
ip=192.168.1.100:192.168.1.10:192.168.1.1:255.255.255.0::eth0:off'
```

内核配置需要：

```text
CONFIG_NFS_FS=y
CONFIG_ROOT_NFS=y
CONFIG_IP_PNP=y
CONFIG_IP_PNP_DHCP=y
CONFIG_IP_PNP_BOOTP=y
```

如果根文件系统要通过网口挂载，网卡驱动也必须编译进内核，不能是模块。

---

## 十二、制作 ext4 RootFS 镜像

创建空镜像：

```bash
dd if=/dev/zero of=rootfs.ext4 bs=1M count=256
mkfs.ext4 rootfs.ext4
```

挂载并复制：

```bash
mkdir mnt
sudo mount rootfs.ext4 mnt
sudo cp -a rootfs/* mnt/
sync
sudo umount mnt
```

烧录到分区：

```bash
sudo dd if=rootfs.ext4 of=/dev/sdX2 bs=4M status=progress
sync
```

注意：

- `/dev/sdX2` 要确认清楚，避免写错磁盘。
- 产品中常使用脚本和分区表工具自动生成镜像。

---

## 十三、只读 RootFS

产品中常把 RootFS 做成只读，减少异常断电导致的损坏。

常见方案：

```text
只读 squashfs RootFS
  +
可写 data 分区
  +
tmpfs /tmp /run
```

优点：

- 断电更安全。
- 系统文件不容易被破坏。
- 适合 OTA A/B 升级。

缺点：

- 系统配置不能直接写根分区。
- 应用数据要明确放到 data 分区。

挂载示例：

```bash
mount -t tmpfs none /tmp
mount /dev/mmcblk0p3 /data
```

---

## 十四、Buildroot 入门

Buildroot 可以自动生成：

- 交叉工具链。
- RootFS。
- BusyBox。
- 第三方库。
- 内核和 U-Boot。

基本流程：

```bash
tar xf buildroot-2024.02.tar.gz
cd buildroot-2024.02
make menuconfig                    #图形化的配置界面
make -j$(nproc)                    #编译
```

常见配置入口：

```text
Target options
Toolchain
System configuration
Kernel
Bootloaders
Target packages
Filesystem images
```

输出目录：

```text
output/
├── images/       # rootfs.ext4、Image、dtb 等镜像
├── target/       # 目标 RootFS 内容
├── host/         # 主机工具和交叉工具链
└── build/        # 软件包构建目录
```

常用命令：

```bash
make menuconfig                
make linux-menuconfig         #配置linux内核
make busybox-menuconfig       #决定哪些命令可用
make clean
```

如果只是学习和小型项目，Buildroot 比 Yocto 更容易上手。

---

## 十五、把自己的应用加入 RootFS

简单做法：手动复制到 RootFS。

```bash
cp my_app rootfs/usr/bin/
chmod +x rootfs/usr/bin/my_app
```

启动脚本中运行：

```sh
# 后台启动业务应用
/usr/bin/my_app &
```

更规范的做法：

- Buildroot 中写 package。
- Yocto 中写 recipe。
- 或用项目自己的 install 脚本安装到 `DESTDIR`。

应用依赖动态库时，记得检查：

```bash
readelf -d my_app | grep NEEDED
```

---

## 十六、常见启动问题

### 16.1 No working init found

排查：

```bash
ls -l rootfs/sbin/init
ls -l rootfs/bin/sh
file rootfs/sbin/init
readelf -l rootfs/sbin/init
```

可能原因：

- `/sbin/init` 不存在。
- init 没有执行权限。
- `/bin/sh` 不存在。
- 动态链接器缺失。
- `root=` 指错了分区。

临时测试：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait init=/bin/sh'
```

如果指定 `init=/bin/sh` 能进入 shell，说明 RootFS 基本可用，问题在 init 配置或启动脚本。

### 16.2 程序提示 not found

现象：

```bash
./my_app: not found
```

但文件存在。常见原因：

- 动态链接器不存在。
- 依赖库不存在。
- 程序架构不对。

排查：

```bash
file my_app
readelf -l my_app | grep interpreter
readelf -d my_app | grep NEEDED
```

### 16.3 权限问题

检查：

```bash
ls -l /sbin/init
ls -l /etc/init.d/rcS
```

修正：

```bash
chmod +x /etc/init.d/rcS
chmod +x /usr/bin/my_app
```

### 16.4 `/dev` 没有设备节点

检查内核配置：

```text
CONFIG_DEVTMPFS=y
CONFIG_DEVTMPFS_MOUNT=y
```

手动挂载：

```bash
mount -t devtmpfs none /dev
```

### 16.5 NFS RootFS 挂载失败

排查：

- 开发板和开发机网络是否通。
- 内核是否支持 NFS RootFS。
- NFS 服务是否启动。
- `/etc/exports` 是否正确。
- 防火墙是否拦截。

查看 U-Boot 参数：

```bash
printenv bootargs
```

进入系统后查看：

```bash
cat /proc/cmdline
```

---

## 十七、建议练习

### 练习 1：制作静态 BusyBox RootFS

目标：

- 编译静态 BusyBox。
- 写 `/etc/inittab` 和 `/etc/init.d/rcS`。
- 通过 NFS 启动到 shell。

### 练习 2：运行自己的应用

目标：

- 交叉编译一个 hello 程序。
- 复制到 `/usr/bin`。
- 在 rcS 中后台启动。

`hello.c`：

```c
#include <stdio.h>
#include <unistd.h>

int main(void) {
    while (1) {
        printf("hello from app\n");
        sleep(1);
    }
    return 0;
}
```

编译：

```bash
aarch64-linux-gnu-gcc hello.c -o hello
cp hello rootfs/usr/bin/
```

### 练习 3：切换 init

分别测试：

```bash
init=/bin/sh
init=/sbin/init
```

理解内核进入用户态时到底执行了哪个程序。

---

## 十八、学习重点总结

RootFS 的核心检查点：

```text
/sbin/init 是否存在
/bin/sh 是否存在
动态链接器和 libc 是否存在
/dev/console 是否存在或 devtmpfs 是否启用
/proc /sys /dev 是否挂载
启动脚本是否有执行权限
root= 参数是否正确
```

开发阶段建议：

```text
TFTP 加载内核和 dtb
NFS 挂载 RootFS
应用和模块直接复制到 NFS RootFS
用串口 + dmesg + strace 调试
```

产品阶段再考虑：

```text
ext4 / squashfs 镜像
只读 RootFS
data 分区
systemd 或 BusyBox init
OTA 升级
A/B 分区
```
