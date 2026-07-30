# 嵌入式 Linux 前置基础知识

这篇文档是进入嵌入式 Linux 之前建议补齐的基础。你已经学过 STM32 外设和 FreeRTOS，这很有帮助，因为你已经理解了 GPIO、UART、I2C、SPI、中断、任务、互斥、队列这些嵌入式概念。

但 Linux 和 STM32 裸机/RTOS 最大的区别是：

```text
STM32 / FreeRTOS：
应用代码通常直接操作外设、寄存器、中断和任务。

嵌入式 Linux：
应用运行在用户态，不能直接操作硬件。
硬件由内核驱动管理。
硬件信息由设备树描述。
应用通过系统调用、/dev、/sys、socket 等接口访问系统能力。
```

所以你需要补齐下面 7 类前置知识：

1. Linux 基础命令和目录结构。
2. 计算机体系结构基础。
3. C 语言工程能力。
4. Linux 用户态系统编程。
5. 基础网络知识。
6. Shell 脚本基础。
7. 数据结构基础。

---

## 一、Linux 基础命令和目录结构

### 1.1 为什么要先学 Linux 命令

嵌入式 Linux 开发大多数时间不是在 IDE 里点按钮，而是在终端里：

- 编译内核。
- 编译 U-Boot。
- 制作 RootFS。
- 拷贝文件到 NFS。
- 查看串口日志。
- 查看内核日志。
- 检查设备节点。
- 启动、停止、调试应用。

你至少要能在 Linux 终端里完成基本操作。

---

### 1.2 常用目录结构

Linux 根目录通常长这样：

```text
/
├── bin        # 基础命令，如 ls、cp、sh                                  #所有用户都可操作的命令
├── sbin       # 系统管理命令，如 init、reboot、ifconfig                  #root用户和系统管理需要的命令
├── lib        # 动态库和内核模块                                         #交叉编译所需要的动态库都在这里
├── etc        # 配置文件                                                #系统配置文件，比如说各种网络配置，远程，用户信息
├── dev        # 设备节点                                                 #存放的一般是内核暴露出来的接口，用户调用来驱动
├── proc       # 内核和进程信息，虚拟文件系统                              #调试时经常读 /proc 获取系统状态，比如 cat /proc/meminfo 查看内存使用
├── sys        # 设备模型、驱动、总线信息，虚拟文件系统                     #很多信息，比如设备树，网卡信息等，dev就是数据流，读写这样的，然后sys是控制流，用来写驱动的属性	
├── tmp        # 临时目录
├── usr        # 用户程序和库
├── var        # 日志、缓存、运行时数据                                    #嵌入式系统通常用 tmpfs 挂载或限制日志大小
├── home       # 普通用户目录
└── root       # root 用户目录                           
```

嵌入式开发重点关注：

| 目录 | 作用 |
|------|------|
| `/dev` | 设备节点，如 `/dev/ttyS0`、`/dev/i2c-1`、`/dev/spidev0.0`                    dev就是数据流，读写这样的 |
| `/proc` | 内核状态，如 `/proc/cmdline`、`/proc/interrupts` |
| `/sys` | 设备和驱动模型，如 `/sys/class/gpio`、`/sys/bus/i2c/devices`             sys是控制流，用来写驱动的属性 |
| `/etc` | 启动脚本和配置 |
| `/lib/modules` | 内核模块 `.ko` |
| `/bin`、`/sbin` | BusyBox 或基础命令 |

---

### 1.3 文件查看命令

```bash
ls                  # 查看当前目录
ls -l               # 查看详细信息
ls -a               # 显示隐藏文件
pwd                 # 查看当前路径
tree                # 树状显示目录，需要安装 tree
```

示例：

```bash
ls -l /dev/ttyS0
```

输出可能类似：

```text
crw-rw---- 1 root dialout 4, 64 Jun  7 10:00 /dev/ttyS0
```

解释：

```text
c             字符设备
rw-rw----     权限
root dialout  所有者和组
4, 64         主设备号和次设备号
/dev/ttyS0    设备节点
```

对于驱动开发，看到 `/dev/xxx` 时要想到：这不是普通文件，而是设备节点。

---

### 1.4 文件操作命令

```bash
cp src dst           # 复制文件
cp -a rootfs newfs   # 保留权限、符号链接等属性复制目录
mv old new           # 移动或重命名
rm file              # 删除文件
rm -rf dir           # 递归删除目录，谨慎使用
mkdir dir            # 创建目录
mkdir -p a/b/c       # 递归创建目录
touch file           # 创建空文件或更新时间戳
```

嵌入式 RootFS 复制时要用 `cp -a`：

```bash
cp -a rootfs/* /nfs/rootfs/     #   -a带上属性复制
```

原因：

- 保留符号链接。
- 保留权限。
- 保留设备节点。
- 保留文件属性。

如果用普通 `cp`，RootFS 可能被复制坏。

---

### 1.5 文本查看和搜索

```bash
cat file             # 一次性输出文件
less file            # 分页查看
head file            # 查看前 10 行
tail file            # 查看后 10 行
tail -f log.txt      # 持续跟踪日志
grep "error" file    # 搜索文本
grep -r "pattern" .  # 递归搜索
```

查看内核命令行：

```bash
cat /proc/cmdline
```

搜索内核日志：

```bash
dmesg | grep -i error     #dmesg查看内核启动以及运行日志
dmesg | grep -i i2c
dmesg | grep -i mmc       #查看环形缓存区
```

说明：

- `|` 是管道，把前一个命令输出交给后一个命令。
- `grep -i` 忽略大小写。

---

### 1.6 权限命令

```bash
chmod +x app              # 添加可执行权限
chmod 755 app             # 所有者可读写执行，其他人可读执行
chown root:root file      # 修改所有者和组
sudo command              # 以管理员权限执行
```

权限格式：

```text
rwxr-xr-x
│││││││││
││││││└┴┴ 其他用户权限
│││└┴┴   同组用户权限
└┴┴      所有者权限
```

常见问题：

```bash
./app: Permission denied
```

处理：

```bash
chmod +x app
```

启动脚本也必须有执行权限：

```bash
chmod +x /etc/init.d/rcS
```

---

### 1.7 进程查看命令

```bash
ps                  # 查看当前终端进程
ps aux              # 查看所有进程  内含cpu/内存信息等
top                 # 动态查看 CPU/内存
kill PID            # 发送 SIGTERM 结束进程
kill -9 PID         # 强制结束进程
pidof app           # 查找进程 PID
```

示例：

```bash
ps aux | grep my_app
kill $(pidof my_app)
```

嵌入式中常用：

```bash
ps
top
cat /proc/meminfo
cat /proc/cpuinfo
```

---

### 1.8 挂载命令

Linux 访问文件系统需要挂载。

```bash
mount                         # 查看当前挂载
mount -t proc none /proc      # 挂载 procfs
mount -t sysfs none /sys      # 挂载 sysfs
mount -t devtmpfs none /dev   # 挂载 devtmpfs
umount /mnt                   # 卸载
```

RootFS 启动脚本常见：

```sh
#!/bin/sh

# 挂载内核伪文件系统
mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev        #挂载我的理解就是，将独立出来的东西放在指定目录下，让系统可查看
```

如果 `/proc` 没挂载：

- `ps` 可能不能用。
- `/proc/cmdline` 看不到。
- 很多系统工具异常。

---

### 1.9 磁盘和空间命令

```bash
df -h               # 查看文件系统空间
du -sh dir          # 查看目录大小
free -h             # 查看内存
sync                # 把缓存写入磁盘
```

拷贝文件到 SD 卡、U 盘、eMMC 分区后，建议执行：

```bash
sync
```

否则突然拔卡可能导致文件没真正写进去。

---

## 二、计算机体系结构基础

### 2.1 为什么要懂体系结构

STM32 裸机开发中，你已经接触过：

- 寄存器。
- 中断。
- 外设总线。
- DMA。
- Flash 和 SRAM。

Linux 下这些概念仍然存在，但多了：

- 用户态/内核态。
- 虚拟地址/物理地址。
- MMU。
- Cache 一致性。
- 进程地址空间。
- 内核调度。

驱动开发会经常遇到这些概念。

---

### 2.2 用户态和内核态

Linux 把程序分成两个权限级别：

```text
用户态：普通应用程序运行的地方
内核态：Linux 内核和驱动运行的地方
```

用户态不能直接：

- 访问硬件寄存器。
- 禁用中断。
- 操作页表。
- 任意访问内核内存。

用户态想使用硬件，需要通过系统调用：

```c
open("/dev/led", O_RDWR);
ioctl(fd, LED_ON);
```

系统调用会从用户态进入内核态，然后驱动执行真正硬件操作。

通俗理解：

```text
用户态是普通房间。
内核态是机房。
普通人不能直接进机房，只能提交申请。
系统调用就是申请入口。
```

---

### 2.3 虚拟地址和物理地址

STM32 裸机中，你常直接访问物理地址：

```c
#define GPIOA_ODR (*(volatile unsigned int *)0x40020014)
```

但 Linux 应用里不能这样做。Linux 使用虚拟内存：

```text
用户程序看到的是虚拟地址
MMU 把虚拟地址转换成物理地址
内核管理这个映射关系
```

示意：

```text
用户虚拟地址 0x7ffdf000
  ↓ MMU
物理内存地址 0x82000000
```

驱动中访问寄存器也不是直接裸指针，一般要映射：

```c
void __iomem *base;

/* 把物理寄存器地址映射成内核虚拟地址 */
base = devm_ioremap_resource(&pdev->dev, res);
if (IS_ERR(base)) {
    return PTR_ERR(base);
}

/* 读写寄存器 */
writel(0x1, base + 0x10);
```

---

### 2.4 MMU

MMU 是 Memory Management Unit，内存管理单元。

它负责：

- 虚拟地址到物理地址转换。
- 内存访问权限控制。
- 用户态/内核态隔离。
- Cache 属性控制。

为什么应用不能直接访问寄存器？

因为寄存器物理地址没有映射到用户进程的虚拟地址空间，而且用户态权限不够。

如果应用非法访问地址，会出现：

```text
Segmentation fault
```

---

### 2.5 Cache 和 DMA

CPU 访问内存时通常经过 Cache，提高速度。

DMA 是外设直接访问内存，不经过 CPU。

问题：

```text
CPU 写了数据，只在 Cache 中，还没写回内存
DMA 从内存读，读到旧数据
```

或者：

```text
DMA 写了新数据到内存
CPU 还在读 Cache 中的旧数据
```

这叫 Cache 一致性问题。

驱动里不能随便把普通内存给 DMA 用，通常要使用 DMA API：

```c
dma_addr_t dma_handle;
void *cpu_addr;

cpu_addr = dma_alloc_coherent(dev, size, &dma_handle, GFP_KERNEL);
if (!cpu_addr) {
    return -ENOMEM;
}

/*
 * cpu_addr：CPU 访问的虚拟地址
 * dma_handle：设备访问的 DMA 地址
 * coherent：表示这块内存对 CPU 和 DMA 保持一致
 */
```

初学驱动时先知道这个问题存在，后续学 DMA 驱动时再深入。

---

### 2.6 中断和异常

STM32 中断：

```text
外设事件
  ↓
NVIC
  ↓
中断服务函数
```

Linux 中断：

```text
外设事件
  ↓
中断控制器 GIC
  ↓
内核中断框架
  ↓
驱动注册的中断处理函数
```

驱动注册中断：

```c
static irqreturn_t my_irq_handler(int irq, void *data) {
    /*
     * 中断处理函数要尽量短。
     * 不能做耗时操作。
     */
    return IRQ_HANDLED;
}

ret = devm_request_irq(dev, irq, my_irq_handler, 0, "my_irq", data);
if (ret) {
    return ret;
}
```

查看中断：

```bash
cat /proc/interrupts
```

---

### 2.7 内存布局

一个 Linux 用户进程大致内存布局：

```text
高地址
┌───────────────┐
│ 栈 Stack       │ 局部变量、函数调用
├───────────────┤
│ mmap 区域      │ 动态库、mmap 映射
├───────────────┤
│ 堆 Heap        │ malloc/new
├───────────────┤
│ BSS            │ 未初始化全局变量
├───────────────┤
│ Data           │ 已初始化全局变量
├───────────────┤
│ Text           │ 代码段
└───────────────┘
低地址
```

查看某个进程内存映射：

```bash
cat /proc/<pid>/maps
```

应用调试内存问题时常用：

```bash
top
free
cat /proc/meminfo
cat /proc/<pid>/status
```

---

## 三、C 语言工程能力

### 3.1 为什么 C 工程能力重要

你能看懂指针是基础，但嵌入式 Linux 项目还需要：

- 多文件组织。
- 头文件管理。
- 模块边界。
- 错误处理。
- 资源释放。
- 编译选项。
- 调试日志。

Linux 驱动和应用都是大型 C 工程风格，不能只会写单文件 demo。

---

### 3.2 多文件工程

目录：

```text
project/
├── include/
│   └── sensor.h
├── src/
│   ├── main.c
│   └── sensor.c
└── Makefile
```

`include/sensor.h`：

```c
#ifndef SENSOR_H
#define SENSOR_H

typedef struct {
    int id;
    float value;
} sensor_t;

int sensor_init(sensor_t *sensor, int id);
int sensor_read(sensor_t *sensor);

#endif
```

`src/sensor.c`：

```c
#include "sensor.h"

int sensor_init(sensor_t *sensor, int id) {
    if (sensor == 0) {
        return -1;
    }

    sensor->id = id;
    sensor->value = 0.0f;
    return 0;
}

int sensor_read(sensor_t *sensor) {
    if (sensor == 0) {
        return -1;
    }

    /* 示例：实际项目里可能从 /dev/i2c-* 或驱动读取 */
    sensor->value = 25.5f;
    return 0;
}
```

`src/main.c`：

```c
#include <stdio.h>
#include "sensor.h"

int main(void) {
    sensor_t sensor;

    if (sensor_init(&sensor, 1) != 0) {
        printf("sensor init failed\n");
        return 1;
    }

    if (sensor_read(&sensor) != 0) {
        printf("sensor read failed\n");
        return 1;
    }

    printf("sensor value = %.1f\n", sensor.value);
    return 0;
}
```

---

### 3.3 `static` 和 `extern`

`static` 修饰全局函数或变量时，表示只在当前 `.c` 文件可见。

```c
/* sensor.c */
static int sensor_power_on(void) {
    return 0;
}
```

这个函数不能被其他 `.c` 文件调用。

好处：

- 减少命名冲突。
- 隐藏模块内部实现。
- 让接口更清晰。

`extern` 表示声明外部变量或函数：

```c
/* config.h */
extern int g_debug;

/* config.c */
int g_debug = 1;
```

注意：不要在头文件中直接定义全局变量：

```c
/* 错误：每个包含头文件的 .c 都会定义一份 */
int g_debug = 1;
```

---

### 3.4 错误处理风格

嵌入式 C 工程中，函数通常返回 `0` 表示成功，负数表示错误。

```c
int device_open(const char *path) {
    if (path == NULL) {
        return -1;
    }

    /* 成功 */
    return 0;
}
```

Linux 内核中更常见：

```c
return -EINVAL;   /* 参数错误 */
return -ENOMEM;   /* 内存不足 */
return -EFAULT;   /* 用户指针错误 */
return -EBUSY;    /* 设备忙 */
```

用户态可用 `errno`：

```c
#include <errno.h>
#include <stdio.h>

if (fd < 0) {
    perror("open");
    printf("errno = %d\n", errno);
}
```

---

### 3.5 资源释放路径

C 语言没有自动析构，资源申请后必须手动释放。

错误示例：

```c
int func(void) {
    char *buf = malloc(1024);
    int fd = open("/tmp/a.txt", O_RDONLY);

    if (fd < 0) {
        return -1;      /* buf 泄漏 */
    }

    close(fd);
    free(buf);
    return 0;
}
```

推荐写法：

```c
int func(void) {
    int ret = -1;
    int fd = -1;
    char *buf = NULL;

    buf = malloc(1024);
    if (buf == NULL) {
        goto out;
    }

    fd = open("/tmp/a.txt", O_RDONLY);
    if (fd < 0) {
        goto out_free;
    }

    /* 正常逻辑 */
    ret = 0;

    close(fd);
out_free:
    free(buf);
out:
    return ret;
}
```

Linux 内核驱动里也大量使用这种 `goto err_xxx` 风格，因为初始化流程经常有很多资源申请步骤。

---

### 3.6 日志宏

用户态可以封装日志：

```c
#include <stdio.h>

#define LOG_INFO(fmt, ...) \
    printf("[INFO] %s:%d " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__)

#define LOG_ERROR(fmt, ...) \
    printf("[ERROR] %s:%d " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__)

int main(void) {
    int value = 10;
    LOG_INFO("value=%d", value);
    LOG_ERROR("example error");
    return 0;
}
```

驱动中不能用 `printf`，要用：

```c
pr_info("message\n");
pr_err("error\n");
dev_info(dev, "device message\n");
dev_err(dev, "device error\n");
```

---

## 四、Linux 用户态系统编程

### 4.1 文件描述符

Linux 中很多东西都用文件描述符表示：

- 普通文件。
- 设备节点。
- 管道。
- socket。
- eventfd。
- epoll fd。

基本 API：

```c
int fd = open("test.txt", O_RDWR);
read(fd, buf, len);
write(fd, buf, len);
close(fd);
```

访问设备也是一样：

```c
int fd = open("/dev/demo_chrdev", O_RDWR);
ioctl(fd, CMD, arg);
close(fd);
```

这就是“一切皆文件”的实际意义。

---

### 4.2 open/read/write 示例

```c
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(void) {
    int fd;
    char buf[128] = {0};

    fd = open("hello.txt", O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    /* 写入文件 */
    write(fd, "hello linux\n", strlen("hello linux\n"));

    /* 文件偏移回到开头 */
    lseek(fd, 0, SEEK_SET);

    /* 读取文件 */
    read(fd, buf, sizeof(buf) - 1);
    printf("read: %s", buf);

    close(fd);
    return 0;
}
```

嵌入式中这个模型会迁移到设备访问：

```c
open("/dev/ttyS1", O_RDWR);
open("/dev/i2c-1", O_RDWR);
open("/dev/spidev0.0", O_RDWR);
```

---

### 4.3 ioctl

`ioctl` 用于对设备发送控制命令。

用户态：

```c
#include <sys/ioctl.h>

#define LED_IOC_MAGIC 'L'
#define LED_ON  _IO(LED_IOC_MAGIC, 0)
#define LED_OFF _IO(LED_IOC_MAGIC, 1)

ioctl(fd, LED_ON);
```

驱动中会收到这个命令：

```c
static long led_ioctl(struct file *file, unsigned int cmd, unsigned long arg) {
    switch (cmd) {
    case LED_ON:
        /* 打开 LED */
        return 0;
    case LED_OFF:
        /* 关闭 LED */
        return 0;
    default:
        return -EINVAL;
    }
}
```

通俗理解：

```text
read/write 适合数据流。
ioctl 适合控制命令。
```

---

### 4.4 mmap

`mmap` 可以把文件或设备内存映射到进程地址空间。

用户态示例：

```c
#include <fcntl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

int main(void) {
    int fd = open("data.bin", O_RDWR);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    char *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                   MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return 1;
    }

    /* 像访问内存一样访问文件 */
    p[0] = 'A';                      													 //映射后，确实像操作数组一样这样修改内容

    munmap(p, 4096); //删除映射
    close(fd);
    return 0;
}
```

驱动中常用于：

- 摄像头缓冲区。
- DMA 缓冲区。
- 大块共享内存。

---

### 4.5 poll/select

如果一个设备暂时没有数据，应用不应该一直死循环读。

可以用 `poll` 等待事件：

```c
#include <poll.h>
#include <stdio.h>
#include <unistd.h>

int main(void) {
    struct pollfd pfd;

    pfd.fd = STDIN_FILENO;
    pfd.events = POLLIN;

    printf("waiting input...\n");

    int ret = poll(&pfd, 1, 5000);  /* 等待 5 秒 */
    if (ret > 0 && (pfd.revents & POLLIN)) {
        char buf[64];
        read(STDIN_FILENO, buf, sizeof(buf));
        printf("got input\n");
    } else if (ret == 0) {
        printf("timeout\n");
    } else {
        perror("poll");
    }

    return 0;
}
```

驱动如果支持 `.poll`，应用就可以高效等待按键、传感器、串口等事件。

---

### 4.6 进程和线程

FreeRTOS 里你熟悉任务，Linux 里有进程和线程。

```text
进程：独立地址空间，资源隔离更强
线程：共享同一进程地址空间，切换更轻
```

线程示例：

```c
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

void *worker(void *arg) {
    while (1) {
        printf("worker running\n");
        sleep(1);
    }
    return NULL;
}

int main(void) {
    pthread_t tid;

    pthread_create(&tid, NULL, worker, NULL);

    while (1) {
        printf("main running\n");
        sleep(2);
    }

    return 0;
}
```

编译：

```bash
gcc thread_demo.c -o thread_demo -lpthread
```

---

## 五、基础网络知识

### 5.1 为什么嵌入式 Linux 需要网络基础

开发中常用：

- TFTP 下载内核和设备树。
- NFS 挂载 RootFS。
- SSH 登录开发板。
- scp 复制文件。
- socket 写网络应用。
- tcpdump 抓包调试。

---

### 5.2 IP、子网掩码、网关

例子：

```text
开发机 IP：192.168.1.10
开发板 IP：192.168.1.100
子网掩码：255.255.255.0
网关：192.168.1.1
```

同一网段判断：

```text
192.168.1.10
192.168.1.100
```

前三段相同，掩码是 `255.255.255.0`，所以在同一网段。

查看网络：

```bash
ip addr    #本机ip
ip route
ping 192.168.1.10
```

配置 IP：

```bash
ifconfig eth0 192.168.1.100 netmask 255.255.255.0 up
route add default gw 192.168.1.1
```

---

### 5.3 TCP 和 UDP

TCP：

- 面向连接。
- 可靠传输。
- 有重传、顺序保证。
- 适合文件传输、SSH、HTTP。

UDP：

- 无连接。
- 不保证可靠。
- 开销小。
- 适合实时数据、广播、TFTP。

典型端口：

| 服务 | 协议 | 端口 |
|------|------|------|
| SSH | TCP | 22 |
| HTTP | TCP | 80 |
| HTTPS | TCP | 443 |
| TFTP | UDP | 69 |
| DNS | UDP/TCP | 53 |
| NFS | TCP/UDP | 多端口 |

---

### 5.4 TFTP

U-Boot 常用 TFTP 下载内核：

```bash
setenv ipaddr 192.168.1.100
setenv serverip 192.168.1.10
ping ${serverip}
tftp ${kernel_addr_r} Image
```

如果失败，检查：

- IP 是否同网段。
- 网线是否连接。
- 防火墙是否关闭。
- TFTP 服务是否启动。
- 文件是否在 TFTP 目录。

---

### 5.5 NFS

NFS 用于开发板挂载开发机目录作为 RootFS。

U-Boot 参数：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/nfs rw \
nfsroot=192.168.1.10:/nfs/rootfs,tcp,v3 \
ip=192.168.1.100:192.168.1.10:192.168.1.1:255.255.255.0::eth0:off'   #我认为就是相当于将开发机的根目录同步到开发板上，这样修改同步实时进行，不用修改后就烧录，避免麻烦
```

开发机 `/etc/exports`：

```text
/nfs/rootfs *(rw,sync,no_root_squash,no_subtree_check)
```

重载：

```bash
sudo exportfs -ra
```

---

### 5.6 socket 编程最小例子

TCP 客户端：

```c
#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(void) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return 1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8888);
    inet_pton(AF_INET, "192.168.1.10", &addr.sin_addr);   //设置客户端ip和端口

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("connect");
        close(fd);
        return 1;                                         //连接
    }

    write(fd, "hello\n", 6);                              //连接后进行数据传输
    close(fd);
    return 0;
}
```

---

## 六、Shell 脚本基础

### 6.1 为什么要会 Shell

嵌入式 Linux 中 Shell 脚本常用于：

- RootFS 启动脚本。
- 自动挂载 `/proc`、`/sys`。
- 启动应用。
- 配置网络。
- 拷贝构建产物。
- 自动打包镜像。

---

### 6.2 变量

```sh
#!/bin/sh                            指定用 sh 解释器执行这个脚本

APP_NAME="my_app"
APP_PATH="/usr/bin/$APP_NAME"

echo "app path: $APP_PATH"    打印：  app path：/user/bin/my_app
```

注意：

- 定义变量时 `=` 两边不能有空格。
- 使用变量时加 `$`。

---

### 6.3 条件判断

```sh
#!/bin/sh

if [ -f /usr/bin/my_app ]; then
    echo "my_app exists"
else
    echo "my_app not found"
fi
```

常用判断：

| 表达式 | 含义 |
|--------|------|
| `-f file` | 普通文件存在 |
| `-d dir` | 目录存在 |
| `-e path` | 路径存在 |
| `-x file` | 文件可执行 |
| `"$a" = "$b"` | 字符串相等 |

---

### 6.4 循环

```sh
#!/bin/sh

for dev in /dev/ttyS*; do
    echo "serial device: $dev"   
done                                                     //打印所有串口设备文件
```

while 循环：

```sh
#!/bin/sh

while true; do
    echo "app alive"
    sleep 1
done
```

---

### 6.5 启动脚本示例

`/etc/init.d/rcS`：

```sh
#!/bin/sh

# 挂载内核伪文件系统
mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev
mount -t tmpfs none /tmp

# 配置本地回环网卡
ifconfig lo up

# 配置以太网
ifconfig eth0 192.168.1.100 netmask 255.255.255.0 up

# 后台启动业务程序
if [ -x /usr/bin/my_app ]; then
    /usr/bin/my_app &                             有&，后台执行，要不然程序卡死在这里一直等到myapp执行
else
    echo "my_app not found or not executable"
fi
```

加权限：

```bash
chmod +x /etc/init.d/rcS
```

---

### 6.6 日志重定向

```sh
#!/bin/sh

# 标准输出和错误都写入日志
/usr/bin/my_app > /tmp/my_app.log 2>&1 &
```

解释：

```text
> /tmp/my_app.log   标准输出写入文件
2>&1                标准错误也重定向到标准输出
&                   后台运行
```

查看：

```bash
tail -f /tmp/my_app.log
```

---

## 七、数据结构基础

### 7.1 为什么要补数据结构

嵌入式 Linux 中常见：

- 链表：内核大量使用。
- 队列：生产者/消费者、消息缓存。
- 环形缓冲区：串口、日志、音频、网络。
- 状态机：设备状态、协议解析。
- 哈希表：快速查找。

你不一定一开始就写复杂算法，但要能看懂这些结构。

---

### 7.2 链表

单链表示例：

```c
#include <stdio.h>
#include <stdlib.h>

typedef struct node {
    int value;
    struct node *next;
} node_t;

node_t *node_create(int value) {
    node_t *n = malloc(sizeof(*n));
    if (n == NULL) {
        return NULL;
    }

    n->value = value;
    n->next = NULL;
    return n;
}

void list_push_front(node_t **head, int value) {
    node_t *n = node_create(value);
    if (n == NULL) {
        return;
    }

    n->next = *head;
    *head = n;
}

void list_print(node_t *head) {
    node_t *cur = head;

    while (cur != NULL) {
        printf("%d\n", cur->value);
        cur = cur->next;
    }
}
```

Linux 内核使用的是侵入式链表，也就是链表节点嵌入结构体内部。

---

### 7.3 队列

队列是先进先出：

```text
入队：放到尾部
出队：从头部取出
```

适合：

- 日志队列。
- 消息队列。
- 任务队列。
- 接收数据缓存。

简单数组队列：

```c
#define QUEUE_SIZE 16

typedef struct {
    int data[QUEUE_SIZE];
    int head;
    int tail;
    int count;
} queue_t;

int queue_push(queue_t *q, int value) {
    if (q->count == QUEUE_SIZE) {
        return -1;  /* 队列满 */
    }

    q->data[q->tail] = value;
    q->tail = (q->tail + 1) % QUEUE_SIZE;
    q->count++;
    return 0;
}

int queue_pop(queue_t *q, int *value) {
    if (q->count == 0) {
        return -1;  /* 队列空 */
    }

    *value = q->data[q->head];
    q->head = (q->head + 1) % QUEUE_SIZE;
    q->count--;
    return 0;
}
```

---

### 7.4 环形缓冲区

环形缓冲区适合连续数据流。

典型场景：

- UART 接收。
- 音频数据。
- 网络数据。
- 日志缓存。

示例：

```c
#include <stdint.h>
#include <stddef.h>

#define RING_SIZE 128

typedef struct {
    uint8_t buf[RING_SIZE];
    size_t head;    /* 写入位置 */
    size_t tail;    /* 读取位置 */
} ring_t;

int ring_is_empty(ring_t *r) {
    return r->head == r->tail;
}

int ring_is_full(ring_t *r) {
    return ((r->head + 1) % RING_SIZE) == r->tail;
}

int ring_put(ring_t *r, uint8_t data) {
    if (ring_is_full(r)) {
        return -1;
    }

    r->buf[r->head] = data;
    r->head = (r->head + 1) % RING_SIZE;
    return 0;
}

int ring_get(ring_t *r, uint8_t *data) {
    if (ring_is_empty(r)) {
        return -1;
    }

    *data = r->buf[r->tail];
    r->tail = (r->tail + 1) % RING_SIZE;
    return 0;
}
```

注意：上面写法会浪费一个字节空间，用于区分满和空。

---

### 7.5 状态机

状态机适合描述设备和协议流程。

例子：联网状态。

```c
#include <stdio.h>

typedef enum {
    NET_DOWN = 0,
    NET_CONNECTING,
    NET_CONNECTED,
    NET_ERROR,
} net_state_t;

typedef struct {
    net_state_t state;
    int retry;
} net_ctx_t;

void net_step(net_ctx_t *ctx) {
    switch (ctx->state) {
    case NET_DOWN:
        printf("start connecting\n");
        ctx->state = NET_CONNECTING;
        break;

    case NET_CONNECTING:
        printf("connected\n");
        ctx->state = NET_CONNECTED;
        break;

    case NET_CONNECTED:
        printf("network running\n");
        break;

    case NET_ERROR:
        if (ctx->retry < 3) {
            ctx->retry++;
            ctx->state = NET_CONNECTING;
        } else {
            ctx->state = NET_DOWN;
        }
        break;

    default:
        ctx->state = NET_ERROR;
        break;
    }
}
```

驱动和应用里经常用状态机处理：

- 设备初始化。
- 网络重连。
- 协议解析。
- OTA 升级。
- 电源管理。

---

### 7.6 哈希表的直觉

哈希表用于快速查找。

比如你要根据设备 ID 找设备结构：

```text
设备 ID -> hash -> 数组下标 -> 链表查找
```

你不需要一开始手写复杂哈希表，但要理解：

- 数组查找快，但只能用连续下标。
- 链表插入删除方便，但查找慢。
- 哈希表用空间换速度。

Linux 内核里有很多哈希表和红黑树，后续看内核源码时会遇到。

---

## 八、你应该掌握到什么程度

这 7 部分不要求你全部精通，但至少要做到：

```text
Linux 命令：
能在板子上查日志、查进程、查设备节点、查挂载。

体系结构：
能理解用户态/内核态、虚拟地址/物理地址、中断、DMA、Cache 的基本含义。

C 工程：
能看懂多文件项目、头文件、static/extern、错误处理和资源释放。

系统编程：
能使用 open/read/write/ioctl/poll/pthread/socket。

网络：
能配置 IP，理解 TFTP/NFS/SSH，能排查网络不通。

Shell：
能写启动脚本和简单自动化脚本。

数据结构：
能看懂链表、队列、环形缓冲区、状态机。
```

如果这些你都能理解并做简单练习，再去学 U-Boot、内核、设备树、RootFS、驱动，会顺很多。

---

## 九、建议练习路线

1. 在 Linux 终端中熟练使用 `ls/cp/mv/rm/grep/find/ps/top/mount/dmesg`。
2. 写一个多文件 C 项目，用 Makefile 编译。
3. 写一个程序读写普通文件，再改成读写 `/dev/xxx`。
4. 写一个 pthread 多线程程序，使用 mutex 保护共享变量。
5. 写一个 TCP client/server。
6. 写一个启动脚本，后台启动自己的程序并重定向日志。
7. 手写一个环形缓冲区和状态机。

这些练习都完成后，你进入嵌入式 Linux 主线时，障碍会明显少很多。
