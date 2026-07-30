# 嵌入式 Linux 开发完全小白指南

> 本文档面向完全没有 Linux 基础的嵌入式开发者，从零开始，每一步都有例子。

---

## 第一章：认识 Linux

### 1.1 什么是 Linux？

Linux 是一个**开源的操作系统内核**，和 Windows、macOS 一样，都是操作系统。但 Linux 免费、开源、可定制，所以被广泛用于：

- 服务器（大部分网站都跑在 Linux 上）
- 嵌入式设备（路由器、智能摄像头、车载系统、智能手表）
- 超级计算机（全球 Top 500 超算 100% 跑 Linux）
- Android 手机（Android 底层就是 Linux）

### 1.2 什么是发行版（Distribution）？

Linux 内核本身只是一个"核心"，不同团队把内核 + 各种软件打包在一起，就成了不同的**发行版**。

常见的发行版：

| 发行版 | 特点 | 适用场景 |
|--------|------|----------|
| **Ubuntu** | 最适合新手，社区大，资料多 | 开发、学习首选 |
| **Debian** | Ubuntu 的上游，稳定 | 服务器 |
| **CentOS / Rocky Linux** | 企业级，RHEL 的免费版 | 服务器 |
| **Arch Linux** | 滚动更新，极简 | 进阶用户 |
| **Buildroot / Yocto** | 专门用来构建嵌入式 Linux 系统 | 嵌入式开发 |

**建议：** 开发电脑用 Ubuntu 22.04 或 24.04，嵌入式目标板用 Buildroot 或 Yocto 构建。

### 1.3 Windows 用户怎么用 Linux？

你不需要放弃 Windows，有三种方式：

**方式一：虚拟机（推荐新手）**

在 Windows 上安装 VMware 或 VirtualBox，然后在虚拟机里装 Ubuntu。

```
Windows 上操作：
1. 下载 VMware Workstation Player（免费）
2. 下载 Ubuntu 22.04 镜像（.iso 文件，约 4GB）
3. VMware 里新建虚拟机，选 Ubuntu 镜像
4. 分配 2 核 CPU、4GB 内存、40GB 硬盘
5. 开机安装，跟着提示走
```

**方式二：WSL2（Windows Subsystem for Linux）**

Windows 10/11 自带的功能，不用装虚拟机。

```powershell
# 在 Windows PowerShell（管理员）中执行：
wsl --install -d Ubuntu-22.04

# 安装完重启，打开 "Ubuntu" 终端，设置用户名密码
# 就能直接在 Windows 里用 Linux 命令了
```

**方式三：双系统**

开机选择进 Windows 还是 Linux，性能最好但折腾多，新手不推荐。

---

## 第二章：Linux 基础命令

> 打开终端（Terminal），开始敲命令。

### 2.1 文件和目录操作

Linux 的目录结构是一棵倒置的树，根目录是 `/`：

```
/
├── home/          ← 用户目录（你的文件在这里）
│   └── dunk-li/       ← 你的用户名
│       ├── Desktop/
│       ├── Documents/
│       └── Downloads/
├── etc/           ← 系统配置文件
├── var/           ← 日志、缓存等
├── usr/           ← 用户安装的软件
├── tmp/           ← 临时文件（重启清空）
├── dev/           ← 设备文件（硬盘、串口等）
├── proc/          ← 进程信息（虚拟文件系统）
└── root/          ← root 用户的家目录
```

**常用命令：**

```bash
# 查看当前目录
pwd
# 输出：/home/dunk-li

# 列出当前目录的文件
ls              # 简单列表
ls -l           # 详细信息（权限、大小、时间）
ls -la          # 包括隐藏文件（以 . 开头的文件）
ls -lh          # 人类可读的文件大小（KB、MB）

# 切换目录
cd /home        # 绝对路径，跳到 /home
cd Documents    # 相对路径，跳到当前目录下的 Documents
cd ..           # 回到上一级目录
cd ~            # 回到家目录（等同于 cd /home/你的用户名）
cd -            # 回到上一次所在的目录

# 创建目录
mkdir mydir             # 创建 mydir 目录
mkdir -p a/b/c          # 递归创建多级目录

# 创建文件
touch hello.txt         # 创建空文件（如果已存在则更新时间戳）

# 复制
cp hello.txt hello_backup.txt        # 复制文件
cp -r mydir mydir_backup             # 复制目录（-r 表示递归）

# 移动 / 重命名
mv hello.txt /tmp/              # 移动文件到 /tmp
mv hello.txt hi.txt             # 重命名

# 删除
rm hello.txt                    # 删除文件
rm -r mydir                     # 删除目录
rm -rf mydir                    # 强制删除，不提示确认（慎用！）

# 查看文件内容
cat hello.txt                   # 一次性输出全部内容
less hello.txt                  # 分页查看（按 q 退出，空格翻页）
head -20 hello.txt              # 只看前 20 行
tail -20 hello.txt              # 只看后 20 行
tail -f /var/log/syslog         # 实时查看日志（Ctrl+C 退出）
```

### 2.2 文件权限

Linux 中每个文件都有权限信息：

```bash
$ ls -l
-rw-r--r-- 1 dunk-li dunk-li 1024 May 25 10:00 hello.txt
drwxr-xr-x 2 dunk-li dunk-li 4096 May 25 10:00 mydir
```

解读：

```
-rw-r--r-- 分解：
-   → 文件类型（- 普通文件，d 目录，l 链接）
rw- → 所有者权限（r 读 w 写 x 执行）
r-- → 所属组权限
r-- → 其他人权限
```

**修改权限：**

```bash
# 给文件添加可执行权限
chmod +x script.sh

# 用数字表示权限（r=4, w=2, x=1，相加）
chmod 755 script.sh    # 所有者 rwx(7)，组 rx(5)，其他人 rx(5)
chmod 644 hello.txt    # 所有者 rw(6)，组 r(4)，其他人 r(4)

# 修改所有者
sudo chown root:root hello.txt
```

### 2.3 用户和权限管理

```bash
# 查看当前用户
whoami

# 切换到 root 用户（需要 root 密码）
su -

# 以 root 权限执行单条命令（需要当前用户密码）
sudo apt update

# 添加用户
sudo useradd -m -s /bin/bash newuser    # -m 创建家目录，-s 指定 shell

# 设置密码
sudo passwd newuser

# 删除用户
sudo userdel -r newuser

# 把用户加入 sudo 组（获得 sudo 权限）
sudo usermod -aG sudo newuser
```

### 2.4 软件安装

**Ubuntu / Debian 系：**

```bash
# 更新软件源列表
sudo apt update

# 搜索软件
apt search vim

# 安装软件
sudo apt install vim

# 卸载软件
sudo apt remove vim

# 卸载并删除配置
sudo apt purge vim

# 清理不再需要的依赖
sudo apt autoremove
```

**编译安装（嵌入式开发常用）：**

```bash
# 下载源码
wget https://example.com/software-1.0.tar.gz

# 解压
tar -xzf software-1.0.tar.gz
cd software-1.0

# 编译三部曲
./configure          # 检查依赖，生成 Makefile
make                 # 编译（-j4 表示 4 个线程并行编译）
sudo make install    # 安装到系统目录
```

### 2.5 文本编辑器

**nano（新手友好）：**

```bash
nano hello.txt
# 编辑内容
# Ctrl+O 保存，Ctrl+X 退出
```

**vim（嵌入式开发必备）：**

```bash
vim hello.txt
```

vim 的基本操作：

```
模式切换：
  按 i        → 进入插入模式（可以打字）
  按 Esc      → 回到普通模式
  按 :        → 进入命令模式

常用命令（在普通模式下）：
  :w          → 保存
  :q          → 退出
  :wq         → 保存并退出
  :q!         → 不保存强制退出
  dd          → 删除当前行
  yy          → 复制当前行
  p           → 粘贴
  /keyword    → 搜索 keyword（按 n 下一个）
  :set nu     → 显示行号
  u           → 撤销
  Ctrl+r      → 重做
```

---

## 第三章：Shell 脚本编程

### 3.1 什么是 Shell？

Shell 就是命令行解释器，你敲的命令都是 Shell 去执行的。最常见的 Shell 是 **bash**。

Shell 脚本就是把多条命令写到一个文件里，批量执行，类似 Windows 的 `.bat` 批处理文件。

### 3.2 第一个脚本

```bash
#!/bin/bash
# 这是注释，第一行叫 shebang，告诉系统用 bash 来执行

echo "Hello, World!"
echo "当前用户: $(whoami)"
echo "当前时间: $(date)"
```

运行：

```bash
# 方式一：用 bash 执行
bash hello.sh

# 方式二：添加执行权限后直接运行
chmod +x hello.sh
./hello.sh
```

### 3.3 变量

```bash
#!/bin/bash

# 定义变量（等号两边不能有空格！）
name="Linux"
version=6
PI=3.14

# 使用变量（加 $ 或 ${}）
echo "学习 $name"
echo "学习 ${name}开发"

# 只读变量
readonly name

# 删除变量（readonly 的不能删除）
unset version

# 字符串
str1="Hello"
str2="World"
echo "$str1 $str2"          # Hello World
echo "${#str1}"              # 5（字符串长度）

# 命令替换
current_date=$(date +%Y-%m-%d)
echo "今天是 $current_date"

file_count=$(ls | wc -l)
echo "当前目录有 $file_count 个文件"
```

### 3.4 条件判断

```bash
#!/bin/bash

# if 语句
age=18

if [ $age -ge 18 ]; then
    echo "成年人"
elif [ $age -ge 12 ]; then
    echo "青少年"
else
    echo "儿童"
fi

# 文件判断
file="/etc/passwd"

if [ -f "$file" ]; then
    echo "$file 是普通文件"
fi

if [ -d "/tmp" ]; then
    echo "/tmp 是目录"
fi

if [ -r "$file" ]; then
    echo "$file 可读"
fi

if [ -x "/bin/ls" ]; then
    echo "/bin/ls 可执行"
fi
```

常用判断符号：

| 符号 | 含义 | 示例 |
|------|------|------|
| `-eq` | 等于 | `[ $a -eq $b ]` |
| `-ne` | 不等于 | `[ $a -ne $b ]` |
| `-gt` | 大于 | `[ $a -gt $b ]` |
| `-lt` | 小于 | `[ $a -lt $b ]` |
| `-ge` | 大于等于 | `[ $a -ge $b ]` |
| `-le` | 小于等于 | `[ $a -le $b ]` |
| `=` | 字符串相等 | `[ "$a" = "$b" ]` |
| `!=` | 字符串不等 | `[ "$a" != "$b" ]` |
| `-z` | 字符串为空 | `[ -z "$a" ]` |
| `-f` | 文件存在且是普通文件 | `[ -f "$file" ]` |
| `-d` | 目录存在 | `[ -d "$dir" ]` |
| `-e` | 文件/目录存在 | `[ -e "$path" ]` |

### 3.5 循环

```bash
#!/bin/bash

# for 循环 - 遍历列表
for fruit in apple banana cherry; do
    echo "水果: $fruit"
done

# for 循环 - C 风格
for ((i=1; i<=5; i++)); do
    echo "数字: $i"
done

# for 循环 - 遍历文件
for file in *.txt; do
    echo "文件: $file"
done

# while 循环
count=1
while [ $count -le 5 ]; do
    echo "计数: $count"
    count=$((count + 1))
done

# until 循环（条件为假时执行）
num=1
until [ $num -gt 5 ]; do
    echo "数字: $num"
    num=$((num + 1))
done
```

### 3.6 函数

```bash
#!/bin/bash

# 定义函数
say_hello() {
    local name=$1    # local 表示局部变量
    echo "Hello, $name!"
}

# 调用函数
say_hello "Linux"

# 带返回值的函数
add() {
    local result=$(($1 + $2))
    echo $result
}

sum=$(add 3 5)
echo "3 + 5 = $sum"

# 检查上一条命令是否成功
check_command() {
    if [ $? -eq 0 ]; then
        echo "命令执行成功"
    else
        echo "命令执行失败"
    fi
}

ls /tmp
check_command

ls /nonexistent
check_command
```

### 3.7 实用脚本示例

**示例 1：批量重命名文件**

```bash
#!/bin/bash
# 把当前目录所有 .jpeg 改成 .jpg
count=0
for file in *.jpeg; do
    if [ -f "$file" ]; then
        new_name="${file%.jpeg}.jpg"
        mv "$file" "$new_name"
        echo "重命名: $file → $new_name"
        count=$((count + 1))
    fi
done
echo "共重命名 $count 个文件"
```

**示例 2：监控磁盘空间**

```bash
#!/bin/bash
# 磁盘使用率超过 80% 就报警
threshold=80
usage=$(df / | tail -1 | awk '{print $5}' | sed 's/%//')

if [ $usage -gt $threshold ]; then
    echo "警告: 磁盘使用率 ${usage}%，超过阈值 ${threshold}%"
else
    echo "磁盘使用率正常: ${usage}%"
fi
```

**示例 3：交叉编译脚本（嵌入式用）**

```bash
#!/bin/bash
# 设置交叉编译工具链
export CROSS_COMPILE=arm-linux-gnueabihf-
export ARCH=arm

# 编译
make -j$(nproc)

if [ $? -eq 0 ]; then
    echo "编译成功"
    ${CROSS_COMPILE}strip output.elf -o output_strip.elf
    echo "已 strip，文件大小:"
    ls -lh output_strip.elf
else
    echo "编译失败"
    exit 1
fi
```

---

## 第四章：Linux 开发工具

### 4.1 GCC 编译器

GCC 是 Linux 下最常用的 C/C++ 编译器。

**基本用法：**

```bash
# 编译 C 文件
gcc hello.c -o hello

# 运行
./hello

# 常用选项
gcc -Wall hello.c -o hello         # 开启所有警告
gcc -g hello.c -o hello            # 加调试信息（用于 gdb）
gcc -O2 hello.c -o hello           # 优化等级 2
gcc -static hello.c -o hello       # 静态链接
gcc -E hello.c -o hello.i          # 只做预处理
gcc -S hello.c -o hello.s          # 只生成汇编
gcc -c hello.c -o hello.o          # 只编译不链接
```

**编译过程：**

```
源码 (.c)
  ↓ 预处理（-E）展开宏、头文件
预处理后的文件 (.i)
  ↓ 编译（-S）转成汇编
汇编文件 (.s)
  ↓ 汇编（-c）转成机器码
目标文件 (.o)
  ↓ 链接 库文件
可执行文件
```

**多文件编译：**

```bash
# 方式一：直接一起编译
gcc main.c utils.c -o app

# 方式二：分别编译再链接
gcc -c main.c -o main.o
gcc -c utils.c -o utils.o
gcc main.o utils.o -o app
```

### 4.2 Makefile

当项目文件多了，手动敲 gcc 命令太麻烦，用 Makefile 来管理编译。

**最简单的 Makefile：**

```makefile
# Makefile
app: main.o utils.o
	gcc main.o utils.o -o app

main.o: main.c
	gcc -c main.c -o main.o

utils.o: utils.c
	gcc -c utils.c -o utils.o

clean:
	rm -f *.o app
```

使用：

```bash
make          # 编译
make clean    # 清理
```

**进阶 Makefile（推荐写法）：**

```makefile
# 编译器
CC = gcc
CFLAGS = -Wall -g

# 目标
TARGET = app

# 源文件和目标文件
SRCS = $(wildcard *.c)
OBJS = $(SRCS:.c=.o)

# 默认目标
$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET)

# 模式规则
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# 清理
clean:
	rm -f $(OBJS) $(TARGET)

# 伪目标（不是文件名）
.PHONY: clean
```

**Makefile 变量说明：**

| 变量 | 含义 |
|------|------|
| `$@` | 目标文件名 |
| `$<` | 第一个依赖文件名 |
| `$^` | 所有依赖文件名 |
| `$(wildcard *.c)` | 匹配所有 .c 文件 |
| `$(SRCS:.c=.o)` | 把 .c 替换成 .o |

### 4.3 GDB 调试器

```bash
# 编译时加 -g
gcc -g hello.c -o hello

# 启动 gdb
gdb ./hello
```

**GDB 常用命令：**

```
(gdb) break main          # 在 main 函数设断点
(gdb) break hello.c:10    # 在第 10 行设断点
(gdb) run                 # 运行程序
(gdb) next (n)            # 单步执行（不进入函数）
(gdb) step (s)            # 单步执行（进入函数）
(gdb) continue (c)        # 继续运行到下一个断点
(gdb) print var           # 打印变量值
(gdb) print *ptr          # 打印指针指向的值
(gdb) backtrace (bt)      # 查看调用栈
(gdb) info locals         # 查看所有局部变量
(gdb) list (l)            # 显示源码
(gdb) quit (q)            # 退出
```

**GDB 调试示例：**

```c
// test.c
#include <stdio.h>

int add(int a, int b) {
    int sum = a + b;    // 在这行打断点
    return sum;
}

int main() {
    int x = 3, y = 5;
    int result = add(x, y);
    printf("%d + %d = %d\n", x, y, result);
    return 0;
}
```

```bash
gcc -g test.c -o test
gdb ./test

(gdb) break add
Breakpoint 1 at 0x1149: file test.c, line 4.

(gdb) run
Starting program: /home/user/test
Breakpoint 1, add (a=3, b=5) at test.c:4
4	    int sum = a + b;

(gdb) print a
$1 = 3

(gdb) print b
$2 = 5

(gdb) next
5	    return sum;

(gdb) print sum
$3 = 8

(gdb) continue
3 + 5 = 8
[Inferior 1 exited normally]
```

### 4.4 Git 版本控制

```bash
# 安装
sudo apt install git

# 配置用户信息（只需一次）
git config --global user.name "Your Name"
git config --global user.email "your@email.com"

# 初始化仓库
mkdir myproject && cd myproject
git init

# 查看状态
git status

# 添加文件到暂存区
git add hello.c              # 添加单个文件
git add .                    # 添加所有文件

# 提交
git commit -m "第一次提交"

# 查看提交历史
git log
git log --oneline            # 简洁版

# 查看改动
git diff                     # 工作区 vs 暂存区
git diff --staged            # 暂存区 vs 上次提交

# 撤销工作区修改
git checkout -- hello.c

# 撤销暂存
git reset HEAD hello.c

# 创建分支
git branch feature
git checkout feature
# 或者一步完成：
git checkout -b feature

# 切换分支
git checkout main

# 合并分支
git checkout main
git merge feature

# 删除分支
git branch -d feature

# 推送到远程
git remote add origin https://github.com/user/repo.git
git push -u origin main

# 拉取远程代码
git pull origin main
```

---

## 第五章：认识嵌入式 Linux

### 5.1 嵌入式 Linux 和桌面 Linux 的区别

| | 桌面 Linux | 嵌入式 Linux |
|--|-----------|-------------|
| 硬件 | x86 PC | ARM / MIPS / RISC-V 开发板 |
| 存储 | 几十 GB 硬盘 | 几 MB~几 GB Flash |
| 内存 | 8-32 GB | 64MB-2GB |
| 交互 | 鼠标键盘显示器 | 可能没有屏幕，串口调试 |
| 系统 | Ubuntu/Debian 完整安装 | Buildroot/Yocto 精简定制 |
| 启动 | 30 秒~1 分钟 | 几秒内 |

### 5.2 嵌入式 Linux 系统的组成

一个完整的嵌入式 Linux 系统由 4 部分组成：

```
┌─────────────────────────────────┐
│         应用程序（Application）     │  你写的业务代码
├─────────────────────────────────┤
│         根文件系统（Rootfs）        │  /bin, /lib, /etc 等
├─────────────────────────────────┤
│         Linux 内核（Kernel）       │  进程管理、驱动、网络等
├─────────────────────────────────┤
│         Bootloader（U-Boot）      │  上电引导，加载内核
├─────────────────────────────────┤
│         硬件（Hardware）           │  SoC + 外设
└─────────────────────────────────┘
```

**启动流程：**

```
上电 → Bootloader（U-Boot）→ 加载 Linux 内核 → 挂载根文件系统 → 执行 init → 运行应用程序
```

### 5.3 交叉编译

**为什么需要交叉编译？**

嵌入式开发板（ARM）性能弱，编译太慢甚至没法编译。所以我们在 **PC（x86）上编译**，生成 **ARM 可执行文件**，再烧到开发板上运行。

```
PC（x86）上编译
    ↓ 交叉编译工具链
ARM 可执行文件
    ↓ 传输到开发板
开发板（ARM）上运行
```

**安装交叉编译工具链：**

```bash
# 安装 ARM 交叉编译器
sudo apt install gcc-arm-linux-gnueabihf    # 32 位 ARM
sudo apt install gcc-aarch64-linux-gnu      # 64 位 ARM

# 验证安装
arm-linux-gnueabihf-gcc --version
```

**交叉编译示例：**

```c
// hello.c
#include <stdio.h>
int main() {
    printf("Hello, Embedded Linux!\n");
    return 0;
}
```

```bash
# 在 PC 上交叉编译
arm-linux-gnueabihf-gcc hello.c -o hello_arm

# 查看文件信息
file hello_arm
# 输出：hello_arm: ELF 32-bit LSB executable, ARM, EABI5 ...

# 普通编译（PC 上运行）
gcc hello.c -o hello_pc
file hello_pc
# 输出：hello_pc: ELF 64-bit LSB executable, x86-64 ...
```

**传输到开发板运行：**

```bash
# 方式一：scp（通过网络）
scp hello_arm root@192.168.1.100:/tmp/

# 方式二：adb（Android 设备常用）
adb push hello_arm /tmp/

# 方式三：NFS 网络文件系统（开发时最方便）
# PC 上导出目录，开发板挂载，直接运行

# 在开发板上运行
chmod +x /tmp/hello_arm
/tmp/hello_arm
# 输出：Hello, Embedded Linux!
```

### 5.4 开发板常见接口

```
开发板
├── UART（串口）      ← 调试终端，查看 log，最常用
├── Ethernet（网口）   ← 网络通信，传输文件
├── USB               ← 外接设备
├── SD 卡槽           ← 存储系统镜像
├── JTAG/SWD          ← 调试接口
├── GPIO              ← 控制 LED、读取按键
├── I2C / SPI         ← 接传感器、屏幕
├── MIPI / LVDS       ← 接显示屏
└── Camera 接口       ← 接摄像头
```

---

## 第六章：U-Boot 引导加载程序

### 6.1 什么是 U-Boot？

U-Boot（Universal Bootloader）是嵌入式 Linux 最常用的引导程序，负责：

1. 初始化硬件（时钟、DDR、串口等）
2. 加载 Linux 内核到内存
3. 传递启动参数给内核
4. 跳转到内核执行

### 6.2 U-Boot 命令

开发板上电后，在倒计时阶段按任意键进入 U-Boot 命令行：

```
=> help                          # 查看所有命令
=> printenv                      # 查看所有环境变量

# 常用命令
=> version                       # U-Boot 版本
=> bdinfo                        # 板子信息（内存地址、时钟等）

# 内存操作
=> md 0x80000000 10              # 查看内存地址 0x80000000 处的 16 个字
=> mw 0x80000000 0x12345678      # 往内存写数据

# 网络
=> ping 192.168.1.1              # 测试网络
=> tftp 0x80000000 uImage        # 通过 TFTP 下载文件到内存

# 启动相关
=> boot                          # 启动内核（执行 bootcmd）
=> bootm 0x80000000              # 从指定地址启动内核

# 设置环境变量
=> setenv bootargs "console=ttyS0,115200 root=/dev/mmcblk0p2"
=> saveenv                       # 保存环境变量到 Flash
```

### 6.3 U-Boot 环境变量

最重要的几个环境变量：

```
# bootcmd：自动启动时执行的命令（倒计时结束后自动执行）
bootcmd=tftp 0x80000000 uImage; bootm 0x80000000

# bootargs：传给 Linux 内核的启动参数
bootargs=console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait

# ipaddr：开发板 IP 地址
ipaddr=192.168.1.100

# serverip：TFTP 服务器（你的 PC）的 IP
serverip=192.168.1.10
```

---

## 第七章：Linux 内核

### 7.1 获取内核源码

```bash
# 从官网下载
wget https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.6.tar.xz

# 或用 git
git clone https://github.com/torvalds/linux.git

# 解压
tar -xf linux-6.6.tar.xz
cd linux-6.6
```

### 7.2 内核源码目录结构

```
linux-6.6/
├── arch/          ← 各架构的代码（arm, arm64, x86 等）
├── block/         ← 块设备（硬盘、SD 卡）
├── drivers/       ← 所有驱动程序（重点！）
├── fs/            ← 文件系统（ext4, fat, yaffs 等）
├── include/       ← 头文件
├── init/          ← 内核启动代码
├── kernel/        ← 进程管理、调度器
├── lib/           ← 内核库函数
├── mm/            ← 内存管理
├── net/           ← 网络协议栈
├── scripts/       ← 编译辅助脚本
├── security/      ← 安全模块（SELinux 等）
├── sound/         ← 音频驱动
├── Makefile       ← 顶层 Makefile
└── .config        ← 内核配置文件（make menuconfig 生成）
```

### 7.3 内核配置

```bash
# 查看默认配置（以 ARM 为例）
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- exynos_defconfig

# 图形化配置（需要安装 libncurses-dev）
sudo apt install libncurses-dev
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- menuconfig
```

`menuconfig` 界面操作：

```
方向键      → 移动
回车        → 进入子菜单 / 确认
空格        → 切换选项（[*] 编入内核，[M] 编译为模块，[ ] 不编译）
?          → 查看帮助
/          → 搜索
Esc Esc    → 返回上一级
```

**配置选项含义：**

```
[*] Built-in    → 编进内核镜像（zImage），启动就能用
[M] Module      → 编译为 .ko 模块，可以动态加载卸载
[ ] Not         → 不编译
```

### 7.4 编译内核

```bash
# 编译内核镜像
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- -j$(nproc)

# 编译设备树
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- dtbs

# 编译内核模块
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- modules

# 安装模块到指定目录
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- INSTALL_MOD_PATH=/tmp/rootfs modules_install
```

编译产物：

```
arch/arm/boot/zImage        ← 内核镜像
arch/arm/boot/dts/*.dtb     ← 设备树文件
drivers/**/*.ko             ← 内核模块
```

### 7.5 设备树（Device Tree）

**什么是设备树？**

以前，硬件信息写死在内核代码里，每换一块板子就要改内核源码。设备树把硬件描述**独立出来**，内核不需要改代码就能支持不同板子。

**设备树文件格式（.dts）：**

```dts
/ {
    model = "My ARM Board";
    compatible = "myvendor,myboard";

    chosen {
        bootargs = "console=ttyS0,115200";
    };

    memory {
        reg = <0x80000000 0x20000000>;    /* 512MB DDR */
    };

    leds {
        compatible = "gpio-leds";

        led0 {
            label = "heartbeat";
            gpios = <&gpio1 5 GPIO_ACTIVE_HIGH>;
        };
    };

    serial@10000000 {
        compatible = "ns16550a";
        reg = <0x10000000 0x100>;
        clock-frequency = <24000000>;
    };
};
```

**设备树的编译：**

```bash
# .dts → .dtb（设备树二进制）
dtc -I dts -O dtb -o myboard.dtb myboard.dts

# .dtb → .dts（反编译）
dtc -I dtb -O dts -o myboard.dts myboard.dtb
```

---

## 第八章：根文件系统

### 8.1 什么是根文件系统？

根文件系统（Rootfs）是 Linux 启动后挂载的**第一个文件系统**，包含系统运行所需的基本目录和文件：

```
rootfs/
├── bin/         ← 基本命令（ls, cat, cp 等）
├── sbin/        ← 系统命令（ifconfig, reboot 等）
├── etc/         ← 配置文件
├── lib/         ← 共享库
├── dev/         ← 设备文件
├── proc/        ← 进程信息（虚拟）
├── sys/         ← 设备信息（虚拟）
├── tmp/         ← 临时文件
├── var/         ← 日志等
├── usr/         ← 用户程序和库
└── home/        ← 用户目录
```

### 8.2 用 BusyBox 制作最小根文件系统

BusyBox 把 ls、cat、sh 等上百个命令集成到一个二进制文件中，是制作嵌入式根文件系统的标准工具。

```bash
# 下载 BusyBox
wget https://busybox.net/downloads/busybox-1.36.1.tar.bz2
tar -xf busybox-1.36.1.tar.bz2
cd busybox-1.36.1

# 配置
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- menuconfig
# Settings → Build Options → [*] Build BusyBox as a static binary

# 编译
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- -j$(nproc)

# 安装到指定目录
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- INSTALL_DIR=/tmp/rootfs install
```

安装后的目录结构：

```
/tmp/rootfs/
├── bin/ → busybox
├── linuxrc → bin/busybox
├── sbin/ → busybox
└── usr/
    ├── bin/ → busybox
    └── sbin/ → busybox
```

**补全目录和文件：**

```bash
cd /tmp/rootfs

# 创建必要目录
mkdir -p dev etc proc sys tmp lib

# 创建设备文件
sudo mknod dev/console c 5 1
sudo mknod dev/null c 1 3

# 创建 etc/inittab（init 配置）
cat > etc/inittab << 'EOF'
::sysinit:/etc/init.d/rcS
::respawn:-/bin/sh
::ctrlaltdel:/sbin/reboot
::shutdown:/bin/umount -a -r
EOF

# 创建启动脚本
mkdir -p etc/init.d
cat > etc/init.d/rcS << 'EOF'
#!/bin/sh
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t tmpfs tmpfs /tmp
echo "Welcome to Embedded Linux!"
EOF
chmod +x etc/init.d/rcS
```

### 8.3 Buildroot 一键构建系统

手动制作根文件系统太繁琐，**Buildroot** 可以一键生成完整的根文件系统。

```bash
# 下载 Buildroot
git clone https://github.com/buildroot/buildroot.git
cd buildroot

# 配置（图形界面）
make menuconfig
# 选择目标架构、工具链、要包含的软件包等

# 编译（第一次可能需要几个小时，需要下载大量源码）
make -j$(nproc)

# 产物在 output/images/ 目录
ls output/images/
# rootfs.tar    ← 根文件系统（可解压到 SD 卡）
# zImage        ← 内核镜像
# *.dtb         ← 设备树
```

**Buildroot 的优势：**

- 自动下载、编译所有软件包
- 自动生成交叉编译工具链
- 自动生成根文件系统（支持 ext4、squashfs、cpio 等格式）
- 支持 2000+ 软件包（Python、Node.js、OpenSSH 等）
- 配置简单，一个 `menuconfig` 搞定

---

## 第九章：Linux 驱动开发基础

### 9.1 什么是 Linux 驱动？

驱动程序是**内核和硬件之间的桥梁**，让应用程序可以通过标准的文件操作（open/read/write/close）来控制硬件。

```
应用程序：open("/dev/led", ...)
    ↓ 系统调用
VFS（虚拟文件系统）
    ↓
LED 驱动程序
    ↓
GPIO 控制器
    ↓
LED 硬件
```

### 9.2 内核模块（Hello World）

内核模块可以**动态加载卸载**，不用重新编译整个内核。

```c
// hello_module.c
#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Your Name");
MODULE_DESCRIPTION("Hello World Module");

static int __init hello_init(void) {
    printk(KERN_INFO "Hello, Kernel Module!\n");
    return 0;    // 0 表示成功
}

static void __exit hello_exit(void) {
    printk(KERN_INFO "Goodbye, Kernel Module!\n");
}

module_init(hello_init);
module_exit(hello_exit);
```

**Makefile：**

```makefile
# 如果是在 PC 上编译（x86）
obj-m := hello_module.o

# 如果是交叉编译（ARM）
# KDIR := /path/to/linux-kernel-source
# ARCH := arm
# CROSS_COMPILE := arm-linux-gnueabihf-

all:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) modules

clean:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) clean
```

**使用：**

```bash
# 编译
make

# 查看生成的模块
ls *.ko
# hello_module.ko

# 加载模块
sudo insmod hello_module.ko

# 查看内核日志
dmesg | tail
# [12345.678] Hello, Kernel Module!

# 查看已加载模块
lsmod | grep hello

# 卸载模块
sudo rmmod hello_module

# 查看内核日志
dmesg | tail
# [12345.678] Hello, Kernel Module!
# [12350.123] Goodbye, Kernel Module!
```

### 9.3 字符设备驱动框架

```c
// led_driver.c
#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>

#define DEVICE_NAME "myled"

static dev_t devno;         //设备号
static struct cdev my_cdev; //字符设备对象
static char kernel_buf[100]; //数据存储地方

// open
static int my_open(struct inode *inode, struct file *filp) {
    printk(KERN_INFO "myled: opened\n"); //存放到环形缓存区
    return 0;
}

// release (close)
static int my_release(struct inode *inode, struct file *filp) {
    printk(KERN_INFO "myled: closed\n");
    return 0;
}

// read
static ssize_t my_read(struct file *filp, char __user *buf,
                        size_t count, loff_t *f_pos) {
    // 从内核拷贝到用户空间
    if (copy_to_user(buf, kernel_buf, count)) {
        return -EFAULT;
    }
    return count;
}

// write
static ssize_t my_write(struct file *filp, const char __user *buf,
                         size_t count, loff_t *f_pos) {
    // 从用户空间拷贝到内核
    if (copy_from_user(kernel_buf, buf, count)) {
        return -EFAULT;
    }
    printk(KERN_INFO "myled: received '%s'\n", kernel_buf);
    return count;
}

// 文件操作结构体，内核和应用层的接口映射表
static const struct file_operations my_fops = {
    .owner   = THIS_MODULE,
    .open    = my_open,
    .release = my_release,
    .read    = my_read,
    .write   = my_write,
};

static int __init my_init(void) {
    // 申请设备号
    alloc_chrdev_region(&devno, 0, 1, DEVICE_NAME);

    // 初始化 cdev
    cdev_init(&my_cdev, &my_fops);
    cdev_add(&my_cdev, devno, 1);

    printk(KERN_INFO "myled: registered with major %d\n", MAJOR(devno));
    return 0;
}

static void __exit my_exit(void) {
    cdev_del(&my_cdev);
    unregister_chrdev_region(devno, 1);
    printk(KERN_INFO "myled: unregistered\n");
}

module_init(my_init);
module_exit(my_exit);
MODULE_LICENSE("GPL");
```

**用户空间测试程序：**

```c
// test_led.c
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

int main() {
    int fd = open("/dev/myled", O_RDWR);
    if (fd < 0) {
        perror("open failed");
        return -1;
    }

    // 写数据
    write(fd, "LED_ON", 6);

    // 读数据
    char buf[100] = {0};
    read(fd, buf, sizeof(buf));
    printf("Read from driver: %s\n", buf);

    close(fd);
    return 0;
}
```

```bash
# 编译模块
make

# 编译测试程序
arm-linux-gnueabihf-gcc test_led.c -o test_led

# 在开发板上操作
sudo insmod led_driver.ko              # 加载驱动
cat /proc/devices | grep myled         # 查看设备号（假设是 234）
sudo mknod /dev/myled c 234 0          # 创建设备节点
sudo ./test_led                        # 运行测试程序
sudo rmmod led_driver                  # 卸载驱动
```

### 9.4 用 udev 自动创建设备节点

手动 `mknod` 太麻烦，udev 会在驱动注册设备时自动创建节点：

```bash
# 确保内核开启了 CONFIG_DEVTMPFS 和 CONFIG_DEVTMPFS_MOUNT
# 这样 /dev 下会自动出现设备节点

# 或者用 mdev（BusyBox 提供的轻量级 udev 替代品）
echo /sbin/mdev > /proc/sys/kernel/hotplug
mdev -s
```

---

## 第十章：常用调试技巧

### 10.1 串口调试

嵌入式开发最常用的调试方式，通过串口连接开发板的调试串口。

```bash
# 安装串口工具
sudo apt install minicom
# 或
sudo apt install picocom

# 使用 minicom
sudo minicom -D /dev/ttyUSB0 -b 115200

# 使用 picocom（更简洁）
sudo picocom -b 115200 /dev/ttyUSB0

# 退出 picocom: Ctrl+A 然后 Ctrl+X
```

### 10.2 printk 日志级别

```c
// 内核中的 8 个日志级别
#define KERN_EMERG    "<0>"    /* 系统崩溃 */
#define KERN_ALERT    "<1>"    /* 必须立即处理 */
#define KERN_CRIT     "<2>"    /* 严重错误 */
#define KERN_ERR      "<3>"    /* 一般错误 */
#define KERN_WARNING  "<4>"    /* 警告 */
#define KERN_NOTICE   "<5>"    /* 正常但重要 */
#define KERN_INFO     "<6>"    /* 信息 */
#define KERN_DEBUG    "<7>"    /* 调试 */

// 使用
printk(KERN_ERR "mydriver: something went wrong!\n");
printk(KERN_INFO "mydriver: device initialized\n");
```

```bash
# 查看内核日志
dmesg
dmesg | grep mydriver
dmesg -w                     # 实时查看（类似 tail -f）
```

### 10.3 /proc 文件系统

/proc 是一个虚拟文件系统，可以用来**读取内核信息**或**向内核传递参数**。

```bash
# 查看 CPU 信息
cat /proc/cpuinfo

# 查看内存信息
cat /proc/meminfo

# 查看内核版本
cat /proc/version

# 查看已加载模块
cat /proc/modules

# 查看中断信息
cat /proc/interrupts

# 查看设备信息
cat /proc/devices
```

**在驱动中创建 /proc 文件：**

```c
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

static int my_proc_show(struct seq_file *m, void *v) {
    seq_printf(m, "Hello from my driver!\n");
    seq_printf(m, "Counter: %d\n", 42);
    return 0;
}

static int my_proc_open(struct inode *inode, struct file *file) {
    return single_open(file, my_proc_show, NULL);
}

static const struct proc_ops my_proc_ops = {
    .proc_open    = my_proc_open,
    .proc_read    = seq_read,
    .proc_lseek   = seq_lseek,
    .proc_release = single_release,
};

// 在 init 中创建
proc_create("mydriver", 0, NULL, &my_proc_ops);

// 在 exit 中删除
remove_proc_entry("mydriver", NULL);
```

用户空间就可以：

```bash
cat /proc/mydriver
# Hello from my driver!
# Counter: 42
```

### 10.4 用 GDB 调试内核（KGDB）

对于复杂的内核 bug，可以用 KGDB 进行源码级调试：

```bash
# 内核配置开启 KGDB
# Kernel hacking → [*] KGDB: kernel debugger

# 启动内核时添加参数
# bootargs 添加: kgdboc=ttyS0,115200 kgdbwait

# 在 PC 上用 GDB 连接
arm-linux-gnueabihf-gdb vmlinux
(gdb) target remote /dev/ttyUSB0
(gdb) break my_driver_init
(gdb) continue
```

---

## 第十一章：嵌入式 Linux 项目实战流程

### 11.1 一个完整的项目流程

```
1. 获取开发板 BSP（Board Support Package）
   └── 厂商提供：U-Boot 源码、内核源码、设备树、工具链

2. 搭建开发环境
   └── 安装 Ubuntu、交叉编译工具链、TFTP/NFS 服务

3. 编译 U-Boot
   └── make xxx_defconfig && make

4. 编译内核和设备树
   └── make xxx_defconfig && make zImage dtbs

5. 制作根文件系统
   └── Buildroot 或手动制作

6. 烧写到开发板
   └── SD 卡 / USB 烧写 / fastboot / 网络烧写

7. 开发驱动和应用
   └── 内核模块 / 用户态程序

8. 调试测试
   └── 串口 / printk / GDB

9. 优化裁剪
   └── 减小内核和根文件系统体积，加快启动速度

10. 打包发布
    └── 制作量产固件
```

### 11.2 常用开发技巧

**NFS 挂载根文件系统（开发阶段推荐）：**

```bash
# PC 上安装 NFS 服务器
sudo apt install nfs-kernel-server
echo "/home/user/rootfs *(rw,sync,no_subtree_check,no_root_squash)" | sudo tee -a /etc/exports
sudo exportfs -a
sudo systemctl restart nfs-kernel-server

# U-Boot 设置 bootargs 使用 NFS
setenv bootargs "console=ttyS0,115200 root=/dev/nfs nfsroot=192.168.1.10:/home/user/rootfs ip=192.168.1.100:::255.255.255.0::eth0:on"
saveenv
```

这样修改 PC 上的文件，开发板上立即生效，不需要反复烧写。

**TFTP 加载内核（开发阶段推荐）：**

```bash
# PC 上安装 TFTP 服务器
sudo apt install tftpd-hpa
sudo cp zImage /srv/tftp/
sudo cp myboard.dtb /srv/tftp/

# U-Boot 中加载
setenv bootcmd "tftp 0x80000000 zImage; tftp 0x83000000 myboard.dtb; bootz 0x80000000 - 0x83000000"
saveenv
```

---

## 第十二章：学习路线建议

### 12.1 推荐学习顺序

```
第一阶段：Linux 基础（1-2 个月）
├── 安装 Ubuntu，熟悉命令行
├── 学习 shell 脚本
├── 学习 gcc、makefile、git
└── 学习 C 语言（如果还不熟练）

第二阶段：嵌入式基础（1-2 个月）
├── 买一块开发板（推荐正点原子 / 野火 / 百问网）
├── 学习交叉编译
├── 学习 U-Boot 基本操作
└── 学习 NFS/TFTP 调试方法

第三阶段：内核和驱动（2-3 个月）
├── 学习内核配置和编译
├── 学习设备树
├── 学习字符设备驱动
├── 学习 GPIO、I2C、SPI 驱动
└── 学习 printk + GDB 调试

第四阶段：系统构建（1 个月）
├── 学习 Buildroot 或 Yocto
├── 学习根文件系统定制
└── 学习系统裁剪和优化

第五阶段：项目实战（持续）
├── 做一个完整项目（智能小车、网络摄像头、智能家居网关等）
├── 学习网络编程
├── 学习 Qt 或其他 UI 框架
└── 深入某个方向（音视频、AI、通信等）
```

### 12.2 推荐资源

**书籍：**
- 《鸟哥的 Linux 私房菜》— Linux 入门首选
- 《Linux 设备驱动程序》（LDD3）— 驱动开发经典
- 《深入理解 Linux 内核》— 内核原理
- 《嵌入式 Linux 应用开发完全手册》— 韦东山

**在线资源：**
- 正点原子 / 野火 / 百问网的开发板教程（视频 + 文档）
- 韦东山嵌入式 Linux 教程
- The Linux Kernel Documentation（kernel.org/doc）
- Buildroot 官方文档（buildroot.org/downloads/manual）

**社区：**
- CSDN / 博客园 — 中文技术文章
- Stack Overflow — 英文问答
- 正点原子 / 野火论坛 — 开发板相关问题

---

## 附录：常见问题 FAQ

### Q1：开发板选哪个？

**新手推荐：**
- 正点原子 IMX6ULL（资料最全，中文教程多）
- 野火 IMX6ULL（教程质量高）
- 树莓派（社区大，适合入门，但不是典型嵌入式 Linux）

### Q2：需要什么硬件？

```
必备：
- 开发板（含电源线、串口线、网线）
- SD 卡（8GB+）
- USB 转串口模块（CH340 / CP2102）
- 网线

可选：
- J-Link 调试器
- USB 摄像头
- 各种传感器模块
```

### Q3：编译内核要多久？

取决于 PC 性能和内核配置：
- 完整编译：10-30 分钟（4 核 CPU）
- 增量编译（只改了几个文件）：几秒到几分钟
- `make -j$(nproc)` 用满所有 CPU 核心

### Q4：内核编译报错怎么办？

```bash
# 清理后重新编译
make clean          # 清理编译产物
make mrproper       # 清理所有生成文件（包括 .config）
make xxx_defconfig  # 重新配置
make -j$(nproc)     # 重新编译

# 如果还是报错，检查：
# 1. 交叉编译工具链是否正确
# 2. 依赖库是否安装（libncurses-dev, bison, flex 等）
# 3. 内核版本和工具链版本是否匹配
```

### Q5：嵌入式 Linux 和单片机开发有什么区别？

| | 单片机（STM32） | 嵌入式 Linux |
|--|----------------|-------------|
| 操作系统 | 无 / FreeRTOS | Linux |
| 内存 | KB 级 | MB~GB 级 |
| 存储 | Flash（KB~MB） | eMMC/SD（GB 级） |
| 开发方式 | 直接操作寄存器 | 内核驱动 + 用户程序 |
| 调试 | J-Link + 断点 | 串口 + printk + GDB |
| 适用场景 | 简单控制、低功耗 | 复杂应用、网络、图形界面 |
| 学习曲线 | 入门容易 | 入门较陡 |
