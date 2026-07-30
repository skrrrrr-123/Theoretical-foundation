# Linux 字符设备驱动基础指南

字符设备驱动是 Linux 驱动学习的入口。用户态通过 `/dev/xxx` 设备节点访问驱动，驱动在内核态实现 `open`、`read`、`write`、`ioctl` 等接口。

学习目标：

- 能写一个最小内核模块。
- 能注册字符设备并生成 `/dev` 节点。
- 能实现 `open/read/write/ioctl/release`。
- 能写用户态测试程序访问驱动。
- 能用 `dmesg`、`lsmod`、`modinfo`、`strace` 排错。

---

## 一、用户态和驱动的关系

用户态程序：

```c
int fd = open("/dev/demo_chrdev", O_RDWR);
read(fd, buf, sizeof(buf));
write(fd, "hello", 5);
ioctl(fd, DEMO_IOC_CLEAR);
close(fd);
```

内核驱动：

```text
open   -> 驱动的 open 函数
read   -> 驱动的 read 函数
write  -> 驱动的 write 函数
ioctl  -> 驱动的 unlocked_ioctl 函数
close  -> 驱动的 release 函数
```

用户态不能直接访问硬件寄存器。它通过系统调用进入内核，由驱动完成硬件访问。

---

## 二、最小内核模块

`hello_module.c`：

```c
#include <linux/init.h>
#include <linux/module.h>

static int __init hello_init(void) {
    pr_info("hello_module: init\n");   /* pr_info 输出到内核日志 */
    return 0;
}

static void __exit hello_exit(void) {
    pr_info("hello_module: exit\n");
}

module_init(hello_init);
module_exit(hello_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("demo");
MODULE_DESCRIPTION("A minimal Linux kernel module");
```

Makefile：

```makefile
KDIR ?= /lib/modules/$(shell uname -r)/build
PWD  := $(shell pwd)

obj-m += hello_module.o

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
```

编译：

```bash
make
```

加载：

```bash
sudo insmod hello_module.ko
dmesg | tail
lsmod | grep hello
```

卸载：

```bash
sudo rmmod hello_module
dmesg | tail
```

交叉编译：

```bash
make KDIR=/path/to/linux \
     ARCH=arm64 \
     CROSS_COMPILE=aarch64-linux-gnu-
```

---

## 三、字符设备核心概念

字符设备驱动需要处理：

| 概念 | 说明 |
|------|------|
| 设备号 | 由主设备号 major 和次设备号 minor 组成 |
| `cdev` | 内核中的字符设备对象 |
| `file_operations` | 用户态系统调用对应的驱动操作函数 |
| `/dev/xxx` | 用户态访问入口 |
| class/device | 自动在 `/dev` 下创建设备节点 |

设备号：

```text
dev_t devno = MKDEV(major, minor)
major = MAJOR(devno)
minor = MINOR(devno)
```

主设备号用于找到驱动，次设备号用于区分同一驱动下的多个设备。

---

## 四、完整字符设备驱动示例

下面示例实现一个内存型字符设备：

- 用户写入数据到内核缓冲区。
- 用户读取时返回缓冲区内容。
- `ioctl` 可以清空缓冲区。
- 自动创建 `/dev/demo_chrdev`。

`demo_chrdev.c`：

```c
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

#define DEMO_NAME "demo_chrdev"
#define DEMO_BUF_SIZE 256

/* ioctl 命令定义，用户态和内核态要保持一致 */
#define DEMO_IOC_MAGIC 'D'
#define DEMO_IOC_CLEAR _IO(DEMO_IOC_MAGIC, 0)
#define DEMO_IOC_GET_LEN _IOR(DEMO_IOC_MAGIC, 1, int)

struct demo_device {
    dev_t devno;              /* 设备号 */
    struct cdev cdev;         /* 字符设备对象 */
    struct class *class;      /* 设备类，用于自动创建 /dev 节点 */
    struct device *device;    /* 设备对象 */
    char buffer[DEMO_BUF_SIZE];
    size_t len;
    struct mutex lock;        /* 保护 buffer 和 len */
};

static struct demo_device *demo;

static int demo_open(struct inode *inode, struct file *file) {
    /*
     * private_data 可以保存设备私有数据。
     * 后续 read/write/ioctl 都能通过 file->private_data 取到。
     */
    file->private_data = demo;
    pr_info(DEMO_NAME ": open\n");
    return 0;
}

static int demo_release(struct inode *inode, struct file *file) {
    pr_info(DEMO_NAME ": release\n");
    return 0;
}

static ssize_t demo_read(struct file *file, char __user *buf,
                         size_t count, loff_t *ppos) {
    struct demo_device *dev = file->private_data;
    ssize_t ret;

    mutex_lock(&dev->lock);

    /*
     * simple_read_from_buffer 会处理文件偏移 *ppos。
     * 第一次 read 读到内容，第二次 read 可能返回 0，表示 EOF。
     */
    ret = simple_read_from_buffer(buf, count, ppos,
                                  dev->buffer, dev->len);

    mutex_unlock(&dev->lock);
    return ret;
}

static ssize_t demo_write(struct file *file, const char __user *buf,
                          size_t count, loff_t *ppos) {
    struct demo_device *dev = file->private_data;
    size_t len;

    /*
     * 防止用户写入超过内核缓冲区。
     * 最后保留 1 字节用于字符串结束符，方便调试打印。
     */
    len = min(count, (size_t)(DEMO_BUF_SIZE - 1));

    mutex_lock(&dev->lock);

    if (copy_from_user(dev->buffer, buf, len)) {
        mutex_unlock(&dev->lock);
        return -EFAULT;
    }

    dev->buffer[len] = '\0';
    dev->len = len;

    mutex_unlock(&dev->lock);

    pr_info(DEMO_NAME ": write %zu bytes: %s\n", len, dev->buffer);
    return len;
}

static long demo_ioctl(struct file *file, unsigned int cmd,
                       unsigned long arg) {
    struct demo_device *dev = file->private_data;
    int len;

    switch (cmd) {
    case DEMO_IOC_CLEAR:
        mutex_lock(&dev->lock);
        memset(dev->buffer, 0, sizeof(dev->buffer));
        dev->len = 0;
        mutex_unlock(&dev->lock);
        pr_info(DEMO_NAME ": buffer cleared\n");
        return 0;

    case DEMO_IOC_GET_LEN:
        mutex_lock(&dev->lock);
        len = dev->len;
        mutex_unlock(&dev->lock);

        /*
         * ioctl 的 arg 是用户态地址。
         * 不能直接写 *(int *)arg，要用 copy_to_user。
         */
        if (copy_to_user((int __user *)arg, &len, sizeof(len))) {
            return -EFAULT;
        }
        return 0;

    default:
        return -EINVAL;
    }
}

static const struct file_operations demo_fops = {
    .owner = THIS_MODULE,
    .open = demo_open,
    .release = demo_release,
    .read = demo_read,
    .write = demo_write,
    .unlocked_ioctl = demo_ioctl,
};

static int __init demo_init(void) {
    int ret;

    demo = kzalloc(sizeof(*demo), GFP_KERNEL);
    if (!demo) {
        return -ENOMEM;
    }

    mutex_init(&demo->lock);

    /*
     * 动态申请设备号。
     * 第 0 个 minor，申请 1 个设备。
     */
    ret = alloc_chrdev_region(&demo->devno, 0, 1, DEMO_NAME);
    if (ret) {
        pr_err(DEMO_NAME ": alloc_chrdev_region failed\n");
        goto err_free;
    }

    /* 初始化 cdev 并绑定 file_operations */
    cdev_init(&demo->cdev, &demo_fops);
    demo->cdev.owner = THIS_MODULE;

    ret = cdev_add(&demo->cdev, demo->devno, 1);
    if (ret) {
        pr_err(DEMO_NAME ": cdev_add failed\n");
        goto err_unregister;
    }

    /*
     * 创建设备类。
     * 新内核 class_create 参数可能只有 name，老内核可能需要 THIS_MODULE。
     */
    demo->class = class_create(DEMO_NAME);
    if (IS_ERR(demo->class)) {
        ret = PTR_ERR(demo->class);
        goto err_cdev;
    }

    /* 自动创建 /dev/demo_chrdev */
    demo->device = device_create(demo->class, NULL, demo->devno,
                                 NULL, DEMO_NAME);
    if (IS_ERR(demo->device)) {
        ret = PTR_ERR(demo->device);
        goto err_class;
    }

    pr_info(DEMO_NAME ": loaded, major=%d minor=%d\n",
            MAJOR(demo->devno), MINOR(demo->devno));
    return 0;

err_class:
    class_destroy(demo->class);
err_cdev:
    cdev_del(&demo->cdev);
err_unregister:
    unregister_chrdev_region(demo->devno, 1);
err_free:
    kfree(demo);
    return ret;
}

static void __exit demo_exit(void) {
    device_destroy(demo->class, demo->devno);
    class_destroy(demo->class);
    cdev_del(&demo->cdev);
    unregister_chrdev_region(demo->devno, 1);
    kfree(demo);

    pr_info(DEMO_NAME ": unloaded\n");
}

module_init(demo_init);
module_exit(demo_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("demo");
MODULE_DESCRIPTION("A basic character device driver");
```

---

## 五、驱动 Makefile

```makefile
KDIR ?= /lib/modules/$(shell uname -r)/build
PWD  := $(shell pwd)

obj-m += demo_chrdev.o

.PHONY: all clean

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
```

本机编译：

```bash
make
```

交叉编译：

```bash
make KDIR=/path/to/linux \
     ARCH=arm64 \
     CROSS_COMPILE=aarch64-linux-gnu-
```

---

## 六、加载和测试驱动

加载：

```bash
insmod demo_chrdev.ko
dmesg | tail
```

查看设备号：

```bash
cat /proc/devices | grep demo_chrdev
```

查看设备节点：

```bash
ls -l /dev/demo_chrdev
```

测试读写：

```bash
echo "hello driver" > /dev/demo_chrdev
cat /dev/demo_chrdev
dmesg | tail
```

卸载：

```bash
rmmod demo_chrdev
dmesg | tail
```

如果 `/dev/demo_chrdev` 没出现：

- 检查是否启用 `CONFIG_DEVTMPFS`。
- 检查是否挂载 `/dev`。
- 检查 `device_create` 是否成功。
- 也可以临时用 `mknod` 手工创建设备节点。

---

## 七、用户态测试程序

`test_demo.c`：

```c
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define DEMO_IOC_MAGIC 'D'
#define DEMO_IOC_CLEAR _IO(DEMO_IOC_MAGIC, 0)
#define DEMO_IOC_GET_LEN _IOR(DEMO_IOC_MAGIC, 1, int)

int main(void) {
    int fd;
    int len = 0;
    char buf[128] = {0};
    const char *msg = "message from userspace";

    fd = open("/dev/demo_chrdev", O_RDWR);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    /* 写入数据到驱动内部缓冲区 */
    if (write(fd, msg, strlen(msg)) < 0) {
        perror("write");
        close(fd);
        return 1;
    }

    /* 获取当前缓冲区长度 */
    if (ioctl(fd, DEMO_IOC_GET_LEN, &len) < 0) {
        perror("ioctl GET_LEN");
        close(fd);
        return 1;
    }
    printf("driver buffer length: %d\n", len);

    /*
     * read 使用文件偏移。
     * 这里先 lseek 回到开头，否则如果之前读过，可能读不到内容。
     */
    lseek(fd, 0, SEEK_SET);

    if (read(fd, buf, sizeof(buf) - 1) < 0) {
        perror("read");
        close(fd);
        return 1;
    }
    printf("read from driver: %s\n", buf);

    /* 清空驱动缓冲区 */
    if (ioctl(fd, DEMO_IOC_CLEAR) < 0) {
        perror("ioctl CLEAR");
        close(fd);
        return 1;
    }

    close(fd);
    return 0;
}
```

编译：

```bash
aarch64-linux-gnu-gcc test_demo.c -o test_demo
```

板子上运行：

```bash
./test_demo
dmesg | tail
```

---

## 八、`copy_to_user` 和 `copy_from_user`

内核不能直接访问用户态指针。

错误写法：

```c
char *p = (char *)arg;
*p = 1;                     /* 错误：直接访问用户态地址 */
```

正确写法：

```c
int value = 123;

if (copy_to_user((int __user *)arg, &value, sizeof(value))) {
    return -EFAULT;
}
```

用户写入内核：

```c
char kbuf[32];

if (copy_from_user(kbuf, user_buf, len)) {
    return -EFAULT;
}
```

原因：

- 用户态地址可能无效。
- 用户态内存可能缺页。
- 内核直接访问可能导致崩溃或安全问题。

---

## 九、open 和 private_data

`file->private_data` 很常用，用来保存设备实例指针。

示例：

```c
static int demo_open(struct inode *inode, struct file *file) {
    struct demo_device *dev;

    /*
     * inode->i_cdev 指向当前 cdev。
     * container_of 可以从 cdev 反推出外层结构体。
     */
    dev = container_of(inode->i_cdev, struct demo_device, cdev);
    file->private_data = dev;

    return 0;
}
```

如果一个驱动管理多个设备，不能像前面的简单示例那样只用一个全局 `demo`，而应该用 `container_of` 获取当前设备。

---

## 十、ioctl 命令设计

ioctl 常用宏：

| 宏 | 说明 |
|----|------|
| `_IO` | 不传数据 |
| `_IOR` | 内核向用户读出数据 |
| `_IOW` | 用户向内核写入数据 |
| `_IOWR` | 双向传输 |

示例：

```c
#define LED_IOC_MAGIC 'L'
#define LED_IOC_ON    _IO(LED_IOC_MAGIC, 0)
#define LED_IOC_OFF   _IO(LED_IOC_MAGIC, 1)
#define LED_IOC_SET   _IOW(LED_IOC_MAGIC, 2, int)
#define LED_IOC_GET   _IOR(LED_IOC_MAGIC, 3, int)
```

注意：

- 用户态和内核态必须使用同一份 ioctl 命令定义。
- 命令号要避免冲突。
- 指针参数必须用 `copy_to_user` / `copy_from_user`。

---

## 十一、阻塞与非阻塞简介

用户态可以用 `O_NONBLOCK` 打开设备：

```c
int fd = open("/dev/demo_chrdev", O_RDONLY | O_NONBLOCK);
```

驱动中如果没有数据：

- 阻塞模式：睡眠等待数据。
- 非阻塞模式：返回 `-EAGAIN`。

简化判断：

```c
if (no_data) {
    if (file->f_flags & O_NONBLOCK) {
        return -EAGAIN;
    }

    /* 阻塞等待，后续学习 wait_event_interruptible */
}
```

后续学习按键、串口、传感器事件时，会经常遇到阻塞 I/O、poll 和异步通知。

---

## 十二、poll/select 支持简介

用户态：

```c
struct pollfd pfd = {
    .fd = fd,
    .events = POLLIN,
};

poll(&pfd, 1, 1000);
```

驱动需要实现 `.poll`：

```c
static __poll_t demo_poll(struct file *file, poll_table *wait) {
    struct demo_device *dev = file->private_data;
    __poll_t mask = 0;

    /*
     * poll_wait 把当前进程加入等待队列。
     * 当驱动有数据时，调用 wake_up_interruptible 唤醒。
     */
    poll_wait(file, &dev->read_queue, wait);

    if (dev->len > 0) {
        mask |= POLLIN | POLLRDNORM;
    }

    return mask;
}
```

这是后续按键驱动、传感器事件驱动的重要基础。

---

## 十三、驱动日志

常用日志 API：

```c
pr_info("global info\n");
pr_err("global error\n");
dev_info(&pdev->dev, "device info\n");
dev_err(&pdev->dev, "device error\n");
```

查看：

```bash
dmesg
dmesg | tail
dmesg -n 8
```

模块加载时建议打印：

- 驱动是否加载。
- major/minor。
- probe 是否执行。
- 资源获取是否成功。
- 错误返回码。

---

## 十四、常用排错命令

```bash
lsmod                         # 查看已加载模块
modinfo demo_chrdev.ko         # 查看模块信息
insmod demo_chrdev.ko          # 加载模块
rmmod demo_chrdev              # 卸载模块
dmesg | tail                   # 查看内核日志
cat /proc/devices              # 查看字符/块设备主设备号
ls -l /dev/demo_chrdev         # 查看设备节点
strace ./test_demo             # 查看用户态系统调用
```

常见问题：

| 现象 | 原因 | 排查 |
|------|------|------|
| `insmod: invalid module format` | 内核版本不匹配 | `modinfo`、`uname -r` |
| `Unknown symbol` | 缺依赖模块或符号未导出 | `dmesg` |
| `/dev` 节点不存在 | `device_create` 失败或 devtmpfs 未挂载 | `dmesg`、`mount` |
| `open: Permission denied` | 权限不足 | `ls -l /dev/xxx` |
| `read` 返回 `EFAULT` | 用户指针访问失败 | 检查 `copy_to_user` |
| `ioctl` 返回 `EINVAL` | 命令号不匹配 | 检查用户态和内核态头文件 |

---

## 十五、驱动开发注意事项

### 15.1 不要在内核里使用标准 C 库

内核不能用：

```c
printf
malloc
free
fopen
pthread_mutex
```

对应内核 API：

| 用户态 | 内核态 |
|--------|--------|
| `printf` | `pr_info`、`dev_info` |
| `malloc` | `kmalloc`、`kzalloc` |
| `free` | `kfree` |
| `memcpy` | 可用内核提供的 `memcpy` |
| `pthread_mutex` | `struct mutex` |

### 15.2 错误路径要释放资源

驱动初始化过程中，每一步失败都要释放前面已经申请的资源。

典型顺序：

```text
alloc_chrdev_region
  ↓
cdev_add
  ↓
class_create
  ↓
device_create
```

退出或失败时反向释放：

```text
device_destroy
class_destroy
cdev_del
unregister_chrdev_region
```

### 15.3 内核代码不能随意睡眠

中断上下文不能睡眠，不能调用可能阻塞的函数。

简单判断：

- 进程上下文：可以睡眠。
- 中断上下文：不能睡眠。
- 持有自旋锁时：不能睡眠。

初学字符设备时大多在进程上下文，但后续写中断驱动必须特别注意。

---

## 十六、建议练习

### 练习 1：跑通 demo_chrdev

目标：

- 编译 `demo_chrdev.ko`。
- 加载后出现 `/dev/demo_chrdev`。
- 用 `echo` 和 `cat` 测试。
- 用 `dmesg` 查看日志。

### 练习 2：添加一个 ioctl 命令

目标：

- 新增 `DEMO_IOC_FILL`。
- 用户传入一个字符。
- 驱动把 buffer 填充成该字符。

提示：

```c
#define DEMO_IOC_FILL _IOW(DEMO_IOC_MAGIC, 2, int)
```

### 练习 3：多个设备节点

目标：

- 申请 2 个 minor。
- 创建 `/dev/demo_chrdev0` 和 `/dev/demo_chrdev1`。
- 每个设备有独立 buffer。

这能帮助你理解 major/minor 和 `container_of`。

---

## 十七、下一步学习方向

字符设备跑通后，下一步是 platform 驱动：

```text
Device Tree 节点
  ↓
compatible 匹配 platform_driver
  ↓
probe 中获取 reg/gpio/irq/clock
  ↓
注册字符设备或其他子系统设备
  ↓
用户态通过 /dev 或 /sys 访问
```

也就是说，字符设备解决“用户态如何访问驱动”，platform 驱动解决“驱动如何从设备树拿到硬件资源”。
