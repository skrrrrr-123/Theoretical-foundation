# Makefile 完全指南

## 一、什么是 Makefile

Makefile 是一个名为 `make` 的构建工具所使用的配置文件。它定义了一系列规则来指定哪些文件需要先编译，哪些文件需要后编译，哪些文件需要重新编译，甚至于进行更复杂的功能操作。

**核心价值：**

- 自动化编译，只需一个 `make` 命令
- 智能增量编译，只重新编译修改过的文件
- 管理复杂的项目依赖关系

---

## 二、基本规则结构

Makefile 的核心是**规则（Rule）**，一条规则的格式如下：

```makefile
目标: 依赖1 依赖2 ...
	命令1
	命令2
```


**三要素说明：**

| 要素 | 说明 |
|------|------|
| 目标（Target） | 要生成的文件，或要执行的动作名称 |
| 依赖（Prerequisites） | 生成目标所需要的文件或其他目标 |
| 命令（Recipe） | 如何从依赖生成目标的具体 Shell 命令 |

> **注意：** 命令行前面必须是一个 **Tab 字符**，不能用空格替代！

### 最简单的示例

```makefile
hello: hello.c
	gcc -o hello hello.c
```

执行 `make` 时，make 会：
1. 检查 `hello.c` 是否存在
2. 比较 `hello` 和 `hello.c` 的修改时间
3. 如果 `hello.c` 比 `hello` 新，或者 `hello` 不存在，则执行 `gcc -o hello hello.c`

---

## 三、变量

### 3.1 变量定义方式

Makefile 中有多种变量赋值方式，行为各不相同：

```makefile
# 1. 递归展开赋值（Recursive）—— 读取时才展开
CC = gcc

# 2. 简单赋值（Simple）—— 定义时立即展开
CC := gcc

# 3. 条件赋值（Conditional）—— 只在变量未定义时赋值
CC ?= gcc

# 4. 追加赋值（Append）—— 在已有值后面追加
CFLAGS = -Wall
CFLAGS += -O2                                 																	//编译时一些参数
```

**递归展开 vs 简单赋值的区别：**

```makefile
# 递归展开：延迟求值，A 引用 B 的最终值
A = $(B)
B = hello
# 此时 $(A) 的值是 "hello"

# 简单展开：立即求值，A 拿到的是定义时 B 的值
A := $(B)
B = hello
# 此时 $(A) 的值为空（因为定义 A 时 B 还没有值）   //我的理解是递归只有读取到才会执行，但是简单赋值是不管前面有没有定义都会执行
```

### 3.2 自动变量

Makefile 提供了一系列以 `$` 开头的自动变量：

| 变量 | 含义 | 示例 |
|------|------|------|
| `$@` | 当前规则的目标文件名 | `gcc -o $@ $^` |
| `$<` | 第一个依赖文件名 | `gcc -c $<` |
| `$^` | 所有依赖文件（去重） | `gcc -o $@ $^` |
| `$+` | 所有依赖文件（不去重） | 链接时保留重复库 |
| `$?` | 比目标新的依赖文件 | 用于更新检查 |
| `$*` | 目标文件的主干名（去掉后缀） | `%.o: %.c` 中匹配的部分 |

### 3.3 内置变量

```makefile
CC       = gcc          # C 编译器
CXX      = g++          # C++ 编译器
CFLAGS   =              # C 编译选项
CXXFLAGS =              # C++ 编译选项
LDFLAGS  =              # 链接选项
LDLIBS   =              # 链接库
AR       = ar           # 归档工具
RM       = rm -f        # 删除命令
MAKE     = make         # make 本身
```

---

## 四、模式规则（Pattern Rules）

模式规则使用 `%` 作为通配符，可以批量定义同类文件的编译规则：

```makefile
# 将所有 .c 文件编译为 .o 文件
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@
```

**工作原理：** 当 make 需要生成 `main.o` 时，它会匹配 `%.o` → `main.o`，然后 `%` 匹配 `main`，所以依赖变为 `main.c`。

### 多目标模式规则

```makefile
# 一次性定义 .c → .o 和 .cpp → .o 的规则
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@
```

---

## 五、伪目标（Phony Targets）

有些目标并不是要生成文件，而是要执行一组动作，比如 `clean`、`all` 等。需要用 `.PHONY` 声明：

```makefile
.PHONY: all clean install test

all: program

program: main.o utils.o
	gcc -o program main.o utils.o

main.o: main.c
	gcc -c main.c

utils.o: utils.c
	gcc -c utils.c

clean:
	rm -f *.o program

install: program
	cp program /usr/local/bin/

test: program
	./program --test
```

**为什么要声明 `.PHONY`？**

如果目录下恰好有一个叫 `clean` 的文件，make 会认为 `clean` 目标已经是最新的而跳过执行。声明为 `.PHONY` 可以避免这种问题。

---

## 六、函数

Makefile 内置了丰富的函数，用 `$(函数名 参数)` 调用。

### 6.1 字符串处理函数

```makefile
SRC = main.c utils.c network.c

# patsubst: 模式替换
OBJ = $(patsubst %.c, %.o, $(SRC))
# 结果: main.o utils.o network.o      														//将src下的.c文件替换为.o文件

# subst: 简单字符串替换
NEW_SRC = $(subst .c,.cpp,$(SRC))
# 结果: main.cpp utils.cpp network.cpp

# filter: 过滤出匹配的词
C_FILES = $(filter %.c, $(SRC))
# 结果: main.c utils.c network.c

# filter-out: 过滤掉匹配的词
NOT_MAIN = $(filter-out main.c, $(SRC))
# 结果: utils.c network.c

# sort: 排序并去重
SORTED = $(sort network.c main.c utils.c main.c)
# 结果: main.c network.c utils.c

# word: 取第 n 个单词
FIRST = $(word 1, $(SRC))
# 结果: main.c
```

### 6.2 文件名函数

```makefile
FILE = /home/user/project/main.c

# notdir: 取文件名（去掉目录部分）
NAME = $(notdir $(FILE))
# 结果: main.c

# dir: 取目录部分
DIR = $(dir $(FILE))
# 结果: /home/user/project/

# basename: 取去掉后缀的部分
BASE = $(basename $(FILE))
# 结果: /home/user/project/main

# suffix: 取后缀
EXT = $(suffix $(FILE))
# 结果: .c

# addsuffix: 给每个词加后缀
OBJ = $(addsuffix .o, main utils network)
# 结果: main.o utils.o network.o

# addprefix: 给每个词加前缀
SRC = $(addprefix src/, main.c utils.c)
# 结果: src/main.c src/utils.c
```

### 6.3 其他常用函数

```makefile
# wildcard: 获取匹配通配符的文件列表
SRC = $(wildcard src/*.c)                                                                              //获取src下的所有.c文件

# shell: 执行 Shell 命令
FILES = $(shell ls *.c)
GIT_HASH = $(shell git rev-parse --short HEAD)

# foreach: 循环处理
DIRS = src lib test
SOURCES = $(foreach dir,$(DIRS),$(wildcard $(dir)/*.c))

# if: 条件判断
DEBUG ?= 0
CFLAGS = $(if $(filter 1,$(DEBUG)),-g -O0,-O2)

# call: 调用自定义函数
# 注意：自定义函数用 define 定义，用 call 调用
```

---

## 七、条件判断

```makefile
# ifeq / ifneq —— 比较字符串是否相等
ifeq ($(CC), gcc)
	CFLAGS += -Wall
else
	CFLAGS += -w
endif

# ifdef / ifndef —— 判断变量是否已定义
ifdef DEBUG
	CFLAGS += -g -DDEBUG
	OPT = -O0
else
	OPT = -O2
endif

# 实际应用：根据平台选择编译选项
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S), Linux)
	LDFLAGS += -lpthread
endif
ifeq ($(UNAME_S), Darwin)
	LDFLAGS += -framework CoreFoundation
endif
```

---

## 八、完整项目示例

### 8.1 基础版 Makefile

假设项目结构如下：

```
project/
├── src/
│   ├── main.c
│   ├── player.c
│   └── game.c
├── include/
│   ├── player.h
│   └── game.h
├── obj/
└── Makefile
```

**Makefile 内容：**

```makefile
# ==================== 编译器配置 ====================
CC      := gcc
CFLAGS  := -Wall -Wextra -Iinclude
LDFLAGS :=
LDLIBS  :=

# ==================== 目录定义 ====================
SRC_DIR := src
OBJ_DIR := obj
BIN_DIR := bin
INC_DIR := include

# ==================== 文件收集 ====================
SRC     := $(wildcard $(SRC_DIR)/*.c)
OBJ     := $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SRC))
TARGET  := $(BIN_DIR)/game

# ==================== 默认目标 ====================
.PHONY: all clean run

all: $(TARGET)

# ==================== 链接 ====================
$(TARGET): $(OBJ) | $(BIN_DIR)
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

# ==================== 编译 ====================
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# ==================== 创建目录 ====================
$(OBJ_DIR) $(BIN_DIR):
	mkdir -p $@

# ==================== 辅助目标 ====================
run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(OBJ_DIR) $(BIN_DIR)
```

**要点解析：**
- `$(wildcard src/*.c)` 自动收集所有 `.c` 文件
- `$(patsubst ...)` 将 `.c` 路径转换为 `.o` 路径
- `| $(OBJ_DIR)` 是**秩序依赖（Order-only prerequisite）**，只保证目录存在，不因目录时间戳变化而重新编译
- `-Iinclude` 告诉编译器去 `include` 目录找头文件

### 8.2 进阶版：支持调试/发布模式

```makefile
CC       := gcc
CXX      := g++
CFLAGS   := -Wall -Wextra -Iinclude
CXXFLAGS := -Wall -Wextra -Iinclude -std=c++17
LDFLAGS  :=

# ==================== 构建模式 ====================
# 用法: make MODE=debug 或 make MODE=release
MODE ?= release

ifeq ($(MODE), debug)
	CFLAGS   += -g -O0 -DDEBUG
	CXXFLAGS += -g -O0 -DDEBUG
	BUILD_DIR := build/debug
else
	CFLAGS   += -O2 -DNDEBUG
	CXXFLAGS += -O2 -DNDEBUG
	BUILD_DIR := build/release
endif

# ==================== 源文件 ====================
C_SRC   := $(wildcard src/*.c)
CPP_SRC := $(wildcard src/*.cpp)
C_OBJ   := $(patsubst src/%.c,   $(BUILD_DIR)/%.o, $(C_SRC))
CPP_OBJ := $(patsubst src/%.cpp, $(BUILD_DIR)/%.o, $(CPP_SRC))
ALL_OBJ := $(C_OBJ) $(CPP_OBJ)
TARGET  := $(BUILD_DIR)/app

# ==================== 目标 ====================
.PHONY: all clean debug release run

all: $(TARGET)

debug:
	$(MAKE) MODE=debug

release:
	$(MAKE) MODE=release

$(TARGET): $(ALL_OBJ)
	$(CXX) $(LDFLAGS) $^ -o $@

$(BUILD_DIR)/%.o: src/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: src/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf build
```

**用法：**
```bash
make                    # 默认 release 模式
make MODE=debug         # 调试模式
make debug              # 同上
make release            # release 模式
make clean              # 清理
make run                # 编译并运行
```

### 8.3 生成依赖文件（自动头文件依赖）

当头文件修改时，依赖它的 `.c` 文件也需要重新编译。GCC 的 `-MMD` 选项可以自动生成依赖关系：

```makefile
CC      := gcc
CFLAGS  := -Wall -Iinclude -MMD -MP
SRC     := $(wildcard src/*.c)
OBJ     := $(patsubst src/%.c, build/%.o, $(SRC))
DEP     := $(OBJ:.o=.d)       # build/main.d build/utils.d ...
TARGET  := build/app

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $^ -o $@

build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -c $< -o $@

build:
	mkdir -p $@

clean:
	rm -rf build

# 包含所有依赖文件（第一次编译时可能不存在，用 - 忽略）
-include $(DEP)
```

**原理：**
- `-MMD`：自动生成 `.d` 依赖文件（格式类似 Makefile 规则）
- `-MP`：为每个头文件生成伪目标，防止删除头文件后报错
- `.d` 文件内容示例：`main.o: src/main.c include/utils.h include/config.h`
- `-include`：文件不存在时不报错

---

## 九、常用技巧

### 9.1 显示详细编译信息 vs 静默模式

```makefile
# 默认静默输出
Q = @

all: main.o
	$(Q)echo "Linking..."
	$(Q)gcc -o app main.o

%.o: %.c
	$(Q)echo "Compiling $<"
	$(Q)gcc -c $< -o $@

# 用 make V=1 显示完整命令
ifdef V
	Q :=
endif
```

### 9.2 并行编译

```bash
make -j4          # 4 个并行任务
make -j$(nproc)   # 使用所有 CPU 核心
```

### 9.3 打印调试信息

```makefile
# 打印变量值（调试用）
print-%:
	@echo $* = $($*)

# 用法: make print-SRC  → 输出: SRC = src/main.c src/utils.c
```

### 9.4 定义多行命令（define）

```makefile
define compile_c
	@echo "[CC] $(notdir $<)"
	@$(CC) $(CFLAGS) -c $< -o $@
endef

build/%.o: src/%.c
	$(compile_c)
```

### 9.5 使用 Shell 循环

```makefile
.PHONY: dirs

dirs:
	@for d in src lib test; do \
		echo "Creating $$d..."; \
		mkdir -p $$d; \
	done
```

> **注意：** Shell 中引用变量要用 `$$`（Make 会先把 `$$` 变成 `$`，再传给 Shell）。

---

## 十、常见问题与注意事项

### 10.1 Tab vs 空格

**这是新手最常犯的错误。** Makefile 中命令行前面必须是 Tab，不能用空格。

```makefile
# 正确 ✅
target:
	gcc -o app main.c     # ← 这里是 Tab

# 错误 ❌
target:
    gcc -o app main.c     # ← 这里是 4 个空格，make 会报错
```

### 10.2 命令在独立的 Shell 中执行

Makefile 中每一行命令都在一个**独立的 Shell 进程**中执行：

```makefile
# 错误写法：cd 不会影响下一行
wrong:
	cd subdir
	make                  # 这里不在 subdir 目录中！

# 正确写法：用分号或 && 连接
right:
	cd subdir && make

# 或者用反斜杠续行
right2:
	cd subdir; \
	make
```

### 10.3 变量中的特殊字符

```makefile
# 美元符号
DOLLAR = $$

# 路径中的空格要用引号
PATH_WITH_SPACE = "/path/with space/file"
```

### 10.4 清除隐式规则

```makefile
# 取消所有隐式规则（调试时有用）
MAKEFLAGS += --no-builtin-rules

# 取消所有隐式变量
MAKEFLAGS += --no-builtin-variables
```

---

## 十一、常用 make 命令选项

```bash
make                 # 执行默认目标（通常是第一个目标）
make target          # 执行指定目标
make -n              # 只打印命令，不执行（dry-run）
make -j4             # 4 路并行编译
make -C subdir       # 进入 subdir 目录执行 Makefile
make -f my.mk        # 使用指定的 Makefile 文件
make -s              # 静默模式，不显示命令
make -B              # 强制重新编译所有目标
make -d              # 打印调试信息
make -k              # 出错后继续执行其他目标
make V=1             # 显示完整命令（自定义变量）
make clean           # 清理构建产物
make -p | head -50   # 打印所有规则和变量（调试用）
```

---

## 十二、参考速查表

```
┌─────────────────────────────────────────────────────┐
│                 Makefile 速查表                       │
├──────────────┬──────────────────────────────────────┤
│ 变量赋值      │ = 递归展开   := 简单展开              │
│              │ ?= 条件赋值  += 追加                  │
├──────────────┼──────────────────────────────────────┤
│ 自动变量      │ $@ 目标  $< 第一个依赖  $^ 所有依赖   │
├──────────────┼──────────────────────────────────────┤
│ 通配符        │ % 模式匹配  * Shell通配符             │
├──────────────┼──────────────────────────────────────┤
│ 常用函数      │ wildcard patsubst filter subst       │
│              │ notdir dir suffix shell foreach       │
├──────────────┼──────────────────────────────────────┤
│ 条件判断      │ ifeq ifneq ifdef ifndef              │
├──────────────┼──────────────────────────────────────┤
│ 伪目标        │ .PHONY: all clean install test       │
├──────────────┼──────────────────────────────────────┤
│ 常用选项      │ -j 并行  -n 模拟  -C 目录  -f 文件   │
└──────────────┴──────────────────────────────────────┘
```


---

# 补充：嵌入式 Linux 项目常用 Makefile 写法

## 十三、交叉编译 Makefile 模板

嵌入式 Linux 用户态程序通常需要支持主机编译和交叉编译。核心是把工具链前缀抽成变量。

```makefile
CROSS_COMPILE ?= aarch64-linux-gnu-   																		 #64位arm交叉编译前缀

CC      := $(CROSS_COMPILE)gcc                    															 #gcc编译前缀
AR      := $(CROSS_COMPILE)ar   																		 #静态库，打包文件
STRIP   := $(CROSS_COMPILE)strip   								#符号剥离工具，去除可执行文件中的调试符号和符号表，减小体积。嵌入式部署时常用。
 
TARGET  := sensor_app
SRC     := main.c sensor.c protocol.c
OBJ     := $(SRC:.c=.o) 																		#src目录下的.c文件转为.o文件

CFLAGS  := -Wall -Wextra -O2 -Iinclude 															#编译时的参数，警告优化等，头文件
LDFLAGS :=         																					#链接器参数，此处为空
LDLIBS  := -lpthread 																						 #线程库

.PHONY: all clean strip																					 #伪声明，不会跳过all

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@  																			 #链接

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@  																					#编译

strip: $(TARGET)
	$(STRIP) $(TARGET)

clean:
	rm -f $(OBJ) $(TARGET)  																					#清除编译产物
```

使用：

```bash
make                              # 使用默认 aarch64 工具链
make CROSS_COMPILE=arm-linux-gnueabihf-
make CROSS_COMPILE=               # 使用本机 gcc
```

## 十四、支持 sysroot

如果目标板依赖自己的根文件系统头文件和库，可以把 `SYSROOT` 做成可配置变量。

```makefile
CROSS_COMPILE ?= aarch64-linux-gnu-     #使用sysroot解决的就是，交叉编译中主机和目标板的不一致问题，将目标板的根文件系统头文件和库放到指定位置
SYSROOT ?= /opt/board/sysroot

CC := $(CROSS_COMPILE)gcc

CFLAGS  := --sysroot=$(SYSROOT) -Wall -O2 -Iinclude
LDFLAGS := --sysroot=$(SYSROOT)
LDLIBS  := -lpthread
```

使用：

```bash
make SYSROOT=/home/user/rootfs
```

如果工具链已经内置 sysroot，可以不显式传 `--sysroot`。

## 十五、Debug/Release 模式

嵌入式开发中经常需要调试版和发布版：

```makefile
MODE ?= release

CFLAGS_COMMON := -Wall -Wextra -Iinclude

ifeq ($(MODE),debug)
	CFLAGS := $(CFLAGS_COMMON) -g -O0 -DDEBUG
	BUILD_DIR := build/debug
else
	CFLAGS := $(CFLAGS_COMMON) -Os -DNDEBUG
	BUILD_DIR := build/release
endif

SRC := $(wildcard src/*.c)
OBJ := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(SRC))
TARGET := $(BUILD_DIR)/app

.PHONY: all clean debug release

all: $(TARGET)

debug:
	$(MAKE) MODE=debug

release:
	$(MAKE) MODE=release

$(TARGET): $(OBJ)
	$(CC) $^ $(LDLIBS) -o $@

$(BUILD_DIR)/%.o: src/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR):
	mkdir -p $@

-include $(OBJ:.o=.d)

clean:
	rm -rf build
```

## 十六、安装到 RootFS

交叉编译完成后，常常要把程序安装到目标根文件系统目录。

```makefile
DESTDIR ?= /opt/board/rootfs
PREFIX  ?= /usr

.PHONY: install uninstall

install: $(TARGET)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 0755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(notdir $(TARGET))
```

使用：

```bash
make install DESTDIR=/nfs/rootfs
```

`DESTDIR` 表示实际安装根目录，`PREFIX` 表示目标系统中的安装前缀。

## 十七、TFTP/NFS 开发目标

开发板常用 TFTP 下载内核、设备树或应用，NFS 挂载 RootFS。Makefile 可以加辅助目标。

```makefile
TFTP_DIR ?= /var/lib/tftpboot
NFS_DIR  ?= /nfs/rootfs

.PHONY: deploy-tftp deploy-nfs

deploy-tftp: $(TARGET)
	cp $(TARGET) $(TFTP_DIR)/

deploy-nfs: $(TARGET)
	install -d $(NFS_DIR)/usr/bin
	install -m 0755 $(TARGET) $(NFS_DIR)/usr/bin/
```

这类目标只是复制文件，不负责配置开发板启动参数。

## 十八、内核模块 Makefile

Linux 驱动通常通过内核构建系统编译，而不是自己直接调用 `gcc`。

目录结构：

```text
driver/
├── hello_drv.c
└── Makefile
```

Makefile：

```makefile
KDIR ?= /lib/modules/$(shell uname -r)/build
PWD  := $(shell pwd)

obj-m += hello_drv.o

.PHONY: all clean

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean
```

交叉编译 ARM64 内核模块：

```bash
make KDIR=/path/to/linux-kernel \
     ARCH=arm64 \
     CROSS_COMPILE=aarch64-linux-gnu-
```

要点：

- `KDIR` 必须指向已经配置并编译过的内核源码目录。
- 模块使用的内核版本要和开发板运行的内核一致。
- 编译出的 `.ko` 拷到板子后用 `insmod` 加载，用 `dmesg` 看日志。

## 十九、U-Boot 和内核构建常见变量

U-Boot 和 Linux Kernel 都大量使用 Makefile 变量：

```bash
# U-Boot
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- board_defconfig
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- -j$(nproc)

# Linux Kernel
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- defconfig
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- menuconfig
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- Image dtbs modules -j$(nproc)
```

常见变量：

| 变量 | 说明 |
|------|------|
| `ARCH` | 目标架构，如 `arm`、`arm64`、`riscv` |
| `CROSS_COMPILE` | 工具链前缀 |
| `O` | 输出目录，做 out-of-tree build |
| `M` | 外部内核模块目录 |

示例：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- O=out defconfig
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- O=out -j$(nproc)
```

使用 `O=out` 可以保持源码目录干净。

## 二十、Makefile 排错建议

| 问题 | 排查方式 |
|------|----------|
| 不知道实际执行了什么命令 | `make V=1` 或去掉命令前面的 `@` |
| 变量值不对 | 加 `print-%` 目标打印 |
| 文件改了但没有重编 | 检查 `.d` 依赖文件是否生成 |
| 交叉编译器没找到 | `which $(CROSS_COMPILE)gcc` |
| 链接库找不到 | 检查 `SYSROOT`、`LDFLAGS`、`LDLIBS` |
| 内核模块 vermagic 不匹配 | `modinfo xxx.ko` 和 `uname -r` 对比 |
