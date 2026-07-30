# 嵌入式 Linux 概述

这篇文档的目的不是讲某一个 API 或某一个命令，而是帮你把前面分散的知识串成一张完整地图。

你现在已经有了这些文档：

- C 语言深入
- GCC/G++ 与交叉编译
- Makefile
- Linux 系统编程
- 嵌入式 Linux 整体架构
- U-Boot
- Linux 内核编译
- Device Tree
- RootFS
- 字符设备驱动

这些内容不是并列堆在一起的，它们共同组成一条链路：

```text
写代码
  ↓
编译成目标平台可运行的程序
  ↓
放进根文件系统
  ↓
内核提供系统调用和驱动能力
  ↓
U-Boot 加载内核和设备树
  ↓
开发板从上电启动到应用运行
```

如果用一句话概括：

> 嵌入式 Linux 开发，就是让一块具体硬件板子启动 Linux，并让用户态应用通过内核和驱动稳定地使用硬件资源。

---

## 一、先建立一张总图

一套嵌入式 Linux 系统可以从两个方向看。

第一个方向是“启动方向”：

```text
上电
  ↓
BootROM            //初始化cpu内部寄存器，检测启动介质
  ↓
SPL / TF-A         //初始化片外内存，并加载u-boot代码
  ↓
U-Boot             //初始化板级硬件并读取linux内核镜像和设备树
  ↓
Linux Kernel
  ↓
RootFS             //挂载根目录
  ↓
init               //运行的第一个用户态进程，pid号为1
  ↓
应用程序
```

第二个方向是“软件分层方向”：

```text
应用程序
  ↓
C 库
  ↓
系统调用
  ↓
Linux 内核
  ↓
驱动
  ↓
设备树描述的硬件资源
  ↓
真实硬件
```

这两张图要同时记住：

- 启动方向回答：系统是怎么跑起来的。
- 软件分层方向回答：应用是怎么使用硬件的。

---

## 二、嵌入式 Linux 和单片机有什么不同

如果你有单片机基础，可以这样理解：

```text
单片机：
main 函数
  ↓
直接配置寄存器
  ↓
直接控制 GPIO / UART / SPI / I2C
```

嵌入式 Linux：

```text
应用程序
  ↓
open/read/write/ioctl
  ↓
Linux 驱动
  ↓
驱动根据设备树找到寄存器/GPIO/中断
  ↓
控制硬件
```

单片机里，你的代码通常直接操作寄存器；Linux 里，普通应用不能直接操作寄存器，要通过内核驱动。

原因：

- Linux 有内存保护，用户态和内核态隔离。
- Linux 同时运行多个进程，需要统一管理硬件资源。
- 驱动负责屏蔽硬件细节，应用通过统一接口访问。

通俗理解：

```text
应用程序像普通员工
内核像公司管理层
驱动像设备管理员
硬件像具体机器

普通员工不能直接拆机器，要通过设备管理员申请使用。
```

---

## 三、每一层到底负责什么

### 3.1 BootROM

BootROM 是芯片内部固化的代码，你通常改不了。

它负责：

- 芯片上电后最早执行。
- 判断从哪里启动：SD、eMMC、NAND、SPI Flash、USB 等。
- 加载第一阶段启动程序。

你需要知道：

- 启动模式通常由启动脚、拨码开关或 eFuse 决定。
- 如果串口完全没输出，可能问题还在 BootROM/SPL 之前。

### 3.2 SPL / TF-A

SPL 是小型启动程序，通常负责初始化 DDR。

TF-A 常见于 ARMv8 平台，负责安全世界和异常级别切换。

你需要知道：

- DDR 没初始化前，完整 U-Boot 运行不起来。
- 如果日志只到 SPL，很可能是 DDR、存储加载或板级电源时钟问题。

### 3.3 U-Boot

U-Boot 是你最常直接接触的 bootloader。

它负责：

- 提供启动命令行。
- 从 eMMC、SD、Flash、TFTP 加载内核和设备树。
- 设置 `bootargs`。
- 跳转到 Linux 内核。

典型命令：

```bash
tftp ${kernel_addr_r} Image
tftp ${fdt_addr_r} board.dtb
setenv bootargs 'console=ttyS0,115200 root=/dev/nfs rw nfsroot=192.168.1.10:/nfs/rootfs'
booti ${kernel_addr_r} - ${fdt_addr_r}
```

你要掌握：

- `printenv`
- `setenv`
- `saveenv`
- `bootargs`
- `bootcmd`
- TFTP/NFS 启动
- eMMC/SD 启动

### 3.4 Linux Kernel

内核是整个系统的核心。

它负责：

- 进程调度。
- 内存管理。
- 文件系统。
- 网络协议栈。
- 设备驱动。
- 系统调用。

应用看到的是：

```c
open();
read();
write();
ioctl();
socket();
pthread_create();
```

但这些背后都要进入内核。

### 3.5 Device Tree

设备树负责描述硬件。

它告诉内核：

- 这块板子是什么型号。
- 哪些外设启用。
- 外设寄存器地址是多少。
- 中断号是多少。
- GPIO、时钟、复位、pinctrl 怎么配置。

例子：

```dts
my_device@12340000 {
    compatible = "demo,my-device";
    reg = <0x0 0x12340000 0x0 0x1000>;
    interrupts = <GIC_SPI 45 IRQ_TYPE_LEVEL_HIGH>;
    status = "okay";
};
```

驱动靠 `compatible` 匹配设备：

```c
static const struct of_device_id my_match[] = {
    { .compatible = "demo,my-device" },
    { }
};
```

### 3.6 RootFS

RootFS 是根文件系统。

它提供：

- `/bin/sh`
- `/sbin/init`
- `/lib/libc.so`
- `/etc/inittab`
- `/dev`
- `/proc`
- `/sys`
- 你的应用程序

如果没有 RootFS，内核启动后无法进入用户态。

最小启动链：

```text
Kernel 挂载 RootFS
  ↓
执行 /sbin/init
  ↓
init 执行 /etc/init.d/rcS
  ↓
启动 Shell 或应用
```

### 3.7 应用程序

应用程序运行在用户态。

它做业务逻辑，比如：

- 采集传感器数据。
- 控制电机。
- 上传网络数据。
- 显示界面。
- 保存日志。

它通过这些方式使用系统能力：

```c
open("/dev/xxx", O_RDWR);       // 访问设备
read(fd, buf, len);             // 读取数据
write(fd, buf, len);            // 写入数据
ioctl(fd, CMD, arg);            // 发送控制命令
socket(...);                    // 网络通信
pthread_create(...);            // 多线程
```

---

## 四、从“写代码”到“板子运行”的完整链路

假设你写了一个应用 `sensor_app.c`，它要读取 `/dev/demo_sensor`。

完整流程是：

```text
1. 写 C 代码
2. 用交叉编译器编译
3. 用 Makefile 自动化构建
4. 把程序放进 RootFS
5. 确保内核里有对应驱动
6. 确保设备树里有对应硬件节点
7. U-Boot 加载 Kernel 和 dtb
8. Kernel 挂载 RootFS
9. init 启动系统
10. 运行 sensor_app
11. sensor_app open /dev/demo_sensor
12. 系统调用进入内核驱动
13. 驱动访问硬件
14. 数据返回给应用
```

对应到已有文档：

| 步骤 | 对应文档 |
|------|----------|
| 写 C 代码 | `c_language_deep.md` |
| 编译 | `gcc_and_g++.md` |
| 自动构建 | `makefile.md` |
| 系统 API | `linux_system_programming.md` |
| 启动链 | `embedded_linux_overview.md` |
| U-Boot | `uboot_bootloader.md` |
| 内核编译 | `linux_kernel_build.md` |
| 硬件描述 | `device_tree.md` |
| 根文件系统 | `rootfs_build.md` |
| 驱动入口 | `linux_driver_basic.md` |

---

## 五、用户态访问硬件的完整例子

### 5.1 用户态代码

```c
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

int main(void) {
    char buf[64] = {0}; //初始化为0

    /*
     * 应用程序打开设备节点。
     * 这个 /dev/demo_chrdev 由驱动创建。
     */
    int fd = open("/dev/demo_chrdev", O_RDWR);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    /* 写数据给驱动 */
    write(fd, "hello", 5);

    /* 从驱动读数据 */
    lseek(fd, 0, SEEK_SET);
    read(fd, buf, sizeof(buf) - 1);

    printf("read: %s\n", buf);

    close(fd);
    return 0;
}
```

### 5.2 驱动侧

```c
static const struct file_operations demo_fops = {
    .owner = THIS_MODULE,
    .open = demo_open,
    .read = demo_read,
    .write = demo_write,
    .unlocked_ioctl = demo_ioctl,
    .release = demo_release,
};
```

当应用调用：

```c
write(fd, "hello", 5);
```

内核会进入：

```c
demo_write(...)
```

这就是用户态和驱动之间的对应关系。

### 5.3 设备树侧

如果驱动是 platform 驱动，还需要设备树节点：

```dts
demo_device@12340000 {
    compatible = "demo,my-device";
    reg = <0x0 0x12340000 0x0 0x1000>;
    status = "okay";
};
```

驱动通过 `compatible` 匹配后执行 `probe`：

```c
static const struct of_device_id demo_match[] = {
    { .compatible = "demo,my-device" },
    { }
};
```

### 5.4 三者关系

```text
应用程序
  ↓ open/read/write/ioctl
/dev/demo_chrdev
  ↓
字符设备驱动
  ↓ probe
platform_driver
  ↓ compatible 匹配
Device Tree 节点
  ↓ reg/gpio/irq/pinctrl
真实硬件
```

---

## 六、为什么学习顺序很重要

如果直接学驱动，很容易遇到这些问题：

- 驱动代码看懂了，但不知道为什么 probe 没执行。
- 设备树改了，但不知道 dtb 有没有被 U-Boot 加载。
- 应用打开 `/dev/xxx` 失败，但不知道是驱动没加载还是 RootFS 没创建设备节点。
- 内核启动失败，但不知道是 `bootargs`、RootFS、内核配置还是设备树问题。

所以建议学习顺序是：

```text
1. C 语言底层基础
2. GCC/G++ 和交叉编译
3. Makefile
4. Linux 系统编程
5. 嵌入式 Linux 整体架构
6. U-Boot
7. Linux 内核编译
8. Device Tree
9. RootFS
10. 字符设备驱动
11. platform 驱动
12. GPIO/I2C/SPI/UART 驱动
13. Buildroot/Yocto/系统裁剪/OTA
```

通俗讲：

```text
先学怎么写程序
再学怎么把程序编到板子能运行
再学板子怎么启动
再学内核怎么识别硬件
再学应用怎么通过驱动使用硬件
```

---

## 七、几个关键概念之间的关系

### 7.1 GCC、Makefile、交叉编译

GCC 是编译器。

Makefile 是自动化编译规则。

交叉编译是“在开发机上编译出开发板能运行的程序”。

关系：

```text
Makefile 调用交叉编译器
  ↓
aarch64-linux-gnu-gcc 编译 C 代码
  ↓
生成 ARM64 可执行文件
  ↓
放到 RootFS
  ↓
开发板运行
```

### 7.2 U-Boot、Kernel、RootFS

U-Boot 不负责运行应用。

Kernel 不负责提供命令行工具。

RootFS 不负责管理硬件。

它们分工是：

```text
U-Boot：把内核加载起来
Kernel：管理硬件和系统资源
RootFS：提供用户态环境
```

### 7.3 Device Tree 和 Driver

设备树不操作硬件，它只是描述硬件。

驱动才是真正操作硬件的代码。

关系：

```text
Device Tree：这里有一个设备，地址是 0x12340000，中断号是 45
Driver：我支持 demo,my-device，我来操作这个设备
Kernel：你们匹配成功，调用 probe
```

### 7.4 `/dev` 和驱动

`/dev/xxx` 不是普通文件，它是设备节点。

应用打开 `/dev/xxx`，实际上是在访问内核驱动。

```text
/dev/demo_chrdev
  ↓
主设备号 major
  ↓
找到对应字符设备驱动
  ↓
调用 file_operations
```

---

## 八、常见问题应该从哪一层查

### 8.1 板子没有任何串口输出

优先查：

```text
电源
串口线
波特率
启动模式
BootROM
SPL
```

这时还没到 Linux。

### 8.2 U-Boot 能进，Linux 起不来

优先查：

```text
Image 是否加载成功
dtb 是否加载成功
booti/bootz/bootm 是否用对
bootargs 是否正确
console 是否正确
```

### 8.3 Linux 启动了，但找不到 RootFS

优先查：

```text
root= 参数
rootwait
文件系统驱动是否编进内核
存储驱动是否编进内核
NFS 配置是否正确
```

### 8.4 进入系统了，但没有 `/dev/xxx`

优先查：

```text
驱动是否加载
probe 是否执行
device_create 是否成功
devtmpfs 是否挂载
udev/mdev 是否运行
```

### 8.5 驱动 probe 没执行

优先查：

```text
设备树节点 status 是否 okay
compatible 是否一致
dtb 是否是当前启动的版本
驱动是否编译进内核或模块是否加载
```

### 8.6 应用运行提示 not found

优先查：

```bash
file app
readelf -l app
readelf -d app
```

常见不是文件不存在，而是动态链接器或动态库不存在。

---

## 九、一条典型开发路线

假设你要做一个“读取 I2C 温度传感器并上传网络”的项目。

会涉及：

```text
1. 应用层
   - 多线程
   - socket
   - 配置文件
   - 日志

2. 驱动层
   - I2C 驱动
   - 字符设备或 IIO 子系统

3. 设备树
   - I2C 控制器 status = okay
   - 添加 temp_sensor@48 节点
   - 配置 pinctrl

4. 内核
   - 打开 I2C 控制器驱动
   - 打开传感器驱动或编译自己的驱动

5. RootFS
   - 放入应用
   - 放入依赖库
   - 配置启动脚本

6. U-Boot
   - 加载正确 Image 和 dtb
   - 设置 rootfs 启动参数
```

你可以看到，实际项目很少只涉及一个知识点，而是多层协作。

---

## 十、建议你怎么使用这些文档

建议不要从头硬背。

更好的方式是按任务驱动：

### 第一阶段：把系统跑起来

看：

- `embedded_linux_overview.md`
- `uboot_bootloader.md`
- `linux_kernel_build.md`
- `rootfs_build.md`

目标：

- 能通过 U-Boot 启动内核。
- 能挂载 RootFS。
- 能进入 shell。

### 第二阶段：理解用户态

看：

- `c_language_deep.md`
- `gcc_and_g++.md`
- `makefile.md`
- `linux_system_programming.md`

目标：

- 能交叉编译应用。
- 能用文件、进程、线程、socket。
- 能把应用放到 RootFS 运行。

### 第三阶段：进入硬件

看：

- `device_tree.md`
- `linux_driver_basic.md`

目标：

- 能看懂设备树节点。
- 能写一个字符设备驱动。
- 能用应用访问 `/dev/xxx`。

### 第四阶段：深入外设驱动

后续建议补：

- `platform_driver.md`
- `gpio_driver.md`
- `i2c_spi_driver.md`
- `uart_driver.md`
- `debug_tools.md`

目标：

- 驱动能从设备树获取硬件资源。
- 能处理中断、GPIO、I2C、SPI、UART。
- 能系统性排查板级问题。

---

## 十一、最重要的调试命令地图

### U-Boot 阶段

```bash
printenv
bdinfo
mmc list
mmc part
ls mmc 0:1
ping ${serverip}
tftp ${kernel_addr_r} Image
booti ${kernel_addr_r} - ${fdt_addr_r}
```

### Kernel 阶段

```bash
dmesg
cat /proc/cmdline
cat /proc/interrupts
cat /proc/devices
cat /proc/meminfo
uname -a
```

### Device Tree 阶段

```bash
cat /proc/device-tree/model
tr '\0' '\n' < /proc/device-tree/compatible
ls /sys/bus/platform/devices
dtc -I dtb -O dts board.dtb -o board.dts
```

### RootFS 阶段

```bash
ls -l /sbin/init
ls -l /bin/sh
mount
ls /dev
ps
```

### 应用阶段

```bash
file app
readelf -l app
readelf -d app
strace ./app
gdbserver :1234 ./app
```

### 驱动阶段

```bash
lsmod
modinfo demo.ko
insmod demo.ko
rmmod demo
dmesg | tail
ls -l /dev/xxx
cat /proc/devices
```

---

## 十二、最后总结

嵌入式 Linux 的知识很多，但不要把它看成一堆散点。它的主线很清楚：

```text
板子怎么启动     //bootrom spl u-boot
  ↓
内核怎么加载     //u-boot跳转 内核自解压 初始化
  ↓
硬件怎么描述     //内核读取设备树，然后确定设备节点
  ↓
驱动怎么匹配硬件   //主要是probe函数
  ↓
RootFS 怎么提供用户态环境  //提供目录 库 init脚本
  ↓
应用怎么通过系统调用使用驱动和硬件 //应用 内核 设备树 硬件
```

你学习时要不断问自己三个问题：

1. 我现在的问题发生在哪一层？
2. 这一层依赖上一层提供了什么？
3. 这一层又给下一层提供了什么？

只要能按层定位问题，嵌入式 Linux 就不会是一团乱麻，而是一套可以逐层拆解的系统。
