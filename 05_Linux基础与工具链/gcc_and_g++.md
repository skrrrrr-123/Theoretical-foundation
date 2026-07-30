# GCC 与 G++ 完全指南

## 一、GCC 简介

GCC（GNU Compiler Collection）是 GNU 项目推出的编译器套件，支持 C、C++、Objective-C、Fortran、Ada、Go 等多种语言。

| 命令 | 默认语言 | 说明 |
|------|---------|------|
| `gcc` | C | GNU C Compiler |
| `g++` | C++ | GNU C++ Compiler |
| `cpp` | C 预处理 | C Preprocessor |
| `gfortran` | Fortran | Fortran 编译器 |

> `gcc` 和 `g++` 本质上都是 GCC 套件的前端驱动程序，底层共享同一套编译引擎。

---

## 二、编译流程（四阶段）

源代码到可执行文件经历四个阶段，每个阶段都可以单独执行：

```

源文件 (.c/.cpp)
    │
    ▼  ① 预处理（Preprocessing）
预处理后源文件 (.i)
    │
    ▼  ② 编译（Compilation）
汇编文件 (.s)
    │
    ▼  ③ 汇编（Assembly）
目标文件 (.o)
    │
    ▼  ④ 链接（Linking）
可执行文件 (a.out / 自定义名)
```

### 2.1 预处理（Preprocessing）

处理所有 `#` 开头的指令：展开宏、处理头文件包含、条件编译等。

```bash
# 只执行预处理，-E 表示在预处理后停止
gcc -E main.c -o main.i

# 查看预处理结果（宏展开、头文件展开后的纯 C 代码）
gcc -E main.c
```

**示例：**

```c
// main.c
#include <stdio.h>
#define PI 3.14159
#define SQUARE(x) ((x) * (x))

int main() {
    printf("Area = %f\n", PI * SQUARE(5));
    return 0;
}
```

```bash
gcc -E main.c -o main.i
# main.i 中，#include 被替换为 stdio.h 的完整内容
# PI 被替换为 3.14159
# SQUARE(5) 被替换为 ((5) * (5))
```

### 2.2 编译（Compilation）

将预处理后的 C/C++ 代码翻译为汇编代码。

```bash
# -S 表示编译到汇编阶段停止
gcc -S main.i -o main.s

# 直接从源文件开始
gcc -S main.c -o main.s
```

**查看生成的汇编代码：**

```bash
gcc -S -masm=intel main.c -o main.s   # Intel 语法（更易读）
gcc -S main.c -o main.s                # AT&T 语法（默认）
```

### 2.3 汇编（Assembly）

将汇编代码翻译为目标文件（机器码的中间格式）。

```bash
# -c 表示编译到目标文件停止，不链接
gcc -c main.s -o main.o

# 常用：从源文件直接生成 .o
gcc -c main.c -o main.o
```

### 2.4 链接（Linking）

将一个或多个目标文件与库合并，生成可执行文件。

```bash
# 链接多个目标文件
gcc main.o utils.o -o app   																	//将两个生成好的.o文件，合并为app

# 链接时指定库
gcc main.o -lm -lpthread -o app  			//如果main中使用了某些语法，比如这句的数学公式或者是线程函数，就加上了-l+库（m数学库，pthread线程库）
```

### 2.5 一步到位编译

```bash
# 直接从源文件生成可执行文件（内部自动走完四个阶段）
gcc main.c -o main
```

---

## 三、gcc 与 g++ 的区别

### 3.1 默认语言不同

```bash
# gcc 默认当作 C 语言编译
gcc main.c -o main          # OK
gcc main.cpp -o main        # 可以编译，但不自动链接 C++ 标准库！

# g++ 默认当作 C++ 编译
g++ main.cpp -o main        # OK，自动链接 libstdc++
g++ main.c -o main          # OK，但会把 .c 当 C++ 编译  //互相兼容
```

### 3.2 链接库的差异

这是最重要的实际区别：

```bash
# 用 gcc 编译 C++ 文件时，需要手动指定 C++ 标准库
gcc main.cpp -lstdc++ -o main     																//这里可以看出一般链接库，-l+库名   

# 用 g++ 则自动链接
g++ main.cpp -o main
```

**验证方法：**

```bash
# 查看 gcc 编译 C++ 时的默认链接选项
gcc -v main.cpp -o main 2>&1 | grep collect

# 查看 g++ 编译时的默认链接选项
g++ -v main.cpp -o main 2>&1 | grep collect
# g++ 输出中会包含 -lstdc++ -lgcc_s 等
```

### 3.3 `__cplusplus` 宏

```bash
# gcc 编译 .c 文件时，__cplusplus 未定义
gcc -dM -E main.c | grep cplusplus
# （无输出）

# g++ 或 gcc 编译 .cpp 文件时，__cplusplus 被定义
g++ -dM -E main.cpp | grep cplusplus
# #define __cplusplus 201703L
```

### 3.4 使用建议

| 场景 | 推荐 |
|------|------|
| 纯 C 项目 | `gcc` |
| 纯 C++ 项目 | `g++` |
| C 和 C++ 混合项目 | `.c` 用 `gcc`，`.cpp` 用 `g++`，链接时用 `g++` |

```makefile
# 混合项目的 Makefile 写法  假如是main
CC  := gcc 
CXX := g++      //这个是定义变量的意思，：=赋值操作

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@  								// 目标：依赖   然后执行程序   其实就是gcc $(CFLAGS) -c main.c -o main.o

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@  												//一样的，不过执行的是c++文件的编译  -c为只编译不链接

# 链接用 g++（确保 C++ 标准库被链接）
app: $(OBJ)   //$(OBJ) 是所有.o文件
	$(CXX) $(LDFLAGS) $^ -o $@ 															//相当于是 g++ $(LDFLAGS) all.o -o app
```

---

## 四、常用编译选项

### 4.1 警告选项

```bash
# 基本警告
gcc -Wall main.c -o main         # 开启大部分常见警告

# 所有标准警告 + 额外警告
gcc -Wall -Wextra main.c -o main

# 将警告视为错误（编译失败）
gcc -Wall -Werror main.c -o main

# 具体警告控制
gcc -Wshadow main.c              # 变量遮蔽警告
gcc -Wformat=2 main.c            # printf/scanf 格式检查
gcc -Wunused main.c              # 未使用变量/函数
gcc -Wpedantic main.c            # 严格遵循标准
gcc -Wconversion main.c          # 隐式类型转换警告

# 关闭特定警告
gcc -Wall -Wno-unused main.c     # 开启所有警告，但忽略未使用警告
```

**推荐组合（日常开发）：**

```bash
gcc -Wall -Wextra -Wpedantic -g main.c -o main    																//-g是用于调试的选项
```

### 4.2 优化选项

```bash
# 无优化（默认，便于调试）
gcc -O0 main.c -o main

# 基本优化
gcc -O1 main.c -o main

# 推荐优化级别（大多数场景）
gcc -O2 main.c -o main

# 最大优化（可能增大代码体积）
gcc -O3 main.c -o main

# 优化体积（嵌入式常用）
gcc -Os main.c -o main

# 仅优化体积（比 Os 更激进）
gcc -Oz main.c -o main

# 快速编译（不优化，不调试）
gcc -Ofast main.c -o main        # 包含 -O3 + 非标准优化
```

**优化效果示例：**

```c
// test.c
#include <stdio.h>

int sum(int n) {
    int s = 0;
    for (int i = 0; i < n; i++) {
        s += i;
    }
    return s;
}

int main() {
    printf("%d\n", sum(100));
    return 0;
}
```

```bash
gcc -O0 -S test.c -o test_O0.s    # 未优化汇编，循环逐次执行
gcc -O2 -S test.c -o test_O2.s    # 编译器可能直接计算出结果 4950
```

### 4.3 调试选项

```bash
# 生成调试信息（配合 gdb 使用）
gcc -g main.c -o main             # 默认调试级别
gcc -g1 main.c -o main            # 最少调试信息
gcc -g2 main.c -o main            # 默认级别
gcc -g3 main.c -o main            # 最多调试信息（含宏）

# 调试 + 无优化（最佳调试体验）
gcc -g -O0 main.c -o main

# 生成 profiling 数据
gcc -pg main.c -o main            # 配合 gprof 使用
./main
gprof main gmon.out > analysis.txt
```

### 4.4 预处理与宏定义

```bash
# 定义宏
gcc -DDEBUG main.c                # 等同于 #define DEBUG       //-D定义宏  一般用于调试，ifdef  ...
gcc -DVERSION=2 main.c            # 等同于 #define VERSION 2    
gcc -DNAME=\"hello\" main.c       # 等同于 #define NAME "hello"

# 取消宏定义
gcc -UNDEBUG main.c               # 等同于 #undef NDEBUG      //-U 取消宏定义

# 仅预处理，查看宏展开
gcc -E -DDEBUG main.c

# 查看预定义宏
gcc -dM -E - < /dev/null          # 列出所有预定义宏
gcc -dM -E -x c /dev/null         # 同上（C 语言）
gcc -dM -E -x c++ /dev/null       # C++ 预定义宏
```

### 4.5 头文件与库搜索路径

```bash
# 添加头文件搜索目录
gcc -I./include main.c            # 在 ./include 中查找头文件
gcc -I/usr/local/include main.c   # 指定系统级头文件路径

# 添加库文件搜索目录
gcc main.o -L./lib -lmylib        # 在 ./lib 中查找 libmylib.so 或 libmylib.a

# 指定运行时库搜索路径（Linux）
gcc main.o -L./lib -Wl,-rpath,./lib -lmylib
```

### 4.6 标准指定

```bash
# C 语言标准
gcc -std=c99 main.c               # 使用 C99 标准
gcc -std=c11 main.c               # 使用 C11 标准
gcc -std=c17 main.c               # 使用 C17 标准
gcc -std=c23 main.c               # 使用 C23 标准（较新）
gcc -std=gnu11 main.c             # C11 + GNU 扩展

# C++ 标准
g++ -std=c++11 main.cpp           # C++11
g++ -std=c++14 main.cpp           # C++14
g++ -std=c++17 main.cpp           # C++17
g++ -std=c++20 main.cpp           # C++20
g++ -std=c++23 main.cpp           # C++23（较新）
g++ -std=gnu++17 main.cpp         # C++17 + GNU 扩展
```

### 4.7 生成依赖文件

```bash
# 自动生成 Makefile 格式的依赖关系
gcc -M main.c                     # 依赖（含系统头文件）
gcc -MM main.c                    # 依赖（仅用户头文件）
gcc -MMD -MP -c main.c            # 生成 .d 文件，配合 Makefile 使用
```

---

## 五、链接详解

### 5.1 静态链接与动态链接

```bash
# 默认：优先使用动态库
gcc main.c -o main

# 强制静态链接
gcc -static main.c -o main

# 指定链接某个静态库
gcc main.c -Wl,-Bstatic -lmylib -Wl,-Bdynamic -o main
```

**静态库 vs 动态库：**

| 特性 | 静态库 (.a) | 动态库 (.so) |
|------|------------|-------------|
| 链接时机 | 编译时 | 运行时 |
| 文件大小 | 较大（库代码嵌入） | 较小 |
| 部署 | 无需额外文件 | 需要 .so 文件 |
| 更新 | 需重新编译 | 替换 .so 即可 |
| 命名 | `libxxx.a` | `libxxx.so` |

### 5.2 创建和使用静态库

```bash
# 1. 编译为目标文件
gcc -c utils.c -o utils.o
gcc -c math_helper.c -o math_helper.o

# 2. 打包为静态库
ar rcs libmylib.a utils.o math_helper.o   														//lib开头，.a结尾，生成的静态库文件名

# 3. 查看静态库内容
ar t libmylib.a              # 列出 .o 文件  t参数为列出内容
nm libmylib.a                # 查看符号表

# 4. 使用静态库
gcc main.c -L. -lmylib -o main    																			//-L. 在当前目录下搜索
```

**Makefile 示例：**

```makefile
CC      := gcc
AR      := ar   																							//打包静态库
CFLAGS  := -Wall -Iinclude  																		//开启警告+去include找头文件

SRC     := $(wildcard src/*.c)   																			//src下的所有.c文件
OBJ     := $(SRC:.c=.o)  																			//将src下的.c文件替换为.o文件
LIB     := libmylib.a  																						//自己的静态库

.PHONY: all clean            																			//主要是防止执行时被跳过

all: $(LIB) 

$(LIB): $(OBJ)
	$(AR) rcs $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@                                                                             // $<是第一个依赖 $^所有依赖

clean:
	rm -f $(OBJ) $(LIB)                                                                                         //删除所有编译产物
```

### 5.3 创建和使用动态库

```bash
# 1. 编译为位置无关代码（PIC）
gcc -fPIC -c utils.c -o utils.o
gcc -fPIC -c math_helper.c -o math_helper.o

# 2. 生成动态库
gcc -shared utils.o math_helper.o -o libmylib.so

# 3. 一步到位
gcc -fPIC -shared src/*.c -o libmylib.so

# 4. 使用动态库
gcc main.c -L. -lmylib -o main

# 5. 运行时需要能找到 .so 文件
export LD_LIBRARY_PATH=.:$LD_LIBRARY_PATH
./main

# 或者在编译时嵌入 rpath
gcc main.c -L. -Wl,-rpath,'$ORIGIN' -lmylib -o main
```

### 5.4 查看可执行文件依赖

```bash
# 查看依赖的动态库
ldd main

# 输出示例：
# linux-vdso.so.1 (0x00007ffd...)
# libmylib.so => ./libmylib.so (0x00007f...)
# libc.so.6 => /lib/x86_64-linux-gnu/libc.so.6 (0x00007f...)
# /lib64/ld-linux-x86-64.so.2 (0x00007f...)

# 查看符号
nm -D libmylib.so              # 动态库导出符号
nm main                        # 可执行文件符号表
objdump -t main                # 更详细的符号信息
```

---

## 六、多文件项目编译

### 6.1 简单项目

```
project/
├── main.c
├── player.c
├── player.h
└── Makefile
```

```c
// player.h
#ifndef PLAYER_H
#define PLAYER_H

typedef struct {
    char name[32];
    int health;
    int score;
} Player;

void player_init(Player *p, const char *name);
void player_print(const Player *p);

#endif
```

```c
// player.c
#include <stdio.h>
#include <string.h>
#include "player.h"

void player_init(Player *p, const char *name) {
    strncpy(p->name, name, sizeof(p->name) - 1);
    p->health = 100;
    p->score = 0;
}

void player_print(const Player *p) {
    printf("[%s] HP: %d, Score: %d\n", p->name, p->health, p->score);
}
```

```c
// main.c
#include "player.h"

int main() {
    Player hero;
    player_init(&hero, "Warrior");
    player_print(&hero);
    return 0;
}
```

```bash
# 方式一：一步编译
gcc main.c player.c -o game

# 方式二：分别编译再链接（推荐，增量编译更快）
gcc -c main.c -o main.o
gcc -c player.c -o player.o
gcc main.o player.o -o game

# 方式三：使用 Makefile（见上文 Makefile 指南）
make                                                                     //我的理解是makefile其实就是整合的编译命令，用来一条命令执行很多编译命令
```

### 6.2 中型项目结构

```
project/
├── include/          # 头文件
│   ├── engine.h
│   ├── player.h
│   └── utils.h
├── src/              # 源文件
│   ├── main.c
│   ├── engine.c
│   ├── player.c
│   └── utils.c
├── lib/              # 第三方库
│   ├── libSDL2.a
│   └── libSDL2.so
├── build/            # 编译输出
├── Makefile
└── README.md
```

**Makefile：**

```makefile
CC      := gcc
CFLAGS  := -Wall -Wextra -Iinclude -g -O2                                                    //警告+额外警告+include目录下查找头文件+调试+优化
LDFLAGS := -Llib                                                                             //链接时去lib目录下（查找）库文件
LDLIBS  := -lSDL2 -lm -lpthread                                                              //链接这三个库文件

SRC_DIR := src                            																  //源文件目录
OBJ_DIR := build/obj 																					//.o文件输出目录
BIN_DIR := build/bin 																					//可执行文件输出目录

SRC     := $(wildcard $(SRC_DIR)/*.c)   												 //收集src下的所有.c文件
OBJ     := $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SRC)) 						 //意思就是将src.c文件编译后放到build/obj下变成.o文件
TARGET  := $(BIN_DIR)/game  															//最终执行文件的名字和路径

.PHONY: all clean run  																	//伪目标生命，防止冲突

all: $(TARGET)  																		//最终文件目录声明吧，all

$(TARGET): $(OBJ) | $(BIN_DIR)  												//|后面的是秩序依赖，就是说这个BIN_DIR 是需要存在的
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@  

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)   
	$(CC) $(CFLAGS) -c $< -o $@  														//只执行匹配的目标文件

$(OBJ_DIR) $(BIN_DIR): 
	mkdir -p $@   																//闯进目录，如果已存在也不报错，不存在则创造

run: $(TARGET)
	./$(TARGET)  																		//执行最终的可执行文件bin

clean:
	rm -rf build
```

---

## 七、交叉编译

在 x86 机器上编译出能在 ARM 等其他架构上运行的程序：

```bash
# 安装交叉编译工具链
sudo apt install gcc-aarch64-linux-gnu    # ARM64
sudo apt install gcc-arm-linux-gnueabihf  # ARM32

# 使用交叉编译器
aarch64-linux-gnu-gcc main.c -o main_arm64
arm-linux-gnueabihf-gcc main.c -o main_arm32                                      //我的理解是交叉编译工具链就是代替了简单的gcc以及g++命令

# 查看生成文件的架构
file main_arm64
# main_arm64: ELF 64-bit LSB executable, ARM aarch64...

# 在 Makefile 中使用
CROSS_COMPILE ?= aarch64-linux-gnu-   //条件赋值，如果CROSS_COMPILE没有被定义过就赋值
CC := $(CROSS_COMPILE)gcc   //字符串的拼接，本质上就是aarch64-linux-gnu-gcc  下面同理
AR := $(CROSS_COMPILE)ar
```

---

## 八、常用诊断与调试工具

### 8.1 预处理器诊断

```bash
# 查看头文件搜索路径
gcc -v -xc /dev/null -E 2>&1 | grep "search starts"

# 查看特定头文件在哪里找到
gcc -H main.c 2>&1 | grep stdio.h

# 列出所有包含的头文件
gcc -M main.c
```

### 8.2 汇编输出分析

```bash
# 生成带注释的汇编（Intel 语法）
gcc -g -O2 -masm=intel -fverbose-asm -S main.c -o main.s

# 生成带源码对应的汇编
gcc -g -O2 -c main.c -o main.o
objdump -S main.o                  # 源码和汇编交错显示
```

### 8.3 代码检查

```bash
# 使用静态分析（GCC 内置）
gcc -fanalyzer main.c              # GCC 10+ 的静态分析器

# 查看优化报告
gcc -O2 -fopt-info-optimized main.c   # 哪些函数被优化了
gcc -O2 -fopt-info-vec-optimized main.c  # 向量化优化报告

# 检查栈使用
gcc -fstack-usage main.c           # 生成 .su 文件，列出每个函数的栈使用量
```

### 8.4 AddressSanitizer（内存错误检测）

```bash
# 编译时开启 sanitizer
gcc -fsanitize=address -g main.c -o main
./main
# 如果有内存错误（越界、use-after-free 等），会打印详细报告

# 还有其他 sanitizer
gcc -fsanitize=undefined -g main.c -o main    # 未定义行为检测
gcc -fsanitize=memory -g main.c -o main       # 未初始化内存读取（仅 LLVM）
gcc -fsanitize=thread -g main.c -o main       # 数据竞争检测
```

**示例：检测数组越界**

```c
// bug.c
#include <stdio.h>

int main() {
    int arr[5] = {1, 2, 3, 4, 5};
    printf("%d\n", arr[10]);  // 越界访问！
    return 0;
}
```

```bash
gcc -fsanitize=address -g bug.c -o bug
./bug
# 输出：
# ==12345==ERROR: AddressSanitizer: stack-buffer-overflow on address 0x...
# READ of size 4 at 0x... thread T0
#     #0 0x... in main bug.c:5
```

### 8.5 链接映射

```bash
# 生成链接映射文件（查看符号布局）
gcc main.o utils.o -Wl,-Map=output.map -o app

# 查看段的大小
size app
# 输出示例：
#    text    data     bss     dec     hex filename
#    2048     608      32    2688     a80 app
```

---

## 九、gcc/g++ 版本管理

### 9.1 查看版本

```bash
gcc --version
g++ --version

# 查看详细配置
gcc -v
```

### 9.2 多版本共存

```bash
# Ubuntu 上安装多版本
sudo apt install gcc-11 gcc-12 gcc-13 g++-11 g++-12 g++-13

# 使用特定版本
gcc-12 main.c -o main
g++-13 main.cpp -o main

# 设置默认版本（update-alternatives）
sudo update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-12 100
sudo update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-13 200
sudo update-alternatives --install /usr/bin/g++ g++ /usr/bin/g++-12 100
sudo update-alternatives --install /usr/bin/g++ g++ /usr/bin/g++-13 200

# 交互式选择默认版本
sudo update-alternatives --config gcc
sudo update-alternatives --config g++

# 在 CMake 中指定版本
# cmake -DCMAKE_C_COMPILER=gcc-13 -DCMAKE_CXX_COMPILER=g++-13 ..
```

---

## 十、常见编译错误与解决

### 10.1 链接错误

```bash
# 错误：undefined reference to `xxx'
gcc main.o -o main
# main.o: In function `main':
# main.c:(.text+0x15): undefined reference to `player_init'

# 原因：缺少目标文件或库
# 解决：
gcc main.o player.o -o main         # 添加缺失的 .o
gcc main.c -lmylib -o main          # 或链接缺失的库
```

### 10.2 头文件找不到

```bash
# 错误：fatal error: xxx.h: No such file or directory
gcc main.c -o main

# 解决：添加头文件搜索路径
gcc -I./include main.c -o main
```

### 10.3 重复定义

```bash
# 错误：multiple definition of `xxx'
# 原因：在头文件中定义了变量（而非声明）

# 错误写法 (utils.h):
#   int count = 0;          # 定义，每个包含此头文件的 .c 都会生成一份

# 正确写法 (utils.h):
#   extern int count;       # 外部声明，不会再重复定义
# (utils.c):
#   int count = 0;          # 定义只在一个 .c 文件中
```

### 10.4 隐式函数声明

```bash
# 警告/错误：implicit declaration of function 'xxx'
# 原因：使用了函数但没有包含声明它的头文件

# 解决：添加正确的 #include
#include "player.h"    // 包含函数声明
```

### 10.5 C++ 调用 C 函数

```c
// c_code.h（C 语言头文件）
#ifndef C_CODE_H
#define C_CODE_H

#ifdef __cplusplus
extern "C" {           // 告诉 C++ 编译器用 C 链接规则
#endif

void c_function(int x);
int c_add(int a, int b);

#ifdef __cplusplus
}
#endif

#endif   //c和cpp写在不同的文件夹，然后通过.h连接，需要extern c链接保护就可以了
```

```cpp
// main.cpp
#include "c_code.h"    // 正确调用 C 函数

int main() {
    c_function(42);    // OK
    return 0;
}
```

```bash
# 编译：C 用 gcc，C++ 用 g++，链接用 g++
gcc -c c_code.c -o c_code.o
g++ -c main.cpp -o main.o
g++ c_code.o main.o -o app
```

---

## 十一、常用命令速查

```
┌────────────────────────────────────────────────────────────────┐
│                    GCC/G++ 命令速查表                            │
├──────────────────────────┬─────────────────────────────────────┤
│ 基本编译                  │ gcc main.c -o main                  │
│ 只编译不链接              │ gcc -c main.c                       │
│ 只预处理                  │ gcc -E main.c -o main.i             │
│ 只编译到汇编              │ gcc -S main.c -o main.s             │
├──────────────────────────┼─────────────────────────────────────┤
│ 开启警告                  │ gcc -Wall -Wextra main.c            │
│ 警告视为错误              │ gcc -Werror main.c                  │
│ 指定标准                  │ gcc -std=c11 main.c                 │
├──────────────────────────┼─────────────────────────────────────┤
│ 优化                      │ gcc -O2 main.c                      │
│ 调试信息                  │ gcc -g main.c                       │
│ 调试 + 无优化             │ gcc -g -O0 main.c                   │
├──────────────────────────┼─────────────────────────────────────┤
│ 定义宏                    │ gcc -DDEBUG main.c                  │
│ 头文件路径                │ gcc -I./include main.c              │
│ 库路径                    │ gcc -L./lib -lmylib main.c          │
├──────────────────────────┼─────────────────────────────────────┤
│ 生成静态库                │ ar rcs libxxx.a a.o b.o             │
│ 生成动态库                │ gcc -fPIC -shared a.o b.o -o lib.so │
│ 静态链接                  │ gcc -static main.c                  │
├──────────────────────────┼─────────────────────────────────────┤
│ 内存检查                  │ gcc -fsanitize=address -g main.c    │
│ 查看依赖                  │ ldd main                            │
│ 查看符号                  │ nm main / objdump -t main           │
│ 生成依赖                  │ gcc -MM main.c                      │
├──────────────────────────┼─────────────────────────────────────┤
│ 查看版本                  │ gcc --version                       │
│ 详细配置                  │ gcc -v                              │
│ 并行编译                  │ make -j$(nproc)                     │
└──────────────────────────┴─────────────────────────────────────┘
```


---

# 补充：嵌入式 Linux 交叉编译与诊断

## 十二、交叉编译工具链的组成

嵌入式 Linux 开发中，编译器通常不是简单的 `gcc`，而是一组带目标架构前缀的工具：

```bash
aarch64-linux-gnu-gcc
aarch64-linux-gnu-g++
aarch64-linux-gnu-ld
aarch64-linux-gnu-ar
aarch64-linux-gnu-objcopy
aarch64-linux-gnu-objdump
aarch64-linux-gnu-readelf
aarch64-linux-gnu-strip
```

常见前缀：

| 前缀 | 目标 |
|------|------|
| `arm-linux-gnueabihf-` | 32 位 ARM，硬浮点 |
| `aarch64-linux-gnu-` | 64 位 ARM |
| `arm-none-eabi-` | 裸机 ARM，不带 Linux 用户态库 |
| `riscv64-linux-gnu-` | 64 位 RISC-V Linux |

注意：`arm-none-eabi-gcc` 通常用于裸机或 RTOS，不适合直接编译 Linux 用户态程序，因为它没有 glibc/musl 这类 Linux C 运行库。

## 十三、sysroot

交叉编译用户态程序时，编译器需要目标板上的头文件和库。`sysroot` 就是目标根文件系统的一份开发视图。

```bash
aarch64-linux-gnu-gcc \
  --sysroot=/opt/board/sysroot \
  -I/opt/board/sysroot/usr/include \
  main.c -o app
```

更常见的是工具链已经内置 sysroot：

```bash
aarch64-linux-gnu-gcc -print-sysroot
aarch64-linux-gnu-gcc -v
```

如果出现下面问题，优先检查 sysroot：

- 头文件找不到。
- 链接时找不到 `.so` 或 `.a`。
- 在开发机能编译，拷到板子运行提示动态库版本不匹配。

## 十四、运行库：glibc、musl、uClibc

不同构建系统生成的根文件系统可能使用不同 C 库：

| C 库 | 特点 |
|------|------|
| glibc | 功能完整，体积较大，桌面/服务器和较大嵌入式系统常用 |
| musl | 简洁、体积小，静态链接友好 |
| uClibc-ng | 面向嵌入式，历史项目中较常见 |

工具链和目标 RootFS 的 C 库要匹配。不要用 glibc 工具链去链接 musl RootFS 的库，否则容易出现运行期问题。

## 十五、ELF 文件检查

编译完成后，先确认架构和动态链接器是否正确：

```bash
file app
readelf -h app
readelf -l app | grep interpreter
readelf -d app
```

重点看：

- `Machine` 是否是目标 CPU 架构。
- `interpreter` 是否和板子上的动态链接器一致。
- `NEEDED` 依赖库在板子上是否存在。

示例：

```bash
readelf -l app | grep interpreter
# [Requesting program interpreter: /lib/ld-linux-aarch64.so.1]
```

如果板子上没有这个解释器路径，程序会报 `No such file or directory`，即使文件本身确实存在。

## 十六、体积优化

嵌入式系统经常关注可执行文件大小。

```bash
# 优化体积
aarch64-linux-gnu-gcc -Os main.c -o app

# 每个函数和数据单独放 section
aarch64-linux-gnu-gcc -Os -ffunction-sections -fdata-sections main.c -o app \
  -Wl,--gc-sections

# 去除符号
aarch64-linux-gnu-strip app

# 查看段大小
size app
```

常用选项：

| 选项 | 说明 |
|------|------|
| `-Os` | 优化体积 |
| `-ffunction-sections` | 每个函数单独放入 section |
| `-fdata-sections` | 每个全局数据单独放入 section |
| `-Wl,--gc-sections` | 链接时删除未使用 section |
| `strip` | 删除调试符号和符号表 |

发布给板子的程序可以 strip，但本地最好保留一份未 strip 的版本用于调试。

## 十七、链接脚本和 Map 文件

裸机和 bootloader 更依赖链接脚本，Linux 用户态程序也可以通过 Map 文件查看符号布局。

```bash
aarch64-linux-gnu-gcc main.o utils.o \
  -Wl,-Map=app.map \
  -o app
```

常看内容：

- `.text` 代码段大小。
- `.rodata` 只读数据大小。
- `.data` 已初始化全局变量大小。
- `.bss` 未初始化全局变量大小。
- 某个大数组或函数来自哪个目标文件。

如果做 U-Boot、裸机启动代码或内核早期代码，还会接触 `.lds` 链接脚本：

```ld
SECTIONS
{
    . = 0x80000000;
    .text : { *(.text*) }
    .rodata : { *(.rodata*) }
    .data : { *(.data*) }
    .bss : { *(.bss*) *(COMMON) }
}
```

## 十八、`objcopy` 生成烧录镜像

有些场景需要从 ELF 转成纯二进制或 Intel HEX：

```bash
# ELF -> bin
aarch64-linux-gnu-objcopy -O binary app app.bin

# ELF -> ihex
aarch64-linux-gnu-objcopy -O ihex app app.hex

# 反汇编查看
aarch64-linux-gnu-objdump -d app > app.asm
```

Linux 用户态程序通常直接部署 ELF 文件；bootloader、裸机程序、部分固件镜像才常用 `.bin`。

## 十九、板端远程调试：gdbserver

目标板运行程序，开发机远程调试：

目标板：

```bash
gdbserver :1234 ./app
```

开发机：

```bash
aarch64-linux-gnu-gdb ./app
(gdb) target remote 192.168.1.100:1234
(gdb) break main
(gdb) continue
```

如果依赖动态库符号，可以在 GDB 中设置 sysroot：

```gdb
set sysroot /opt/board/sysroot
set solib-search-path /opt/board/sysroot/lib:/opt/board/sysroot/usr/lib
```

## 二十、交叉编译常见问题

| 现象 | 常见原因 | 排查方向 |
|------|----------|----------|
| `Exec format error` | 架构不匹配 | `file app` |
| `No such file or directory` | 动态链接器不存在 | `readelf -l app` |
| `not found: libxxx.so` | 目标板缺库 | `readelf -d app` |
| `undefined reference` | 链接库顺序或缺库 | 检查 `LDLIBS` 顺序 |
| 运行崩溃但开发机正常 | ABI/C 库不匹配 | 检查工具链和 RootFS |
| 体积太大 | 符号未裁剪、依赖过重 | `size`、`strip`、`--gc-sections` |
