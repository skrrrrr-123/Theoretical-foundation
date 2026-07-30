# misc 设备、sysfs、input 子系统与驱动侧 poll/mmap

> 本文定位：承接 `07_Linux内核与驱动/linux_driver_basic.md`。那份笔记已经完整讲过 cdev 注册流程（alloc_chrdev_region → cdev_add → class_create → device_create）、copy_to_user/copy_from_user、ioctl 命令宏基础，以及 poll 的概念性片段。本文**不再重复 cdev 注册流程**，直接进入四块深水区：misc 框架（更省事的字符设备）、sysfs attribute（调试与配置接口）、input 子系统（按键/触摸的标准通道）、驱动侧 poll/mmap 的完整实现与原理。这些正是面试官在"你写过字符设备驱动"之后必然追问的内容，也是从"能跑 demo"到"会做工程选型"的断层所在。

读者前提：C 熟练、写过可运行的 epoll/termios 小程序、会交叉编译内核模块、读过字符设备驱动框架。所有内核模块示例的 Makefile 与基础笔记第五节完全相同（`obj-m += xxx.o`），不再重复。

---

## 一、misc 设备框架：最省事的字符设备

### 1.1 misc 是什么：major=10 的 cdev 封装

回顾基础笔记：注册一个 cdev 要走 5 步（申请设备号、cdev_init、cdev_add、class_create、device_create），出错路径还要反向释放 4 层。**对于"整个驱动只需要一个设备节点"的场景，这 5 步是纯粹的样板代码。**

misc 框架的本质：

- 内核预留了主设备号 **10** 给"杂项设备"（`cat /proc/devices` 能看到 `10 misc`）。
- misc 核心（`drivers/char/misc.c`）自己注册了一次 major=10 的 cdev，并维护一张 minor → miscdevice 的链表。
- 你调用 `misc_register()`，它帮你：分配 minor、挂到链表、`device_create` 出 `/dev` 节点（misc 有自己的 class）。
- 用户 open `/dev/xxx` 时，misc 核心的 `misc_open` 先被调用，它按 minor 查表找到你的 `miscdevice`，把 `file->f_op` 替换成你的 fops，再调你的 open。

所以 misc 不是新机制，**它就是一个共享 major 的 cdev 多路分发器**。这句话面试时直接说出来，比背 API 有说服力。

### 1.2 misc 和 cdev 的对比与选型

| 维度 | 手写 cdev | misc |
|------|-----------|------|
| 主设备号 | 独占一个 major（动态或静态） | 共享 major=10，只占一个 minor |
| 代码量 | 5 步注册 + 4 层错误回滚 | 1 个结构体 + 1 次 misc_register |
| /dev 节点 | 需要自己 class_create + device_create | 自动创建 |
| 一个驱动多个设备实例 | 天然支持（minor 区分） | 每个实例一个 miscdevice，可以但不优雅 |
| 需要自定义 class/自定义 uevent | 支持 | 不支持（固定挂在 misc class 下） |
| 典型用户 | 串口类、需要成组 minor 的设备 | watchdog、rtc 旧接口、/dev/fuse、单节点杂项设备 |

**选型原则**：只要一个设备节点、不需要自己的 class、不需要成组 minor —— 用 misc。反之才手写 cdev。内核源码里 `/dev/fuse`、`/dev/kvm`（部分实现）、大量厂商私有控制接口都走 misc。

### 1.3 完整示例：misc 版内存设备

`demo_misc.c`（功能等价于基础笔记的 demo_chrdev，对比一下代码量）：

```c
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>

#define DEMO_BUF_SIZE 256

/* 把 miscdevice 内嵌进自己的设备结构体，这是标准写法 */
struct demo_misc_dev {
    struct miscdevice misc;   /* 必须内嵌，方便 container_of 反推 */
    char buffer[DEMO_BUF_SIZE];
    size_t len;
    struct mutex lock;
};

/*
 * 关键机制：misc 核心的 misc_open 在调用你的 open 之前，
 * 已经把 file->private_data 设置为 struct miscdevice 指针。
 * 所以驱动里用 container_of 就能拿到外层设备结构体，
 * 不需要全局变量，也不需要自己在 open 里赋值。
 */
static inline struct demo_misc_dev *to_demo(struct file *file)
{
    return container_of(file->private_data, struct demo_misc_dev, misc);
}

static ssize_t demo_read(struct file *file, char __user *buf,
                         size_t count, loff_t *ppos)
{
    struct demo_misc_dev *dev = to_demo(file);
    ssize_t ret;

    mutex_lock(&dev->lock);
    ret = simple_read_from_buffer(buf, count, ppos, dev->buffer, dev->len);
    mutex_unlock(&dev->lock);
    return ret;
}

static ssize_t demo_write(struct file *file, const char __user *buf,
                          size_t count, loff_t *ppos)
{
    struct demo_misc_dev *dev = to_demo(file);
    size_t len = min(count, (size_t)(DEMO_BUF_SIZE - 1));

    mutex_lock(&dev->lock);
    if (copy_from_user(dev->buffer, buf, len)) {
        mutex_unlock(&dev->lock);
        return -EFAULT;
    }
    dev->buffer[len] = '\0';
    dev->len = len;
    mutex_unlock(&dev->lock);
    return len;
}

static const struct file_operations demo_fops = {
    .owner = THIS_MODULE,
    .read  = demo_read,
    .write = demo_write,
};

static struct demo_misc_dev demo_dev = {
    .misc = {
        .minor = MISC_DYNAMIC_MINOR, /* 让内核动态分配 minor */
        .name  = "demo_misc",        /* 节点名：/dev/demo_misc */
        .fops  = &demo_fops,
        /* .mode = 0666,  可选：直接指定 /dev 节点权限 */
    },
};

static int __init demo_init(void)
{
    mutex_init(&demo_dev.lock);
    /*
     * 一行顶原来五步：分配 minor + 挂链表 + 创建 /dev 节点。
     * 失败也只需要处理这一个返回值，没有多层 goto。
     */
    return misc_register(&demo_dev.misc);
}

static void __exit demo_exit(void)
{
    misc_deregister(&demo_dev.misc);
}

module_init(demo_init);
module_exit(demo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("misc framework demo");
```

测试：

```bash
insmod demo_misc.ko
ls -l /dev/demo_misc            # c 10, xxx  —— major 一定是 10
cat /proc/misc | grep demo      # 查看分到的 minor
echo hi > /dev/demo_misc && cat /dev/demo_misc
```

### 1.4 常见坑与排错表（misc）

| 现象 | 原因 | 解决 |
|------|------|------|
| misc_register 返回 -EBUSY | 静态指定的 minor 已被占用 | 用 MISC_DYNAMIC_MINOR |
| open 后 private_data 不是自己的结构体 | 误以为 private_data 是空的，自己没赋值也没用 container_of | 记住 misc_open 已填入 miscdevice 指针 |
| 想给设备加 sysfs 属性不知道挂哪 | misc 没暴露 struct device？ | 用 `misc.this_device`（register 后有效）或 `.groups` 字段（见第二章） |
| rmmod 后节点残留 | 忘了 misc_deregister | 退出函数必须调用 |
| 多个设备实例代码混乱 | misc 每实例一个 miscdevice，name 还得不同 | 实例多时改用手写 cdev + minor 区分 |

---

## 二、sysfs attribute：给设备开一扇"文件窗口"

### 2.1 /sys 目录结构与 kobject 一句话模型

sysfs 是内核设备模型的文件系统视图。只需要建立三条对应关系（不深入 kobject 实现）：

```text
kobject          <->  /sys 下的一个目录
attribute        <->  目录下的一个文件
kset/层级关系     <->  目录的父子嵌套
```

- 每个 `struct device` 内嵌一个 kobject，所以每个设备在 /sys 下有个目录（如 `/sys/class/misc/demo_misc/`）。
- 每个 attribute 文件被 `cat` 时调用驱动的 **show**，被 `echo` 写入时调用 **store**。
- `/sys/class/` 按功能分类（leds、input、net...），`/sys/devices/` 按物理拓扑组织，`/sys/bus/` 按总线组织——**同一个设备会以符号链接形式出现在多处，实体只有一个**。

sysfs 的设计铁律（面试常问）：**one value per file**——一个文件只放一个值。这保证了 shell 脚本可解析、ABI 稳定。想在一个文件里输出一堆调试信息，应该用 debugfs（`/sys/kernel/debug/`），那里没有 ABI 承诺。

### 2.2 DEVICE_ATTR 宏族与 show/store 签名

```c
static ssize_t foo_show(struct device *dev,
                        struct device_attribute *attr, char *buf);
static ssize_t foo_store(struct device *dev,
                         struct device_attribute *attr,
                         const char *buf, size_t count);
```

关键点：

- `buf` 是内核已分配好的 **一页（PAGE_SIZE）** 缓冲区。show 往里写、返回写入字节数；store 从中读用户写入的内容。这就是"一个属性最多输出 4KB"的由来。
- show 用 `sysfs_emit(buf, "%d\n", v)`（5.10+，自带越界保护）；老内核用 `scnprintf(buf, PAGE_SIZE, ...)`。
- store 解析数字用 `kstrtoint/kstrtoul` 系列，**不要用 sscanf 裸解析**（不处理溢出）。store 返回 `count` 表示全部消费，返回负数表示错误。

宏族（本质都是初始化一个 `struct device_attribute`，内含名字、权限、show/store 指针）：

```c
DEVICE_ATTR(name, 0644, name_show, name_store);  /* 全手动 */
DEVICE_ATTR_RW(name);   /* 0644，要求存在 name_show 和 name_store */
DEVICE_ATTR_RO(name);   /* 0444，只要求 name_show */
DEVICE_ATTR_WO(name);   /* 0200，只要求 name_store */
```

`DEVICE_ATTR_RW(threshold)` 展开后生成变量 `dev_attr_threshold`，并强制函数命名为 `threshold_show` / `threshold_store` —— 命名对不上会直接编译报错，这是宏拼接（`##`）实现的约定。

### 2.3 attribute_group：成组管理，避免竞态

单个属性可以用 `device_create_file(dev, &dev_attr_threshold)` 创建，但工程上都用 group：

```c
static struct attribute *demo_attrs[] = {
    &dev_attr_threshold.attr,
    &dev_attr_stats.attr,
    NULL,                       /* 必须 NULL 结尾 */
};

static const struct attribute_group demo_group = {
    .attrs = demo_attrs,
    /* .name = "config",  可选：多一层子目录 /sys/.../config/ */
};
```

**为什么 group 更好（面试点）**：如果在设备注册完之后再逐个 `device_create_file`，udev 收到 uevent 时属性可能还没建好，用户态脚本会读到 ENOENT——这是经典竞态。正确做法是把 group 挂在设备注册 API 的 `groups` 字段上（`miscdevice.groups`、`platform_driver.driver.dev_groups` 等），**由核心层在 device_create 的同时原子地创建属性**。

### 2.4 完整示例：给 misc 设备挂 sysfs 属性

在第一章的 demo_misc 基础上扩展（只列新增/修改部分之外的完整文件）：

`demo_sysfs.c`：

```c
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/uaccess.h>

struct demo_sysfs_dev {
    struct miscdevice misc;
    int threshold;              /* 通过 sysfs 读写的配置项 */
    unsigned long write_count;  /* 通过 sysfs 只读的统计项 */
    struct mutex lock;
};

/*
 * misc 核心创建 this_device 时，drvdata 被设置为 miscdevice 指针
 * （见 drivers/char/misc.c: device_create_with_groups(..., misc, ...)）。
 * 所以 show/store 里从 struct device * 反推自己结构体的路径是：
 *   dev -> dev_get_drvdata() -> miscdevice -> container_of -> 外层结构体
 */
static inline struct demo_sysfs_dev *dev_to_demo(struct device *dev)
{
    struct miscdevice *misc = dev_get_drvdata(dev);
    return container_of(misc, struct demo_sysfs_dev, misc);
}

static ssize_t threshold_show(struct device *dev,
                              struct device_attribute *attr, char *buf)
{
    struct demo_sysfs_dev *d = dev_to_demo(dev);
    int v;

    mutex_lock(&d->lock);
    v = d->threshold;
    mutex_unlock(&d->lock);

    /* sysfs_emit 保证不越过 PAGE_SIZE，返回实际写入字节数 */
    return sysfs_emit(buf, "%d\n", v);
}

static ssize_t threshold_store(struct device *dev,
                               struct device_attribute *attr,
                               const char *buf, size_t count)
{
    struct demo_sysfs_dev *d = dev_to_demo(dev);
    int v, ret;

    /* kstrto* 系列自动处理进制前缀、溢出、尾部换行 */
    ret = kstrtoint(buf, 0, &v);
    if (ret)
        return ret;
    if (v < 0 || v > 1000)
        return -EINVAL;         /* 参数校验是 store 的责任 */

    mutex_lock(&d->lock);
    d->threshold = v;
    mutex_unlock(&d->lock);
    return count;               /* 告诉 VFS 全部字节已消费 */
}
static DEVICE_ATTR_RW(threshold);

static ssize_t write_count_show(struct device *dev,
                                struct device_attribute *attr, char *buf)
{
    struct demo_sysfs_dev *d = dev_to_demo(dev);
    return sysfs_emit(buf, "%lu\n", d->write_count);
}
static DEVICE_ATTR_RO(write_count);

static struct attribute *demo_attrs[] = {
    &dev_attr_threshold.attr,
    &dev_attr_write_count.attr,
    NULL,
};
static const struct attribute_group demo_group = {
    .attrs = demo_attrs,
};
/* 生成 demo_groups 数组（NULL 结尾），配合 .groups 字段用 */
__ATTRIBUTE_GROUPS(demo);

static ssize_t demo_write(struct file *file, const char __user *buf,
                          size_t count, loff_t *ppos)
{
    struct demo_sysfs_dev *d =
        container_of(file->private_data, struct demo_sysfs_dev, misc);

    mutex_lock(&d->lock);
    d->write_count++;
    mutex_unlock(&d->lock);
    return count;               /* 演示用：只计数，丢弃数据 */
}

static const struct file_operations demo_fops = {
    .owner = THIS_MODULE,
    .write = demo_write,
};

static struct demo_sysfs_dev demo_dev = {
    .misc = {
        .minor  = MISC_DYNAMIC_MINOR,
        .name   = "demo_sysfs",
        .fops   = &demo_fops,
        .groups = demo_groups,  /* 注册的同时创建属性，无竞态 */
    },
    .threshold = 100,
};

static int __init demo_init(void)
{
    mutex_init(&demo_dev.lock);
    return misc_register(&demo_dev.misc);
}

static void __exit demo_exit(void)
{
    misc_deregister(&demo_dev.misc);
}

module_init(demo_init);
module_exit(demo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("sysfs attribute demo on misc device");
```

测试：

```bash
insmod demo_sysfs.ko
ls /sys/class/misc/demo_sysfs/
cat  /sys/class/misc/demo_sysfs/threshold      # 100
echo 250 > /sys/class/misc/demo_sysfs/threshold
echo 9999 > /sys/class/misc/demo_sysfs/threshold   # bash 报 Invalid argument
echo data > /dev/demo_sysfs
cat  /sys/class/misc/demo_sysfs/write_count    # 1
```

### 2.5 sysfs / ioctl / debugfs 的选型（面试高频）

| 接口 | 适用 | 不适用 |
|------|------|--------|
| sysfs | 单值配置、状态导出、要给 shell 脚本用、承诺 ABI 稳定 | 大块数据、二进制结构、高频调用 |
| ioctl | 结构化命令、原子的多参数操作、高频控制路径 | 让运维用 shell 调 |
| debugfs | 任意格式调试信息、随时可改可删 | 生产环境依赖（可能没挂载、无 ABI 承诺） |

### 2.6 常见坑与排错表（sysfs）

| 现象 | 原因 | 解决 |
|------|------|------|
| 编译报 `threshold_show undeclared` | DEVICE_ATTR_RW 强制函数命名 `属性名_show/_store` | 按约定命名 |
| store 返回 0 导致 echo 死循环 | 返回 0 表示"没消费"，VFS 会重试 | 成功必须返回 count |
| cat 输出被截断 | show 输出超过 PAGE_SIZE | 属性拆分；大数据改 debugfs 或 read 接口 |
| udev 规则偶发读不到属性 | 注册后才 device_create_file | 用 .groups / dev_groups 字段 |
| echo 数字总是 -EINVAL | 用 sscanf 且没处理尾部 `\n` | 改用 kstrtoint（自动容忍换行） |
| 属性文件权限 0777 被 checkpatch 拒 | sysfs 不允许全局可写 | 最多 0664，敏感属性 0644/0600 |

---

## 三、input 子系统：按键与触摸的标准通道

### 3.1 为什么按键驱动不该自己写 cdev（面试高频）

假设你用自定义 cdev 做按键：自己定义"按下/抬起"的数据格式、自己实现去抖、自己做阻塞读和 poll、用户态还得为你的私有格式写专门代码——**X/Wayland、Android InputFlinger、tslib、evtest 全都不认识你的设备**。

input 子系统解决的正是这个问题，它是一个三层结构：

```text
设备驱动层 (你写的)          input core              事件处理层 (内核自带)
gpio 中断/触摸 IC 采样  ->  input_report_*  ->  evdev handler -> /dev/input/eventX
                            分发/过滤            (还有老的 mousedev/joydev)
```

你只负责两件事：**声明设备能产生什么事件** + **在硬件事件发生时上报**。阻塞读、poll、多客户端广播（多个进程可同时 open 同一个 eventX）、事件时间戳、去抖策略，全部由 input core 和 evdev 完成。用户态拿到的是**全系统统一的 `struct input_event` 格式**，所有输入框架开箱即用。

一句话工程判断：**只要你的设备语义是"输入事件"（按键、旋钮、触摸、加速度计当摇杆用），就必须走 input，自定义 cdev 是给自己和下游挖坑。**

### 3.2 事件模型：type / code / value

每个事件是一个三元组：

| type（类型） | 含义 | code 举例 | value 含义 |
|--------------|------|-----------|-----------|
| EV_KEY | 按键/按钮 | KEY_ENTER、KEY_POWER、BTN_TOUCH | 1 按下，0 抬起，2 长按重复 |
| EV_ABS | 绝对坐标 | ABS_X、ABS_Y、ABS_MT_POSITION_X | 坐标值（有 min/max 范围） |
| EV_REL | 相对位移 | REL_X、REL_Y、REL_WHEEL | 位移增量（鼠标） |
| EV_SYN | 同步分隔符 | SYN_REPORT | 0，标记"这一组事件到此为止" |

**EV_SYN 是理解 input 的钥匙**：触摸屏一次采样要上报 X、Y、压力三个事件，它们必须被用户态当成"同一时刻"处理。驱动在一组事件后调用 `input_sync()`（就是上报一个 EV_SYN/SYN_REPORT），evdev 以此为界打包投递。**忘调 input_sync 是新手第一大坑——事件会滞留，用户态要么收不到，要么把两次采样混在一起。**

### 3.3 驱动侧完整示例：虚拟按键（定时器模拟中断）

真实按键驱动的上报点在 gpio 中断处理函数里；为了让示例在任何机器（包括虚拟机）上可运行，这里用内核定时器模拟"每秒按一下"。中断版本只需把 timer 回调换成 irq handler，上报代码一行不变（`input_report_key` 允许在中断上下文调用）。

`demo_input.c`：

```c
#include <linux/input.h>
#include <linux/module.h>
#include <linux/timer.h>

struct demo_input_dev {
    struct input_dev *input;
    struct timer_list timer;
    bool pressed;
};

static struct demo_input_dev demo;

static void demo_timer_fn(struct timer_list *t)
{
    struct demo_input_dev *d = from_timer(d, t, timer);

    /* 模拟按下/抬起交替，真实驱动这里是读 gpio 电平 */
    d->pressed = !d->pressed;

    /*
     * input_report_key 只是把事件写入 input core，
     * 真正投递给 evdev 客户端要等 input_sync。
     * 这两个函数都可以在中断上下文调用（内部是自旋锁）。
     */
    input_report_key(d->input, KEY_ENTER, d->pressed);
    input_sync(d->input);

    mod_timer(&d->timer, jiffies + HZ);   /* 1 秒后再触发 */
}

static int __init demo_init(void)
{
    int ret;

    demo.input = input_allocate_device();
    if (!demo.input)
        return -ENOMEM;

    demo.input->name = "demo-virtual-key";   /* evtest 里显示的名字 */
    demo.input->phys = "demo/input0";
    demo.input->id.bustype = BUS_VIRTUAL;

    /*
     * 能力声明：告诉 input core 本设备会产生 EV_KEY 类型中的
     * KEY_ENTER。没声明过的事件上报时会被 core 直接丢弃！
     * 等价写法：
     *   __set_bit(EV_KEY, demo.input->evbit);
     *   __set_bit(KEY_ENTER, demo.input->keybit);
     */
    input_set_capability(demo.input, EV_KEY, KEY_ENTER);

    /* 如果是触摸屏，这里声明 ABS 轴及其范围：
     * input_set_abs_params(demo.input, ABS_X, 0, 1023, 4, 8);
     *                                        min max fuzz flat  */

    ret = input_register_device(demo.input);
    if (ret) {
        /* 注册失败：设备还归自己管，要手动 free */
        input_free_device(demo.input);
        return ret;
    }

    timer_setup(&demo.timer, demo_timer_fn, 0);
    mod_timer(&demo.timer, jiffies + HZ);
    return 0;
}

static void __exit demo_exit(void)
{
    del_timer_sync(&demo.timer);      /* 先停事件源，再注销设备 */
    /*
     * 注册成功后只能 unregister，不能再 input_free_device——
     * 注册后生命周期由 input core 引用计数管理，重复 free 会崩。
     */
    input_unregister_device(demo.input);
}

module_init(demo_init);
module_exit(demo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("virtual key via input subsystem");
```

加载后确认：

```bash
insmod demo_input.ko
cat /proc/bus/input/devices | grep -A4 demo    # 找到分配的 eventX
ls /dev/input/
evtest /dev/input/event3                        # 有 evtest 工具时最直观
```

### 3.4 用户态读取 /dev/input/eventX

`read_event.c`（用户态，交叉编译普通 gcc 即可）：

```c
#include <fcntl.h>
#include <linux/input.h>   /* struct input_event 及 EV_*/KEY_* 定义 */
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    struct input_event ev[16];
    int fd, i;
    ssize_t n;

    if (argc < 2) {
        fprintf(stderr, "usage: %s /dev/input/eventX\n", argv[0]);
        return 1;
    }

    fd = open(argv[1], O_RDONLY);   /* 通常需要 root 或 input 组权限 */
    if (fd < 0) {
        perror("open");
        return 1;
    }

    for (;;) {
        /*
         * 一次 read 可能返回多条事件（必须是 sizeof(input_event)
         * 的整数倍，否则内核返回 EINVAL），所以按数组读。
         * 默认阻塞：无事件时 read 睡眠——这就是驱动侧等待队列
         * 在起作用（evdev 帮你实现好了）。
         */
        n = read(fd, ev, sizeof(ev));
        if (n < (ssize_t)sizeof(ev[0])) {
            perror("read");
            break;
        }

        for (i = 0; i < n / (int)sizeof(ev[0]); i++) {
            if (ev[i].type == EV_SYN) {
                printf("---- SYN_REPORT ----\n");
            } else if (ev[i].type == EV_KEY) {
                printf("KEY  code=%u value=%d (%s)\n",
                       ev[i].code, ev[i].value,
                       ev[i].value ? "press" : "release");
            } else if (ev[i].type == EV_ABS) {
                printf("ABS  code=%u value=%d\n", ev[i].code, ev[i].value);
            }
        }
    }
    close(fd);
    return 0;
}
```

`struct input_event` 布局（64 位系统上 24 字节）：

```c
struct input_event {
    struct timeval time;   /* 时间戳；32 位 y2038 安全的新头文件里
                              拆成 input_event_sec/input_event_usec */
    __u16 type;            /* EV_KEY / EV_ABS / EV_SYN ... */
    __u16 code;            /* KEY_ENTER / ABS_X ... */
    __s32 value;
};
```

由于 evdev 本身实现了 poll，这个 fd 可以直接放进你已经会写的 epoll 循环里，和 socket、timerfd 统一处理——这正是标准子系统的价值。

### 3.5 常见坑与排错表（input）

| 现象 | 原因 | 解决 |
|------|------|------|
| evtest 看不到任何事件 | 忘了 input_sync | 每组事件后必须 sync |
| 上报了但事件消失 | 没用 input_set_capability 声明该 code | 先声明后上报 |
| 连续两次 report 相同键值只收到一次 | input core 会过滤无状态变化的 KEY 事件 | 这是特性；重复触发场景考虑 EV_MSC 或正确的按下/抬起序列 |
| rmmod 时崩溃（use-after-free） | 注册成功后又调了 input_free_device | 成功后只 unregister |
| read 返回 EINVAL | 读取长度不是 input_event 大小的整数倍 | 按 sizeof(struct input_event) 的倍数读 |
| 32 位程序读 64 位内核事件错位 | input_event 里 timeval 大小随 ABI 变化 | 用同 ABI 的头文件编译；evdev 内核侧已做 compat 处理，通常是用户态头文件用错 |

---

## 四、驱动侧 poll 完整实现与 epoll 联动原理

基础笔记只给了 `.poll` 的概念片段，这里补完整链路：**等待队列 + 唤醒 + poll_wait 三件套如何配合，以及 epoll 高效的根源为什么在驱动侧的 wake_up 里**。

### 4.1 三件套的分工

```text
驱动数据结构中：  wait_queue_head_t wq;          等待队列头
生产者路径（中断/定时器）：  数据入队 -> wake_up_interruptible(&wq);
消费者路径 read：  无数据则 wait_event_interruptible(wq, 有数据);
poll 路径：        poll_wait(file, &wq, wait);  然后返回当前就绪掩码
```

必须理解的一点（面试必问）：**poll_wait 不睡眠**。它只是把"当前这次 poll 调用"登记到驱动的等待队列上，真正的睡眠发生在 poll/select/epoll 的核心层。`.poll` 回调必须无阻塞地立刻返回当前状态掩码。

### 4.2 完整示例：带 poll 的 FIFO 设备（misc + kfifo + 定时器产数）

`demo_poll.c`：

```c
#include <linux/fs.h>
#include <linux/kfifo.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/poll.h>
#include <linux/timer.h>
#include <linux/wait.h>

#define FIFO_SIZE 128   /* kfifo 要求 2 的幂 */

static DECLARE_KFIFO(demo_fifo, char, FIFO_SIZE);
static DECLARE_WAIT_QUEUE_HEAD(demo_wq);
static struct timer_list demo_timer;

/* 生产者：模拟"硬件中断到来产生一字节数据" */
static void demo_timer_fn(struct timer_list *t)
{
    static char ch = 'A';

    kfifo_put(&demo_fifo, ch);
    ch = (ch == 'Z') ? 'A' : ch + 1;

    /*
     * 唤醒是整个机制的心脏：
     * 1) 唤醒 read 里 wait_event 睡着的进程；
     * 2) 唤醒 poll/select 核心层睡着的进程；
     * 3) 触发 epoll 挂在队列上的回调（见 4.4）。
     * 驱动只管 wake_up，不需要知道对面是谁。
     */
    wake_up_interruptible(&demo_wq);

    mod_timer(&demo_timer, jiffies + HZ);
}

static ssize_t demo_read(struct file *file, char __user *buf,
                         size_t count, loff_t *ppos)
{
    unsigned int copied;
    int ret;

    if (kfifo_is_empty(&demo_fifo)) {
        if (file->f_flags & O_NONBLOCK)
            return -EAGAIN;             /* 非阻塞：立刻报"再试" */

        /*
         * 阻塞：睡到条件成立。被信号打断时返回 -ERESTARTSYS，
         * 内核会视情况自动重启系统调用或向用户态报 EINTR。
         * 条件在宏内被"先查再睡、醒后复查"，不会丢唤醒。
         */
        ret = wait_event_interruptible(demo_wq,
                                       !kfifo_is_empty(&demo_fifo));
        if (ret)
            return ret;
    }

    /* kfifo_to_user 内部完成 copy_to_user，copied 带回实际字节数 */
    ret = kfifo_to_user(&demo_fifo, buf, count, &copied);
    return ret ? ret : copied;
}

static __poll_t demo_poll(struct file *file, poll_table *wait)
{
    __poll_t mask = 0;

    /*
     * 登记，不睡眠。核心层通过 poll_table 里的回调函数
     * 决定"登记"具体做什么——select/poll 和 epoll 在这里分道扬镳。
     */
    poll_wait(file, &demo_wq, wait);

    if (!kfifo_is_empty(&demo_fifo))
        mask |= EPOLLIN | EPOLLRDNORM;   /* 可读（新内核统一用 EPOLL* 宏） */
    /* 若支持写且缓冲未满，还应报 EPOLLOUT | EPOLLWRNORM */

    return mask;
}

static const struct file_operations demo_fops = {
    .owner = THIS_MODULE,
    .read  = demo_read,
    .poll  = demo_poll,
};

static struct miscdevice demo_misc = {
    .minor = MISC_DYNAMIC_MINOR,
    .name  = "demo_poll",
    .fops  = &demo_fops,
};

static int __init demo_init(void)
{
    int ret;

    INIT_KFIFO(demo_fifo);
    ret = misc_register(&demo_misc);
    if (ret)
        return ret;

    timer_setup(&demo_timer, demo_timer_fn, 0);
    mod_timer(&demo_timer, jiffies + HZ);
    return 0;
}

static void __exit demo_exit(void)
{
    del_timer_sync(&demo_timer);
    misc_deregister(&demo_misc);
}

module_init(demo_init);
module_exit(demo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("pollable fifo device");
```

> 并发说明：kfifo 在"单生产者 + 单消费者"下无锁安全，本例正好符合。多个 reader 并发 read 时需加自旋锁或改用 `kfifo_out_spinlocked`。

### 4.3 用户态联动测试：poll 与 epoll 同一驱动通吃

`test_poll.c`：

```c
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <sys/epoll.h>
#include <unistd.h>

static void use_poll(int fd)
{
    struct pollfd pfd = { .fd = fd, .events = POLLIN };
    char buf[64];
    int i;

    for (i = 0; i < 3; i++) {
        int n = poll(&pfd, 1, 3000);      /* 内核会调驱动 .poll */
        if (n <= 0) { printf("poll timeout/err\n"); continue; }
        if (pfd.revents & POLLIN) {
            ssize_t r = read(fd, buf, sizeof(buf));
            printf("[poll ] got %zd bytes: %.*s\n", r, (int)r, buf);
        }
    }
}

static void use_epoll(int fd)
{
    struct epoll_event ev = { .events = EPOLLIN, .data.fd = fd }, out;
    char buf[64];
    int epfd = epoll_create1(0), i;

    /* ADD 时内核调一次驱动 .poll，把回调挂上驱动等待队列 */
    epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);

    for (i = 0; i < 3; i++) {
        int n = epoll_wait(epfd, &out, 1, 3000);
        if (n <= 0) { printf("epoll timeout/err\n"); continue; }
        ssize_t r = read(fd, buf, sizeof(buf));
        printf("[epoll] got %zd bytes: %.*s\n", r, (int)r, buf);
    }
    close(epfd);
}

int main(void)
{
    int fd = open("/dev/demo_poll", O_RDONLY | O_NONBLOCK);
    if (fd < 0) { perror("open"); return 1; }

    use_poll(fd);
    use_epoll(fd);   /* 同一个驱动 .poll，两种模型都工作 */

    close(fd);
    return 0;
}
```

### 4.4 面试高频：epoll 为什么高效——从驱动侧视角

关键数据结构是 `.poll` 的第二个参数 `poll_table`，它里面藏着一个函数指针 `_qproc`。`poll_wait(file, &wq, wait)` 本质上就是执行 `wait->_qproc(file, &wq, wait)`——**同一个驱动 poll 函数，因为调用方注入的 _qproc 不同，行为完全不同**：

**select/poll 的路径**（`_qproc = __pollwait`）：

```text
每次 poll() 系统调用：
  for 每个 fd：调驱动 .poll
      poll_wait -> __pollwait：把"当前进程"挂到驱动等待队列
      收集掩码
  若无就绪 fd：睡眠
  任一驱动 wake_up -> 唤醒进程 -> 把自己从所有队列摘下
  回到用户态；下次 poll() 从头再来一遍
```

代价：每次调用都要**遍历全部 n 个 fd、重新注册 n 次、醒来再注销 n 次**，就绪后还要再扫一遍确认是谁就绪。fd 越多越慢，O(n) 每次。

**epoll 的路径**（`_qproc = ep_ptable_queue_proc`，仅在 EPOLL_CTL_ADD 时执行一次）：

```text
epoll_ctl(ADD, fd)：调一次驱动 .poll
    poll_wait -> ep_ptable_queue_proc：
        挂到驱动等待队列的不是进程，而是一个"带回调的等待项"，
        回调函数是 ep_poll_callback
—— 注册到此为止，之后 epoll_wait 再也不遍历、不重新注册 ——

驱动 wake_up_interruptible(&wq)：
    遍历等待队列，执行每个等待项的唤醒函数
    -> ep_poll_callback 被执行：
         把该 fd 对应的 epitem 挂入 epoll 实例的就绪链表 rdllist
         唤醒睡在 epoll_wait 里的进程

epoll_wait 返回：
    只遍历 rdllist（就绪的那几个），逐个再调 .poll 确认掩码后拷回用户态
```

所以结论可以这样表述（原理层一句话）：

- **select/poll 是"进程反复上门查询"**：每次系统调用重做全量注册+扫描，成本 O(n)。
- **epoll 是"驱动主动送货上门"**：注册一次，之后驱动每次 `wake_up` 都会顺手执行 epoll 预埋的回调，把就绪 fd 放进就绪链表。`epoll_wait` 的成本只和**就绪数量**成正比，与监听总量无关。
- **驱动不需要为 epoll 写任何额外代码**——`poll_wait + wake_up` 这套接口天然同时服务三种多路复用。这是 Linux "机制与策略分离"的典型设计。

顺带能答的追问：
- *ET 边缘触发怎么实现的？* ep_poll_callback 每次 wake_up 都会把 epitem 入就绪链表；LT 模式下 epoll_wait 上报后若掩码仍就绪会把 epitem 放回链表，ET 则不放回——区别只在核心层，驱动无感。
- *为什么普通文件不能 epoll？* 普通文件的 f_op 没有 .poll（永远就绪，无等待队列可挂），epoll_ctl 返回 EPERM。

### 4.5 常见坑与排错表（poll）

| 现象 | 原因 | 解决 |
|------|------|------|
| poll 永远超时 | 生产者路径忘了 wake_up | 每次数据就绪必须唤醒 |
| poll 返回可读但 read 阻塞 | 掩码判断和 read 的判断条件不一致（TOCTOU） | 两处用同一条件；read 醒后仍要复查 |
| CPU 100% | .poll 里自己写了循环等待 | .poll 必须立即返回，睡眠交给核心层 |
| epoll ET 模式丢数据 | 就绪后没有一次读干净 | ET 下循环 read 直到 EAGAIN |
| wake_up 在持自旋锁时死锁 | 唤醒的进程在同 CPU 抢锁（配置相关） | wake_up 本身可在持锁/中断上下文调用，检查是不是锁用错了范围 |
| 信号打断后 read 返回值奇怪 | 没处理 -ERESTARTSYS | wait_event_interruptible 返回非 0 直接透传 |

---

## 五、驱动侧 mmap：零拷贝的正确打开方式

### 5.1 read/write 与 mmap 的本质差异

```text
read 路径：  硬件 -> 内核缓冲区 --copy_to_user--> 用户缓冲区
             每次都要：陷入内核(syscall) + 一次内存拷贝

mmap 路径：  建立页表映射，让用户虚拟地址和内核缓冲区指向同一片物理页
             建立后：访问 = 普通内存访问，0 syscall，0 拷贝
```

mmap 不是免费的：建立映射本身有开销（页表操作、TLB 影响），且失去了 read/write 天然的"边界+同步点"语义（何时数据有效需要另行约定，比如 ioctl 通知或轮询头指针）。**选型判断：数据量大、访问频繁、生命周期长——值得 mmap；小块低频控制数据——老实用 read/write/ioctl。** 典型正面案例：显示帧缓冲（LCD framebuffer，每帧几 MB、60Hz）、相机/网卡的 DMA buffer、perf 与 io_uring 的环形缓冲区。

### 5.2 核心 API：remap_pfn_range

```c
int remap_pfn_range(struct vm_area_struct *vma, /* 核心层构造好的用户 VMA */
                    unsigned long addr,          /* 映射起始用户虚拟地址 vma->vm_start */
                    unsigned long pfn,           /* 物理页帧号 = 物理地址 >> PAGE_SHIFT */
                    unsigned long size,          /* 映射长度 */
                    pgprot_t prot);              /* 页保护属性 */
```

调用时机：用户执行 `mmap(..., fd, offset)`，VFS 分配好 vma 后回调驱动的 `.mmap`，驱动在里面把物理页"缝"进用户页表。两个硬性前提：

1. **物理连续**：remap_pfn_range 做的是线性映射。`kmalloc/__get_free_pages` 的内存物理连续，可以映射；**vmalloc 的内存物理不连续，不能整段 remap**（需逐页 remap 或改用 fault 回调按页映射）。
2. **页对齐**：起始物理地址和长度都按 PAGE_SIZE 对齐。

映射**寄存器**（而非内存）时的差别只有两点：pfn 直接来自寄存器物理地址；必须关 cache——

```c
vma->vm_page_prot = pgprot_noncached(vma->vm_page_prot);
remap_pfn_range(vma, vma->vm_start, REG_PHYS_BASE >> PAGE_SHIFT,
                vma->vm_end - vma->vm_start, vma->vm_page_prot);
```

带 cache 映射寄存器会读到陈旧值、写被合并乱序，是嵌入式现场事故的常客。（工程上映射寄存器给用户态的标准方案是 UIO 框架，此处理解原理即可。）

### 5.3 完整示例：内核缓冲区映射到用户态

`demo_mmap.c`：

```c
#include <linux/fs.h>
#include <linux/gfp.h>
#include <linux/miscdevice.h>
#include <linux/mm.h>
#include <linux/module.h>
#include <linux/uaccess.h>

#define DEMO_ORDER 1                          /* 2^1 = 2 页 = 8KB */
#define DEMO_BUF_SIZE (PAGE_SIZE << DEMO_ORDER)

static char *demo_buf;   /* 物理连续、页对齐的内核缓冲区 */

static int demo_mmap(struct file *file, struct vm_area_struct *vma)
{
    unsigned long size = vma->vm_end - vma->vm_start;

    /*
     * vm_pgoff 是用户 mmap 的 offset（以页为单位）。
     * 必须校验 offset+size 不越过缓冲区，否则用户可映射到
     * 相邻的内核物理页——直接变成提权漏洞。
     */
    if (vma->vm_pgoff > (DEMO_BUF_SIZE >> PAGE_SHIFT) ||
        size > DEMO_BUF_SIZE - (vma->vm_pgoff << PAGE_SHIFT))
        return -EINVAL;

    /*
     * virt_to_phys 只对线性映射区（kmalloc/__get_free_pages）有效，
     * 对 vmalloc/ioremap 地址使用是未定义行为——面试常挖的坑。
     */
    if (remap_pfn_range(vma, vma->vm_start,
                        (virt_to_phys(demo_buf) >> PAGE_SHIFT) + vma->vm_pgoff,
                        size, vma->vm_page_prot))
        return -EAGAIN;

    return 0;
}

/* 保留一个 read 接口，用来和 mmap 互相验证看到的是同一份数据 */
static ssize_t demo_read(struct file *file, char __user *buf,
                         size_t count, loff_t *ppos)
{
    return simple_read_from_buffer(buf, count, ppos,
                                   demo_buf, DEMO_BUF_SIZE);
}

static const struct file_operations demo_fops = {
    .owner = THIS_MODULE,
    .mmap  = demo_mmap,
    .read  = demo_read,
};

static struct miscdevice demo_misc = {
    .minor = MISC_DYNAMIC_MINOR,
    .name  = "demo_mmap",
    .fops  = &demo_fops,
};

static int __init demo_init(void)
{
    int ret;

    /* __get_free_pages：物理连续 + 天然页对齐，专为整页需求设计 */
    demo_buf = (char *)__get_free_pages(GFP_KERNEL | __GFP_ZERO, DEMO_ORDER);
    if (!demo_buf)
        return -ENOMEM;

    /* 内核先写入标记，用户态 mmap 后应能直接读到 */
    strscpy(demo_buf, "hello from kernel", DEMO_BUF_SIZE);

    ret = misc_register(&demo_misc);
    if (ret)
        free_pages((unsigned long)demo_buf, DEMO_ORDER);
    return ret;
}

static void __exit demo_exit(void)
{
    misc_deregister(&demo_misc);
    /* 用户态写入的内容此时还留在缓冲区里，可打印验证双向可见 */
    pr_info("demo_mmap: buffer now contains: %s\n", demo_buf);
    free_pages((unsigned long)demo_buf, DEMO_ORDER);
}

module_init(demo_init);
module_exit(demo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("mmap kernel buffer to userspace");
```

### 5.4 用户态 mmap 测试程序

`test_mmap.c`：

```c
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define MAP_LEN 8192

int main(void)
{
    char rbuf[64] = {0};
    char *p;
    int fd;

    fd = open("/dev/demo_mmap", O_RDWR);
    if (fd < 0) { perror("open"); return 1; }

    /*
     * MAP_SHARED 是关键：修改直接落到同一物理页，内核可见。
     * 若用 MAP_PRIVATE，第一次写会触发写时复制(COW)，
     * 之后你改的是自己的私有副本，内核看不到——经典错误。
     */
    p = mmap(NULL, MAP_LEN, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) { perror("mmap"); close(fd); return 1; }

    /* 1. 直接读内核 init 时写入的内容：零拷贝、零系统调用 */
    printf("mmap sees: %s\n", p);

    /* 2. 直接写，内核侧同样立即可见（rmmod 时会打印出来） */
    strcpy(p, "hello from userspace via mmap");

    /* 3. 用 read() 交叉验证：两条路径看到同一份物理内存 */
    pread(fd, rbuf, sizeof(rbuf) - 1, 0);
    printf("read sees: %s\n", rbuf);

    munmap(p, MAP_LEN);
    close(fd);
    return 0;
}
```

预期输出：

```text
mmap sees: hello from kernel
read sees: hello from userspace via mmap
```

随后 `rmmod demo_mmap && dmesg | tail` 能看到内核打印用户写入的字符串——**双向零拷贝可见**得证。

### 5.5 常见坑与排错表（mmap）

| 现象 | 原因 | 解决 |
|------|------|------|
| mmap 返回 EINVAL | 长度/offset 未页对齐，或驱动校验拒绝 | 用户态长度按页对齐；检查 vm_pgoff 逻辑 |
| 映射成功但内核看不到用户写入 | 用了 MAP_PRIVATE（COW） | 必须 MAP_SHARED |
| remap vmalloc 内存后读到乱数据/崩溃 | virt_to_phys 对 vmalloc 无效 | 换 __get_free_pages，或逐页 vmalloc_to_pfn + remap |
| 映射寄存器读到旧值 | 没关 cache | pgprot_noncached / pgprot_writecombine |
| 用户越界映射到相邻内核页 | .mmap 没校验 size 和 pgoff | 严格校验，这是安全边界 |
| DMA 场景 CPU 与设备数据不一致 | cache 一致性未处理 | 用 dma_alloc_coherent 分配 + dma_mmap_coherent 映射 |

---

## 六、ioctl 进阶：安全与 32/64 位兼容

### 6.1 命令编号一句话复习

`_IO/_IOR/_IOW/_IOWR(魔数, 序号, 类型)` 把方向、魔数、序号、参数大小编码进 32 位命令号——细节见基础笔记第十节，此处不重复；本节只讲基础笔记没讲的两件事：**拷贝安全**与**32/64 位兼容**。

### 6.2 拷贝安全清单（面试高频）

```c
static long demo_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
    struct demo_cfg cfg;

    /* 1. 未知命令返回 -ENOTTY（POSIX 约定），不是 -EINVAL */
    if (_IOC_TYPE(cmd) != DEMO_IOC_MAGIC)
        return -ENOTTY;

    /* 2. 用命令号里编码的大小做一致性校验，防止用户态头文件版本错配 */
    if (_IOC_SIZE(cmd) != sizeof(struct demo_cfg))
        return -EINVAL;

    switch (cmd) {
    case DEMO_IOC_SET_CFG:
        /* 3. 一次性整体拷入内核栈，之后只用内核副本 —— 防 TOCTOU */
        if (copy_from_user(&cfg, (void __user *)arg, sizeof(cfg)))
            return -EFAULT;

        /* 4. 对内核副本做完整校验后再使用，绝不二次读用户内存 */
        if (cfg.len > DEMO_MAX_LEN || cfg.mode > DEMO_MODE_MAX)
            return -EINVAL;

        apply_cfg(&cfg);
        return 0;
    }
    return -ENOTTY;
}
```

要点展开：

- **TOCTOU（检查与使用之间的竞态）**：如果先 `copy_from_user` 校验、后再从用户地址读一次数据，恶意程序可以在两次读之间用另一个线程改掉内容，绕过校验。规则：**用户数据只拷一次，校验和使用都针对内核副本**。
- 结构体里带"用户指针 + 长度"的二级拷贝，长度必须先钳制上界再 `copy_from_user`，防止超大 len 造成内核缓冲区溢出。
- 直接解引用 `(int *)arg` 在部分架构上"碰巧能跑"（内核态可访问用户地址），但缺少缺页处理和 SMAP/PAN 保护，是必挂的 review 项——基础笔记已强调，这里补充其安全属性。

### 6.3 compat_ioctl：32 位用户态跑在 64 位内核上

场景：ARM64 内核 + 32 位用户程序（很多存量嵌入式应用如此）。问题根源是 **ABI 差异导致同一份 C 结构体在两侧布局不同**：

| 类型 | 32 位用户态 | 64 位内核 |
|------|-------------|-----------|
| long / unsigned long | 4 字节 | 8 字节 |
| 指针 | 4 字节 | 8 字节 |
| u64 的对齐（x86） | 4 字节对齐(i386) | 8 字节对齐 |

后果链：结构体大小变了 → `_IOC_SIZE` 编进命令号 → **同一个宏在两侧算出的命令号都不一样**，64 位内核的 switch 根本匹配不上 32 位程序发来的 cmd，返回 -ENOTTY。

内核的机制：32 位程序发起 ioctl 时，64 位内核调用 `file_operations.compat_ioctl`（而不是 unlocked_ioctl）。驱动的应对分三档：

```c
/* 档位 1（最佳）：接口定义时就消灭差异 ——
 * 只用 __u32/__u64 等定长类型；不用 long、不用裸指针（指针用 __u64 存）；
 * 手动补齐 padding 使两侧布局逐字节一致。
 * 此时两侧布局天然相同，直接复用： */
.compat_ioctl = compat_ptr_ioctl,   /* 内核提供：转换指针后转发给 unlocked_ioctl */

/* 档位 2：历史接口已含 long/指针，无法改 ——
 * 自己实现 compat_ioctl，定义 32 位版结构体（compat_ulong_t 等），
 * 拷入后逐字段转换成 64 位版，再走公共处理逻辑；
 * 用户指针用 compat_ptr(arg) 转换（处理 s390 等架构的地址修正）。 */

/* 档位 3（错误）：不设置 compat_ioctl ——
 * 32 位程序 ioctl 一律返回 -ENOTTY，兼容性直接断裂。 */
```

面试标准答案浓缩：**新接口用定长类型加显式 padding，把结构体设计成 32/64 位布局一致，然后一行 `compat_ptr_ioctl` 收工；旧接口才需要手写转换。**

### 6.4 常见坑与排错表（ioctl）

| 现象 | 原因 | 解决 |
|------|------|------|
| 32 位程序 ioctl 返回 ENOTTY | 结构体含 long/指针导致命令号不同，或没设 compat_ioctl | 定长类型重设计 + compat_ptr_ioctl |
| 校验通过但数据仍被篡改 | TOCTOU：二次读用户内存 | 单次拷贝，用内核副本 |
| 偶发内核 oops 在 memcpy | 结构体内嵌长度字段未钳制 | 先 min() 再拷贝 |
| 相同代码 x86 正常 ARM 崩溃 | 直接解引用用户指针，ARM 开了 PAN | 一律 copy_from_user |
| 未知命令返回 EINVAL 被测试框架标红 | 约定是 ENOTTY | 默认分支返回 -ENOTTY |

---

## 七、LED 子系统与 gpio-keys：能不写代码就不写代码

### 7.1 工程判断：标准子系统 > 自己写 cdev

前面几章教你"怎么写"，这一章讲"什么时候不该写"。点灯和按键是最常见的需求，内核早已提供**零驱动代码**的标准方案：`leds-gpio` 和 `gpio-keys` 两个平台驱动 + 设备树描述。对比：

| 维度 | 自己写 cdev/misc 点灯 | leds-gpio 子系统 |
|------|----------------------|------------------|
| 驱动代码量 | 100+ 行 C | 0 行，只写设备树 |
| 用户态接口 | 私有 ioctl，无人认识 | /sys/class/leds 标准 ABI，运维和上层框架通用 |
| 高级功能 | 闪烁要自己起线程 | trigger 机制免费获得：heartbeat/网卡活动/mmc 读写/定时闪烁 |
| 电源管理 | 自己实现 suspend/resume | 子系统托管 |
| 去抖/长按（按键） | 自己写定时器 | gpio-keys 内置 debounce-interval、autorepeat |
| 系统唤醒（按键） | 自己配 irq wake | 一行 wakeup-source |

**结论先行的面试表述**：驱动工程师的第一反应不是"写一个字符设备"，而是"内核有没有现成子系统"。LED 归 LED 子系统、按键归 input（经 gpio-keys）、温度传感器归 hwmon/iio、马达归 pwm……自定义 cdev 是**穷尽标准子系统之后的最后选择**，因为私有 ABI 意味着用户态生态全部要自己配套。

### 7.2 设备树写法：leds-gpio

```dts
/ {
    leds {
        compatible = "gpio-leds";       /* 匹配内核 leds-gpio 驱动 */

        led-status {
            /* 新风格用 color + function，老风格用 label */
            label = "sys:green:status";
            gpios = <&gpio1 3 GPIO_ACTIVE_LOW>;   /* 低电平点亮 */
            linux,default-trigger = "heartbeat";  /* 心跳闪烁，看内核活着没 */
            default-state = "off";
        };

        led-net {
            label = "sys:yellow:net";
            gpios = <&gpio1 4 GPIO_ACTIVE_HIGH>;
            default-state = "keep";     /* 保持 bootloader 设置的状态 */
        };
    };
};
```

用户态操作（全 shell，无需任何自研工具）：

```bash
ls /sys/class/leds/                          # sys:green:status  sys:yellow:net
echo 1 > /sys/class/leds/sys:yellow:net/brightness    # 点亮
echo 0 > /sys/class/leds/sys:yellow:net/brightness    # 熄灭
cat /sys/class/leds/sys:green:status/trigger          # 查看可用/当前触发器
echo timer > /sys/class/leds/sys:yellow:net/trigger   # 切成定时闪烁
echo 100 > /sys/class/leds/sys:yellow:net/delay_on    # 亮 100ms
echo 900 > /sys/class/leds/sys:yellow:net/delay_off   # 灭 900ms
```

注意 `GPIO_ACTIVE_LOW` 的价值：极性在设备树里声明一次，`brightness=1` 永远表示"亮"——换板子改硬件极性时**只改 dts 不改任何代码和脚本**。

### 7.3 设备树写法：gpio-keys

```dts
/ {
    gpio-keys {
        compatible = "gpio-keys";

        key-user {
            label = "User Button";
            gpios = <&gpio0 18 GPIO_ACTIVE_LOW>;
            linux,code = <KEY_ENTER>;        /* 上报的 input 键码 */
            debounce-interval = <20>;        /* 软件去抖 20ms */
        };

        key-power {
            label = "Power Button";
            gpios = <&gpio0 19 GPIO_ACTIVE_LOW>;
            linux,code = <KEY_POWER>;
            wakeup-source;                   /* 允许从休眠唤醒系统 */
        };
    };
};
```

它注册的就是第三章讲的 input 设备——事件从 `/dev/input/eventX` 出来，`evtest` 直接可看，第三章的 `read_event.c` 直接可用。gpio-keys 内部帮你完成：申请 gpio、注册中断（或轮询模式 gpio-keys-polled）、去抖、极性转换、input_report_key + input_sync、电源管理。**这就是第三章"为什么走 input"的终极形态：连驱动都不用写。**

### 7.4 常见坑与排错表（LED/gpio-keys）

| 现象 | 原因 | 解决 |
|------|------|------|
| /sys/class/leds 下没有节点 | compatible 拼错 / CONFIG_LEDS_GPIO 未开 | dmesg、zcat /proc/config.gz 检查 |
| brightness 写 1 灯反而灭 | 设备树极性声明反了 | 改 GPIO_ACTIVE_LOW/HIGH |
| 按键抖动出连击 | debounce-interval 缺省或过小 | 按硬件实测设 10~50ms |
| 按 power 键不上报 | linux,code 写了未在能力位声明的自定义值 | 用 input-event-codes.h 里的标准键码 |
| 休眠后按键无法唤醒 | 缺 wakeup-source，或 gpio 控制器不支持 irq wake | dts 加属性 + 确认 SoC 能力 |
| gpio 被占用 probe 失败 | 同一 gpio 被 pinctrl/其他节点引用 | dmesg 查 -EBUSY，梳理 dts 复用 |

---

## 八、面试高频问答速查

逐条背下来不如理解后用自己的话讲，每条都在正文有展开。

1. **misc 设备的本质？** major=10 的共享字符设备框架；misc 核心注册一次 cdev，按 minor 分发到各 miscdevice 的 fops。适合单节点设备，省掉五步注册样板。
2. **misc_open 之后 file->private_data 是什么？** miscdevice 指针（misc 核心填的），标准用法是 container_of 反推外层设备结构体。
3. **sysfs show/store 的缓冲区多大？** 一页（PAGE_SIZE）。所以 sysfs 属性天然不适合大数据，且约定 one value per file。
4. **为什么属性要用 .groups 而不是注册后 device_create_file？** 后者与 udev 存在竞态：uevent 发出时属性可能还没创建。
5. **input_sync 干什么的？** 上报 EV_SYN/SYN_REPORT，标记一组事件的边界，evdev 据此打包投递；不调则事件滞留/粘连。
6. **上报了事件但用户态收不到，第一个查什么？** 是否 input_set_capability 声明过该 type/code——没声明的事件被 input core 丢弃；第二查 input_sync。
7. **poll_wait 会睡眠吗？** 不会。它只把本次 poll 登记到等待队列，睡眠在 poll/select/epoll 核心层完成；驱动 .poll 必须立即返回掩码。
8. **epoll 为什么高效（驱动视角）？** epoll_ctl(ADD) 时通过 poll_table 的 _qproc 往驱动等待队列挂的是回调（ep_poll_callback）而非进程；驱动 wake_up 时回调把就绪 fd 放入 rdllist；epoll_wait 只处理就绪链表，成本与就绪数成正比，且注册只做一次。驱动零改动，同一个 .poll 通吃三种模型。
9. **remap_pfn_range 对内存的要求？** 物理连续 + 页对齐；kmalloc/__get_free_pages 可以，vmalloc 不行（物理不连续，且 virt_to_phys 对其无效）；映射寄存器必须 pgprot_noncached。
10. **mmap 用户写了内核看不到？** 九成是 MAP_PRIVATE 触发了 COW，必须 MAP_SHARED。
11. **compat_ioctl 解决什么问题？** 32 位用户态在 64 位内核上 long/指针/u64 对齐差异导致结构体布局与命令号不一致；最佳实践是接口用定长类型+显式 padding，然后 .compat_ioctl = compat_ptr_ioctl。
12. **什么时候才自己写字符设备？** 穷尽标准子系统（input/led/hwmon/iio/rtc/watchdog/uio…）都不匹配设备语义时。私有 cdev 意味着私有 ABI 和全套自研用户态生态，是最后手段。

---

## 九、自测题

答案统一在第十节，先自己作答再核对。

1. `misc_register` 相比手写 cdev 少做了哪些事？它内部大致做了哪几件事？什么情况下必须放弃 misc 回到手写 cdev？
2. 在 misc 设备的 read 回调里，如何在不使用全局变量的情况下拿到自己的设备结构体？写出关键代码（一行 container_of）并说明前提。
3. `DEVICE_ATTR_RW(freq)` 展开后对你的代码提出了哪两个强制要求？store 函数返回 0 会发生什么现象？
4. 为什么"设备注册成功后再循环调用 device_create_file"是有竞态的？正确做法是什么？
5. 触摸屏驱动一次采样上报了 ABS_X、ABS_Y、BTN_TOUCH 三个事件但漏了 input_sync，用户态会观察到什么？为什么？
6. input_register_device 成功之后，卸载路径里能否调用 input_free_device？为什么？失败路径呢？
7. 描述从"驱动定时器里 wake_up_interruptible"到"用户态 epoll_wait 返回"的完整链路，指出 epoll 的回调是什么时候、通过什么机制挂到驱动等待队列上的。
8. select/poll 每次系统调用的开销包含哪三块重复工作？epoll 分别是怎么消除它们的？
9. 驱动 .mmap 中不校验 `vma->vm_pgoff` 和映射长度会造成什么级别的问题？写出校验应满足的不等式。
10. 用 vmalloc 分配的缓冲区直接 `remap_pfn_range(virt_to_phys(buf)...)` 会怎样？正确的两种替代方案是什么？
11. 一个 ioctl 接口的参数结构体里有 `unsigned long flags` 和一个 `void *data` 字段，32 位程序在 64 位内核上调用它会失败在哪一步？给出重新设计后的结构体定义。
12. 领导让你给板子加一个"网络指示灯：有流量闪烁"和一个"恢复出厂按键：长按 5 秒触发"，你的技术方案分别是什么？各需要写多少驱动代码？

---

## 十、自测题参考答案

**1.** 少做：alloc_chrdev_region、cdev_init/cdev_add、class_create、device_create 以及对应的四层错误回滚。它内部：从 misc 框架的位图/链表分配 minor（或用你指定的静态 minor）、把 miscdevice 挂入全局链表、在 misc class 下 device_create 出 /dev 节点；open 时由 misc 核心按 minor 查表并把 file->f_op 替换为你的 fops。必须回到手写 cdev 的情况：需要多个 minor 组成的设备组、需要自定义 class 或自定义 uevent 行为、需要独占 major。

**2.** 前提：misc_open 已把 `file->private_data` 设为 miscdevice 指针，且自己的 open（如果有）没有覆盖它；miscdevice 必须内嵌在设备结构体中。关键代码：
```c
struct my_dev *d = container_of(file->private_data, struct my_dev, misc);
```

**3.** 两个强制要求：必须存在名为 `freq_show` 和 `freq_store` 的函数（宏用 `##` 拼接函数名，缺一个就链接不上）；生成的变量名固定为 `dev_attr_freq`，attrs 数组里要用它。store 返回 0 表示"一个字节都没消费"，VFS 层会带着剩余数据反复重试，用户态表现为 `echo` 卡死循环。

**4.** device_create 时内核已向 udev 发送 uevent，udev 规则/用户脚本可能立刻去读属性文件；如果属性是之后循环创建的，此刻还不存在，读到 ENOENT——注册时序竞态。正确做法：把 attribute_group 填到注册接口的 groups 字段（miscdevice.groups、driver.dev_groups 等），由设备核心在创建设备的同一流程里创建属性，对外原子可见。

**5.** 用户态（evtest 或 read）看不到这组事件，或它们与下一次采样的事件粘成一包无法区分时刻边界。因为 evdev 以 EV_SYN/SYN_REPORT 作为打包投递的分隔符，没有 sync 事件就一直缓存等待边界；下次 sync 到来时两次采样被并进同一个报告，坐标可能被后值覆盖解释。

**6.** 成功后不能：input_register_device 成功意味着所有权和生命周期移交给 input core（引用计数管理），只能 input_unregister_device，再 free 会二次释放崩溃。失败路径必须 input_free_device，因为此时设备还归驱动所有，不 free 就泄漏。

**7.** 链路：epoll_ctl(EPOLL_CTL_ADD) 时核心层调用驱动 .poll，poll_wait 执行 poll_table 里的 `_qproc = ep_ptable_queue_proc`，它创建带唤醒回调 ep_poll_callback 的等待项挂入驱动等待队列（此为回调挂载时机，仅此一次）。之后驱动定时器 wake_up_interruptible 遍历等待队列执行各项唤醒函数 → ep_poll_callback 把该 fd 的 epitem 挂入 epoll 实例的就绪链表 rdllist，并唤醒睡在 epoll_wait 中的进程 → epoll_wait 醒来只遍历 rdllist，对就绪项再调一次 .poll 确认掩码后拷回用户态返回。

**8.** 三块重复工作：(a) 全量遍历 n 个 fd 逐个调 .poll 收集状态；(b) 把当前进程注册到 n 个等待队列（醒后还要全部注销）；(c) 被唤醒后再次全量扫描确认谁就绪。epoll：注册只在 EPOLL_CTL_ADD 做一次（消除 b）；就绪由驱动 wake_up 触发回调主动登记到 rdllist（消除 a 的每次全调）；epoll_wait 只看就绪链表（消除 c 的全量扫描），复杂度从每次 O(n) 降为 O(就绪数)。

**9.** 安全漏洞级别：用户可通过大 offset/length 把相邻的内核物理页映射进自己地址空间，读写任意内核内存实现提权。校验不等式（设缓冲区 BUF_SIZE 字节）：
```c
vma->vm_pgoff <= BUF_SIZE >> PAGE_SHIFT
且 (vma->vm_end - vma->vm_start) <= BUF_SIZE - (vma->vm_pgoff << PAGE_SHIFT)
```

**10.** virt_to_phys 对 vmalloc 地址返回错误的物理地址（它只对线性映射区做减偏移换算），映射到的是无关物理页，读写乱数据甚至破坏其他子系统内存。替代方案：(a) 换 __get_free_pages/kmalloc 获得物理连续内存后整段 remap；(b) 保留 vmalloc，在 .mmap 里逐页 `vmalloc_to_pfn` 后逐页 remap_pfn_range，或实现 vm_operations_struct 的 fault 回调按需建立单页映射。

**11.** 失败在命令号匹配：32 位侧 long 和指针都是 4 字节，结构体尺寸与 64 位侧不同，_IOC_SIZE 编码进 cmd 后两侧命令号不相等，内核 switch 不命中返回 -ENOTTY（即使命中，字段偏移也全错）。重新设计：
```c
struct my_arg {
    __u64 data;    /* 指针装进 __u64，用户态填 (uintptr_t)ptr */
    __u32 flags;
    __u32 __pad;   /* 显式补齐到 8 字节倍数，两侧布局逐字节一致 */
};
```
然后 `.compat_ioctl = compat_ptr_ioctl` 即可。

**12.** 两个需求都零驱动代码。网络灯：设备树 gpio-leds 节点 + `linux,default-trigger = "netdev"`（再通过 /sys/class/leds/xxx/device_name、rx、tx 属性绑定网卡与闪烁条件）。恢复出厂键：设备树 gpio-keys 节点上报 KEY_RESTART（debounce-interval 去抖），"长按 5 秒"的判定属于策略，放在用户态守护进程里：epoll 监听 /dev/input/eventX，收到按下事件启动 5 秒定时器（timerfd），抬起则取消，超时即执行恢复脚本。内核只报事实（按下/抬起），策略留给用户态——机制与策略分离。

---

## 延伸阅读

- 内核源码：`drivers/char/misc.c`（不到 300 行，最适合读的框架源码）、`fs/eventpoll.c`（ep_poll_callback）、`drivers/input/input.c`、`drivers/leds/leds-gpio.c`、`drivers/input/keyboard/gpio_keys.c`
- 内核文档：`Documentation/filesystems/sysfs.rst`、`Documentation/input/input-programming.rst`、`Documentation/driver-api/pin-control.rst`
- 下一步：platform 驱动 + 设备树资源获取（基础笔记第十七节的路线），把本文的 misc/input/poll 示例改造成从设备树 probe 的真实外设驱动。
