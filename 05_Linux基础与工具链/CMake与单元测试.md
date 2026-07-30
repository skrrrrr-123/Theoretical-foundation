# CMake 与单元测试

> **本文定位**：承接 `05_Linux基础与工具链/makefile.md`（该笔记已完整覆盖 Makefile 规则、变量、模式规则、函数、交叉编译模板、sysroot、Debug/Release 模式），本文**不再重复讲 make 本身**，而是回答三个问题：
>
> 1. 已经会写 Makefile 了，为什么工业界的 C/C++ 项目几乎都用 CMake？CMake 到底在 make 之上多做了什么？
> 2. 现代 CMake（target 为中心 + 传播语义）的正确写法是什么？——这是面试官区分"会用"和"懂原理"的分水岭。
> 3. 嵌入式 C 项目如何做单元测试和 CI？——以仓库里的 `10_应用项目实战/01_temperature_monitor` 为原型，完成 Makefile → CMake 的完整迁移，并为 `app_config_load` 写一组 Unity 测试。
>
> 全文采用 **"Makefile 里的 X 对应 CMake 的 Y"** 的对照方式教学。所有 CMake 示例基于 CMake ≥ 3.16（Ubuntu 20.04 及以后自带版本）。

---

## 一、CMake 心智模型：它不是另一个 make

### 1.1 关键认知：CMake 是"构建系统的生成器"

第一个必须建立的认知：**CMake 不编译任何代码，它生成"给别的构建工具用的构建脚本"**。

```
                 configure + generate 阶段                build 阶段
CMakeLists.txt ──────────────────────────► Makefile ────────────────► 可执行文件
                      (cmake 干的活)         (make 干的活，CMake 不参与)
                                       └─► build.ninja（换个生成器就是 ninja 干活）
```

你写 Makefile 时做的事——收集源文件、写模式规则、用 `-MMD -MP` 生成头文件依赖、区分 Debug/Release、抽 `CROSS_COMPILE` 变量——CMake 全部替你生成出来。它输出的 Makefile 你可以打开看（`build/CMakeFiles/` 下），里面就是一大堆你熟悉的规则，只是没人手写得动。

**为什么要多这一层？** 三个工程理由：

| 问题 | 手写 Makefile | CMake |
|------|--------------|-------|
| 跨构建工具 | 绑死 make | 同一份 CMakeLists.txt 可生成 Makefile、Ninja、VS 工程、Xcode 工程 |
| 依赖探测 | 手写 `pkg-config` 调用、手工判断库是否存在 | `find_package` 统一探测，找不到直接在 configure 阶段报错 |
| 依赖传播 | 库的头文件路径、宏、链接库要靠文档约定，使用方手抄 | target 的"使用要求"自动传播给链接它的人（第二章重点） |

### 1.2 两阶段模型（面试高频）

CMake 的工作流严格分成两个阶段，**很多"玄学问题"都源于分不清某件事发生在哪个阶段**：

**阶段一：configure + generate（执行 `cmake -S . -B build` 时发生）**

1. **configure**：从头到尾把 CMakeLists.txt 当脚本**解释执行**一遍——`set()` 赋值、`if()` 判断、`find_package()` 探测、`add_executable()` 登记 target。此阶段还会**真的调用编译器做试编译**（探测编译器能否工作、`int` 多大、某个头文件是否存在），这就是第一次运行 cmake 时刷屏的 `-- Detecting C compiler ABI info` 那些行。探测结果写入 `build/CMakeCache.txt` 缓存，下次不再重测。
2. **generate**：根据 configure 阶段登记的所有 target 和属性，生成实际构建脚本（Makefile 或 build.ninja）。生成器表达式 `$<...>` 在这一步才求值。

**阶段二：build（执行 `cmake --build build` 时发生）**

cmake 只是转手调用底层工具（`make -C build` 或 `ninja -C build`），真正的编译由底层工具按生成好的规则执行。增量编译、并行编译（`-j`）都是底层工具的能力。

```bash
# 现代标准三连（记住这三条，比记 GUI 有用）
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug   # 阶段一：-S 源码目录 -B 构建目录
cmake --build build -j$(nproc)                 # 阶段二：与生成器无关的统一构建命令
ctest --test-dir build                         # 跑测试（第八章）
```

一个能立刻区分两阶段的实验：`message()` 的输出出现在 `cmake` 命令的输出里，而不是 `make` 的输出里——因为 CMakeLists.txt 是 configure 阶段的脚本，build 阶段它根本不被读取。**build 阶段唯一会反向触发 configure 的情况**：make 发现 CMakeLists.txt 比缓存新，会自动重新跑 cmake（生成的 Makefile 里有一条对 CMakeLists.txt 的依赖规则——用你熟悉的 Makefile 知识完全能解释）。

### 1.3 out-of-source 构建

Makefile 笔记里为了让 `.o` 不污染源码目录，你要手写 `BUILD_DIR := build/debug` 加 `mkdir -p` 加 `patsubst` 三件套。CMake 天然 out-of-source：**所有产物（缓存、Makefile、.o、可执行文件）都落在 `-B` 指定的目录**，源码目录零污染。

直接收益：

```bash
# 多份配置并存，互不干扰——手写 Makefile 做到这点要费不少劲
cmake -S . -B build-debug   -DCMAKE_BUILD_TYPE=Debug
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake -S . -B build-arm64   -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64.cmake

# clean 的终极形态：删目录。不存在"clean 规则漏删文件"这种 bug
rm -rf build-debug
```

> **纪律**：永远不要在源码目录里直接 `cmake .`（in-source 构建）。一旦做过一次，源码目录会被 `CMakeCache.txt`、`CMakeFiles/` 污染，且这份缓存会干扰后续的 out-of-source 构建。误操作后要把这两样删干净。

### 1.4 最小可运行示例

```cmake
# CMakeLists.txt —— 等价于 Makefile 笔记里的 "hello: hello.c" 最简规则
cmake_minimum_required(VERSION 3.16)   # 声明所需最低版本，同时决定策略（policy）行为
project(hello LANGUAGES C)             # 项目名 + 启用的语言（默认 C 和 CXX 都启用，显式写 C 可跳过 C++ 编译器探测）

add_executable(hello hello.c)          # 登记一个可执行 target，源文件 hello.c
```

```bash
cmake -S . -B build && cmake --build build && ./build/hello
```

对比手写 Makefile，这三行背后 CMake 自动给了你：头文件依赖自动追踪（改了 `.h` 会重编，等价于你手写的 `-MMD -MP` + `-include $(DEP)`）、增量编译、`make clean` 等价物、编译器探测。

### 1.5 本章小坑速查

| 现象 | 原因 | 解法 |
|------|------|------|
| 改了 CMakeLists.txt 但行为没变 | 忘了重新 configure（多数时候 make 会自动触发，但删缓存后的首次不会） | 重新执行 `cmake -S . -B build` |
| 源码目录出现 CMakeCache.txt | 误执行了 in-source 构建 | 删除 `CMakeCache.txt` 和 `CMakeFiles/`，改用 `-B build` |
| `message()` 打印没出现 | 在 build 阶段找它的输出 | configure 阶段（cmake 命令输出）里找 |

---

## 二、现代 CMake：一切以 target 为中心

### 2.1 Makefile → CMake 总对照表

先给出全文的"翻译词典"，后面各节逐个展开：

| Makefile 写法 | CMake 对应写法 | 说明 |
|---------------|---------------|------|
| `TARGET := app` + 链接规则 | `add_executable(app ...)` | 可执行 target |
| `ar rcs libfoo.a $(OBJ)` | `add_library(foo STATIC ...)` | 静态库 target |
| `CPPFLAGS += -Iinclude` | `target_include_directories(app PRIVATE include)` | 头文件搜索路径 |
| `CPPFLAGS += -DDEBUG` | `target_compile_definitions(app PRIVATE DEBUG)` | 宏定义（不写 `-D`） |
| `CFLAGS += -Wall -Wextra` | `target_compile_options(app PRIVATE -Wall -Wextra)` | 编译选项 |
| `CFLAGS += -std=c11` | `set_target_properties(app PROPERTIES C_STANDARD 11)` | 语言标准用属性表达 |
| `LDLIBS += -lpthread` | `target_link_libraries(app PRIVATE Threads::Threads)` | 链接库（第五章） |
| `%.o: %.c` 模式规则 | 无需写 | generate 阶段自动生成 |
| `-MMD -MP` + `-include $(DEP)` | 无需写 | 头文件依赖自动追踪 |
| `MODE ?= release` 条件块 | `-DCMAKE_BUILD_TYPE=Release` | 第三章 |
| `CROSS_COMPILE ?= aarch64-...` | toolchain 文件 | 第六章 |
| `install:` 规则 | `install(TARGETS ...)` + `cmake --install` | 第七章 |
| `.PHONY: demo` 动作目标 | `add_custom_target(demo ...)` | 第七章 |

### 2.2 target：不只是"要生成的文件"

Makefile 里的目标（target）只是"一个文件名 + 生成它的命令"。CMake 的 target 是一个**带属性的对象**：它记住自己的源文件、头文件路径、编译选项、宏、依赖的其他 target，并且区分"**我自己构建时需要什么**"和"**别人用我时需要什么**"。后者叫**使用要求（usage requirements）**，是现代 CMake 的灵魂。

```cmake
add_executable(app src/main.c src/util.c)   # 可执行

add_library(sensor STATIC src/sensor.c)     # 静态库 → libsensor.a
add_library(proto  SHARED src/proto.c)      # 动态库 → libproto.so
add_library(hw     INTERFACE)               # 纯接口库：不产生文件，只携带使用要求（常用于 header-only 库）
```

三个 `target_*` 命令构成日常 90% 的写法，**第二个参数必须写传播关键字**：

```cmake
target_include_directories(sensor PUBLIC  include)        # 头文件路径
target_compile_definitions(sensor PRIVATE SENSOR_INTERNAL_LOG)  # 宏
target_compile_options(sensor     PRIVATE -Wall -Wextra)  # 编译选项
target_link_libraries(app         PRIVATE sensor)         # 链接 + 声明依赖关系
```

> **为什么不推荐老式的全局命令**（`include_directories()`、`link_libraries()`、`add_definitions()`）？它们把设置施加到"此后本目录及子目录的**所有** target"上，作用域靠文件位置隐式决定。项目一大，没人说得清某个 `-I` 到底影响了谁；而 `target_*` 的影响范围就是写在第一个参数里的那个 target，加上按传播规则继承的 target——完全可推理。面试里说出这一点，比背会命令更重要。

### 2.3 PRIVATE / PUBLIC / INTERFACE 传播语义（面试高频，本章重点）

设 `A` 依赖 `B`（`target_link_libraries(A xxx B)`），关键字回答的问题是：**B 的这项设置，除了 B 自己，要不要给用 B 的人（A）？**

| 关键字 | 我自己构建时用 | 传播给依赖我的人 | 典型场景 |
|--------|:---:|:---:|----------|
| `PRIVATE` | 是 | 否 | 实现细节：只在 `.c` 里用到的库、内部头文件目录、`-Wall` 这类自我要求 |
| `PUBLIC` | 是 | 是 | 接口的一部分：**对外头文件（.h）里**出现了它的类型/宏/头文件 |
| `INTERFACE` | 否 | 是 | 我自己不用、只有使用者需要：header-only 库；或者纯接口 target |

**判断口诀：这个依赖出现在我的公开头文件（.h）里吗？出现 → PUBLIC；只出现在 .c 里 → PRIVATE。**

#### 底层如何实现（面试深水区）

CMake 给每个 target 维护**两套平行属性**：

| 自用属性（构建我时生效） | 接口属性（传播给使用者） |
|--------------------------|--------------------------|
| `INCLUDE_DIRECTORIES` | `INTERFACE_INCLUDE_DIRECTORIES` |
| `COMPILE_DEFINITIONS` | `INTERFACE_COMPILE_DEFINITIONS` |
| `COMPILE_OPTIONS` | `INTERFACE_COMPILE_OPTIONS` |
| `LINK_LIBRARIES` | `INTERFACE_LINK_LIBRARIES` |

三个关键字只是"往哪套属性里写"的语法糖：

- `PRIVATE` → 只写入自用属性；
- `INTERFACE` → 只写入 `INTERFACE_*` 属性；
- `PUBLIC` → 两套都写。

当 `target_link_libraries(A PRIVATE B)` 时，generate 阶段 CMake 会把 B 的所有 `INTERFACE_*` 属性内容**合并进 A 的对应自用属性**，并且这个过程是**传递的**：B 的 `INTERFACE_LINK_LIBRARIES` 里若有 C（即 B PUBLIC 依赖 C），C 的 `INTERFACE_*` 也一路灌给 A。这就是"使用要求传播"的全部机制——没有魔法，就是两套属性加一次图遍历合并。

#### 依赖传播完整示例（可动手验证）

三层依赖链：`app → sensor_core → math_utils`。目录结构：

```
propagate_demo/
├── CMakeLists.txt
├── math_utils/
│   ├── include/math_utils.h
│   └── math_utils.c
├── sensor_core/
│   ├── include/sensor_core.h    # 注意：这个头文件里 #include 了 math_utils.h
│   └── sensor_core.c
└── app/main.c
```

```c
/* math_utils/include/math_utils.h —— 一个滑动平均滤波器 */
#ifndef MATH_UTILS_H
#define MATH_UTILS_H
#define FILTER_DEPTH 8
struct moving_avg {
    int samples[FILTER_DEPTH];
    int count;
    int index;
};
void moving_avg_init(struct moving_avg *f);
int  moving_avg_push(struct moving_avg *f, int value);  /* 返回当前平均值 */
#endif
```

```c
/* sensor_core/include/sensor_core.h —— 公开头文件里用到了 math_utils 的类型！ */
#ifndef SENSOR_CORE_H
#define SENSOR_CORE_H
#include "math_utils.h"              /* ← 就是这一行决定了必须 PUBLIC */
struct sensor {
    struct moving_avg filter;        /* 接口暴露了 math_utils 的类型 */
    int last_milli_c;
};
void sensor_init(struct sensor *s);
int  sensor_feed(struct sensor *s, int raw_milli_c);
#endif
```

```cmake
# 顶层 CMakeLists.txt
cmake_minimum_required(VERSION 3.16)
project(propagate_demo LANGUAGES C)

add_library(math_utils STATIC math_utils/math_utils.c)
target_include_directories(math_utils PUBLIC math_utils/include)
# PUBLIC：math_utils 自己编译要找到自己的头，用它的人也要找到

add_library(sensor_core STATIC sensor_core/sensor_core.c)
target_include_directories(sensor_core PUBLIC sensor_core/include)
target_link_libraries(sensor_core PUBLIC math_utils)
# PUBLIC 的理由：sensor_core.h 里 #include "math_utils.h"，
# 任何 include sensor_core.h 的人都必须能找到 math_utils.h
# → math_utils 的 INTERFACE_INCLUDE_DIRECTORIES 必须继续向上传播

add_executable(app app/main.c)
target_link_libraries(app PRIVATE sensor_core)
# app 只写了这一行，却自动获得：
#   -I sensor_core/include  -I math_utils/include   （编译时）
#   libsensor_core.a libmath_utils.a                （链接时，顺序也对）
```

**验证传播语义的实验**：把 `target_link_libraries(sensor_core PUBLIC math_utils)` 改成 `PRIVATE`，重新构建：

```
app/main.c:1:10: fatal error: math_utils.h: No such file or directory
    1 | #include "sensor_core.h"      ← 它内部 include 了 math_utils.h
```

app 编译 main.c 时拿不到 math_utils 的 `-I` 了——因为 PRIVATE 不写 `INTERFACE_*` 属性，传播链断了。这个报错还原了无数真实项目里"我明明没直接用那个库，为什么报它的头文件找不到"的场景。

#### 静态库的 PRIVATE 链接依赖为什么还是会出现在最终链接命令里（面试深水区）

一个容易被问懵的细节：即使 `target_link_libraries(sensor_core PRIVATE m)`（libm 只在 sensor_core.c 里用），最终链接 app 时命令行上**仍然有 `-lm`**。这不是传播语义失效——原因是**静态库根本不执行链接**，`libsensor_core.a` 只是 .o 的打包，它对 libm 的未解决符号必须推迟到"最终链接可执行文件"时解决。所以 CMake 对静态库的 PRIVATE 链接依赖做特殊处理：写入 `INTERFACE_LINK_LIBRARIES` 但包一层 `$<LINK_ONLY:m>`——**只传播链接需求，不传播头文件/宏等编译期使用要求**。PRIVATE/PUBLIC 对静态库的真正区别在编译期使用要求上，链接需求总是要传到最终链接节点的。

### 2.4 本章小坑速查

| 现象 | 原因 | 解法 |
|------|------|------|
| 链接别人的库后 `#include` 它依赖的头文件报错 | 中间库用了 PRIVATE，传播链断 | 该头文件若出现在中间库的公开 .h 里，改 PUBLIC |
| 所有 target 莫名带上了某个 `-I` | 有人用了全局 `include_directories()` | 改成 `target_include_directories` |
| `target_link_libraries` 报 "The keyword signature ... conflict" | 同一 target 混用了带关键字和不带关键字的写法 | 统一带关键字 |
| 给 INTERFACE 库写 PRIVATE 设置报错 | INTERFACE 库没有"自己构建"这回事 | 只能用 INTERFACE 关键字 |

---

## 三、变量、缓存变量与构建类型

### 3.1 普通变量 vs 缓存变量（面试高频）

CMake 有两个独立的变量世界，**同名时普通变量遮蔽缓存变量**——这是"为什么我设置了没生效"类问题的总根源。

| | 普通变量 | 缓存变量 |
|---|---------|---------|
| 生命周期 | 本次 configure 内，跟目录作用域走 | 持久化在 `build/CMakeCache.txt`，跨次 configure 存活 |
| 设置方式 | `set(FOO bar)` | `set(FOO bar CACHE STRING "说明")`、命令行 `-DFOO=bar`、`option()` |
| 用途 | 脚本内部逻辑 | 用户可配置项（编译器、开关、路径） |

`-DFOO=bar` 的本质是**往缓存里写一条**。由此推出两个经典现象：

**现象一：改了 CMakeLists.txt 里的 `set(... CACHE ...)` 默认值，重新 cmake 不生效。**
因为 `set(... CACHE ...)` 的语义是"**缓存里没有这个条目时才写入**"，缓存里已有旧值就直接跳过。解法：`cmake -B build -DFOO=新值` 显式覆盖，或删缓存重来。

**现象二：换编译器必须删 build 目录。**
`CMAKE_C_COMPILER` 首次 configure 时连同一大批 ABI 探测结果一起进了缓存；中途改它，缓存里新旧探测结果不一致，CMake 直接报错或行为诡异。**换编译器/换 toolchain 文件 = 新开一个 build 目录**，这是铁律（也再次体现 out-of-source 多目录并存的好处）。

```bash
cmake -LH build          # 列出缓存变量及帮助说明（排查配置问题第一步）
rm -rf build             # 缓存相关玄学问题的终极解法
```

### 3.2 option：布尔开关

```cmake
option(ENABLE_DEMO  "构建演示脚本目标" ON)     # 等价于 BOOL 类型缓存变量
option(BUILD_TESTING "构建单元测试" ON)

if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
```

```bash
cmake -S . -B build -DBUILD_TESTING=OFF    # 用户在命令行拨开关
```

对照 Makefile：这就是 `MODE ?= release` + `ifeq` 条件块的结构化版本，区别是开关值被缓存记住了，下次构建不用重复传。

### 3.3 CMAKE_BUILD_TYPE 与 Debug/Release 标志

对照 Makefile 笔记第十五节的 `MODE` 变量方案，CMake 内置了四种构建类型，本质是**追加一组预置编译标志**：

| 构建类型 | 追加的 C 标志 | 用途 |
|----------|--------------|------|
| （空，默认！） | **什么都不加** | 陷阱：不指定时既没 -O 也没 -g |
| `Debug` | `-g` | 日常开发、gdb 调试 |
| `Release` | `-O3 -DNDEBUG` | 发布（`NDEBUG` 会干掉 `assert`） |
| `RelWithDebInfo` | `-O2 -g -DNDEBUG` | **嵌入式现场最常用**：有优化又能对着 core dump 看栈 |
| `MinSizeRel` | `-Os -DNDEBUG` | Flash 空间紧张的场合 |

实现层面：CMake 把 `CMAKE_C_FLAGS_DEBUG`（默认 `-g`）、`CMAKE_C_FLAGS_RELEASE`（默认 `-O3 -DNDEBUG`）等缓存变量，按 `CMAKE_BUILD_TYPE` 的值挑一组拼到 `CMAKE_C_FLAGS` 后面。所以你可以按需覆盖：

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG"
```

**默认构建类型为空是新手第一坑**：编译出来的程序没有任何优化、也没调试信息。工程上常在顶层 CMakeLists 里兜底：

```cmake
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "构建类型" FORCE)
endif()
```

### 3.4 compile_commands.json：喂给 clangd 的编译数据库

clangd（VSCode 的 C/C++ 语义引擎）需要知道**每个 .c 文件的完整编译命令**（-I、-D、-std 等）才能正确做跳转和诊断。CMake 一行导出：

```cmake
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # 或命令行 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

configure 后 `build/compile_commands.json` 就是一个 JSON 数组，每个条目是 `{directory, command, file}`。clangd 默认在源码根目录和 `build/` 下找它；最省事的做法是软链到根目录：

```bash
ln -sf build/compile_commands.json .    # 源码根目录执行一次即可
```

> 注意：只有 Makefile 和 Ninja 生成器支持导出。这也是手写 Makefile 时代 clangd 体验差的原因之一——没人给它生成编译数据库（要靠 `bear make` 这类工具旁路截获）。

---

## 四、多目录项目组织

### 4.1 add_subdirectory 的作用域规则

```cmake
add_subdirectory(src)     # 进入 src/CMakeLists.txt 执行
```

作用域规则（面试常追问）：

1. **变量**：子目录继承父目录当前变量的**副本**，子目录里 `set()` 不影响父目录（除非 `set(... PARENT_SCOPE)`）。——类似函数传值。
2. **target**：**全局可见**。子目录里 `add_library(foo ...)` 之后，任何目录（包括兄弟目录）都能 `target_link_libraries(bar PRIVATE foo)`。**多目录协作靠 target 传递信息，不要靠变量**——这正是 target 为中心的设计意图。

### 4.2 标准布局：一个静态库 + 一个可执行 + 一组测试

这是 C 项目最值得默写的骨架，**核心思想：把业务逻辑做成库，可执行文件只剩一个薄 main**，这样测试程序才能链接同一个库来测逻辑（第八章展开）：

```
myproject/
├── CMakeLists.txt              # 顶层：全局设置 + add_subdirectory
├── cmake/
│   └── aarch64-linux-gnu.cmake # toolchain 文件（第六章）
├── src/
│   ├── CMakeLists.txt          # 定义 core 库 + 可执行
│   ├── include/                # 对外头文件（库的接口）
│   │   └── mylib/*.h
│   ├── core/*.c                # 业务逻辑（纯逻辑，可测）
│   └── main.c                  # 只有参数解析和主循环
├── tests/
│   ├── CMakeLists.txt
│   └── test_*.c
└── third_party/
    └── unity/                  # 测试框架源码（vendor 进来）
```

```cmake
# ===== 顶层 CMakeLists.txt =====
cmake_minimum_required(VERSION 3.16)
project(myproject LANGUAGES C)

set(CMAKE_C_STANDARD 11)                 # 全局默认，等价于给每个 target 设 C_STANDARD 属性
set(CMAKE_C_STANDARD_REQUIRED ON)        # 编译器不支持 C11 就报错，而不是静默降级
set(CMAKE_C_EXTENSIONS OFF)              # -std=c11 而不是 -std=gnu11
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BUILD_TESTING "构建单元测试" ON)

add_subdirectory(src)
if(BUILD_TESTING)
    enable_testing()                     # 必须在顶层调用，否则 build 目录顶层没有测试注册表
    add_subdirectory(tests)
endif()
```

```cmake
# ===== src/CMakeLists.txt =====
add_library(mycore STATIC
    core/parser.c
    core/filter.c
)
target_include_directories(mycore PUBLIC include)   # 接口头文件，传播给 main 和测试

add_executable(myapp main.c)
target_link_libraries(myapp PRIVATE mycore)
```

```cmake
# ===== tests/CMakeLists.txt =====
add_executable(test_parser
    test_parser.c
    ${CMAKE_SOURCE_DIR}/third_party/unity/unity.c
)
target_include_directories(test_parser PRIVATE ${CMAKE_SOURCE_DIR}/third_party/unity)
target_link_libraries(test_parser PRIVATE mycore)   # 直接链业务库——这就是"库 + 薄 main"的回报
add_test(NAME parser COMMAND test_parser)
```

两个常用路径变量：`CMAKE_SOURCE_DIR`（顶层源码目录）、`CMAKE_CURRENT_SOURCE_DIR`（当前 CMakeLists.txt 所在目录）。子目录里引用别处的文件时要想清楚用哪个。

---

## 五、find_package 与第三方依赖

### 5.1 find_package 的两种模式（面试高频）

```cmake
find_package(Threads REQUIRED)
```

这一行背后有两条完全不同的路径：

| | Module 模式 | Config 模式 |
|---|------------|-------------|
| 找什么文件 | `FindXxx.cmake`（CMake 自带或项目提供） | `XxxConfig.cmake` / `xxx-config.cmake`（**库自己安装时生成**） |
| 谁写的 | CMake 官方/你 | 库作者（由 CMake 的 export 机制生成） |
| 原理 | 脚本里手工 `find_path`/`find_library` 探测 | 直接导入库安装时导出的 target 定义 |
| 例子 | Threads、ZLIB、CURL | 现代库如 fmt、spdlog、yaml-cpp |

查找顺序：先 Module 后 Config。`REQUIRED` 表示找不到就在 **configure 阶段**报错终止——对比 Makefile 时代"链接阶段才发现 `-lfoo` 找不到"，报错提前了一个阶段且信息更明确。

找到后，现代 Find 模块提供的是**导入 target**（imported target），如 `Threads::Threads`、`ZLIB::ZLIB`。导入 target 和普通 target 一样携带完整使用要求（头文件路径、链接库、编译选项），所以只需一行 `target_link_libraries`，不用再手工拼 `-I` 和 `-l`。

### 5.2 找 pthread 的正确姿势：Threads::Threads

Makefile 里你写 `LDLIBS += -lpthread`。CMake 里的对应写法：

```cmake
set(THREADS_PREFER_PTHREAD_FLAG ON)     # 优先用 -pthread 而不是 -lpthread
find_package(Threads REQUIRED)

add_executable(worker worker.c)
target_link_libraries(worker PRIVATE Threads::Threads)
```

**为什么不直接 `target_link_libraries(worker PRIVATE pthread)`？**

1. **`-pthread` ≠ `-lpthread`**。`-pthread` 是编译器驱动的开关：编译阶段定义 `_REENTRANT` 等宏、链接阶段带上正确的线程库；`-lpthread` 只是链接一个库。gcc 文档要求编译和链接**都**加 `-pthread`。`Threads::Threads` 在 `THREADS_PREFER_PTHREAD_FLAG` 下会把 `-pthread` 同时施加到编译和链接（它的 `INTERFACE_COMPILE_OPTIONS` 和 `INTERFACE_LINK_LIBRARIES` 都有内容——又是使用要求传播机制在干活）。
2. **可移植**：某些平台线程在 libc 里（如 Android、musl、glibc ≥ 2.34），根本没有独立的 libpthread，硬写 `-lpthread` 反而可能出错；`find_package(Threads)` 在 configure 阶段试编译探测出当前平台到底需要什么。

### 5.3 pkg-config：找那些只提供 .pc 文件的库

嵌入式常用库（libgpiod、libmodbus、glib）走 pkg-config 生态。Makefile 里你可能写过：

```makefile
CFLAGS += $(shell pkg-config --cflags libgpiod)
LDLIBS += $(shell pkg-config --libs libgpiod)
```

CMake 的封装（依然落到导入 target 上）：

```cmake
find_package(PkgConfig REQUIRED)                    # 先找到 pkg-config 程序本身
pkg_check_modules(GPIOD REQUIRED IMPORTED_TARGET libgpiod)
# IMPORTED_TARGET 让它生成 PkgConfig::GPIOD 导入 target（否则只有 GPIOD_CFLAGS 等一堆变量）

target_link_libraries(myapp PRIVATE PkgConfig::GPIOD)
```

交叉编译时 pkg-config 有个著名坑：它默认搜宿主机的 `/usr/lib/pkgconfig`，会把 x86 的库喂给你的 arm 链接器。解法是让 `.pc` 搜索指向 sysroot（通常在 toolchain 文件或环境里设 `PKG_CONFIG_LIBDIR=$SYSROOT/usr/lib/pkgconfig` 与 `PKG_CONFIG_SYSROOT_DIR=$SYSROOT`）。

---

## 六、交叉编译与 toolchain 文件

### 6.1 对照：Makefile 的 CROSS_COMPILE 方案 vs CMake 的 toolchain 文件

Makefile 笔记第十三、十四节的方案本质是**字符串拼接**：`CC := $(CROSS_COMPILE)gcc`，再手工把 `--sysroot` 拼进 CFLAGS/LDFLAGS。能用，但有两个结构性缺陷：

1. 编译器信息散落在构建脚本里，**项目描述和平台描述耦合**——换块板子要改（或小心地参数化）构建脚本本身。
2. `find_package`/探测类逻辑无从知道"该去 sysroot 里找库，别碰宿主机的 /usr/lib"。

CMake 的解法：把**平台描述**独立成一个 toolchain 文件，configure 时用 `-DCMAKE_TOOLCHAIN_FILE=` 指入。项目的 CMakeLists.txt 完全不知道也不关心自己正被交叉编译——**同一份项目描述 + N 份 toolchain 文件 = N 个平台的构建**。

### 6.2 完整 toolchain 文件（逐行讲解）

```cmake
# cmake/aarch64-linux-gnu.cmake —— 对应 Makefile 笔记里
# CROSS_COMPILE=aarch64-linux-gnu- + SYSROOT=/opt/board/sysroot 的组合

# 1. 声明目标系统。设了 CMAKE_SYSTEM_NAME 就等于告诉 CMake"这是交叉编译"，
#    此后 CMAKE_CROSSCOMPILING 变量为 TRUE。目标是 Linux 用户态程序就写 Linux；
#    裸机/RTOS 写 Generic。
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

# 2. 指定交叉编译器（等价于 CC := $(CROSS_COMPILE)gcc）。
#    可以写绝对路径；写短名则要求已在 PATH 里。
set(CMAKE_C_COMPILER   aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)

# 3. sysroot：目标板的根文件系统（头文件 + 库）。
#    等价于 Makefile 里手工往 CFLAGS/LDFLAGS 拼 --sysroot=$(SYSROOT)，
#    CMake 会自动把 --sysroot 加到编译和链接命令上。
set(CMAKE_SYSROOT /opt/board/sysroot)

# 4. find_xxx 系列命令的搜索根：探测库/头文件时以这里为根。
#    可以和 CMAKE_SYSROOT 相同，也可以额外加自建的依赖安装目录。
set(CMAKE_FIND_ROOT_PATH /opt/board/sysroot)

# 5. 搜索策略（交叉编译正确性的关键，见 6.3 小节详解）：
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)   # 找"程序"只在宿主机找（构建期要运行它们）
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)    # 找"库"只在目标 sysroot 里找
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)    # 找"头文件"只在目标 sysroot 里找
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)    # find_package 的 Config 文件只在 sysroot 里找

# 6.（可选）交叉编译时 pkg-config 的正确指向
set(ENV{PKG_CONFIG_LIBDIR} "/opt/board/sysroot/usr/lib/pkgconfig")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "/opt/board/sysroot")
```

使用（对照 `make CROSS_COMPILE=aarch64-linux-gnu- SYSROOT=/opt/board/sysroot`）：

```bash
cmake -S . -B build-arm64 -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu.cmake \
      -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-arm64 -j
file build-arm64/myapp     # 验证：ELF 64-bit LSB executable, ARM aarch64
```

### 6.3 CMAKE_FIND_ROOT_PATH_MODE_* 为什么是这么配的（面试深水区）

交叉编译的本质矛盾：**构建过程发生在宿主机（x86），产物运行在目标机（arm）**。于是"找东西"必须分两类：

- **构建期要执行的程序**（编译器辅助工具、代码生成器、pkg-config 本身）：必须是 x86 的 → 去宿主机找 → `MODE_PROGRAM NEVER`（NEVER 指"绝不进 FIND_ROOT_PATH，只搜宿主机常规路径"）。
- **要链接进产物的库、要 include 的头文件**：必须是 arm 的 → 只能在 sysroot 里找 → `MODE_LIBRARY / MODE_INCLUDE / MODE_PACKAGE ONLY`（ONLY 指"只在 FIND_ROOT_PATH 下搜"）。

如果不设这四条，`find_library(FOO foo)` 很可能在宿主机 `/usr/lib/x86_64-linux-gnu` 里找到一个 x86 的 libfoo.so，configure 顺利通过，**链接时才爆出 "incompatible target" 或格式错误**——这就是"交叉编译误链宿主机库"的经典事故，四条 MODE 就是防它的。

另一个高频追问：**为什么 toolchain 文件必须在首次 configure 就给，不能事后加？** 因为 configure 阶段一开始就要用编译器做 ABI 试编译，结果全进缓存；事后换 toolchain 意味着缓存里一半 x86 一半 arm。所以规则同 3.1：**一个 toolchain 一个 build 目录**。

### 6.4 本章小坑速查

| 现象 | 原因 | 解法 |
|------|------|------|
| `file` 看产物还是 x86 | toolchain 文件没生效（不是首次 configure 时传的） | 删 build 目录重新 configure |
| 链接报 "skipping incompatible ... libfoo.so" | find 到了宿主机的库 | 检查四条 `MODE_*` 和 `CMAKE_FIND_ROOT_PATH` |
| pkg_check_modules 找到宿主机的 .pc | 没设 `PKG_CONFIG_LIBDIR/SYSROOT_DIR` | toolchain 文件里补上 |
| configure 报编译器无法编译测试程序 | 工具链不在 PATH，或 sysroot 路径错 | 先手动 `aarch64-linux-gnu-gcc -v` 验证工具链本身 |

---

## 七、实战：把 temperature_monitor 从 Makefile 迁移到 CMake

> 原型：`10_应用项目实战/01_temperature_monitor`。本节只在文档里给出迁移结果，**不修改原项目目录**；你可以把项目复制一份出来练手。

### 7.1 先读懂要迁移什么

原 Makefile 逐块拆解（每一块都要在 CMake 里找到落点）：

```makefile
CC ?= gcc                                        # → CMake 自动探测；交叉编译交给 toolchain 文件
CPPFLAGS += -Iinclude -D_POSIX_C_SOURCE=200809L  # → target_include_directories + target_compile_definitions
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
#   -Wall -Wextra -Wpedantic → target_compile_options
#   -std=c11                → C_STANDARD/C_EXTENSIONS 属性
#   -O2 -g                  → CMAKE_BUILD_TYPE=RelWithDebInfo
CFLAGS += -MMD -MP                               # → 不需要，CMake 自动做头文件依赖
SRC := src/main.c src/app_config.c src/sensor.c src/logger.c
OBJ := $(SRC:.c=.o)                              # → 不需要，对象文件管理全自动
DEP := $(OBJ:.o=.d)                              # → 不需要
PREFIX ?= /opt                                   # → CMAKE_INSTALL_PREFIX（缓存变量，configure 时定）
DESTDIR ?=                                       # → cmake --install 依然支持 DESTDIR 环境变量
$(TARGET): $(OBJ) ...                            # → add_executable
src/%.o: src/%.c ...                             # → 不需要
demo: ...                                        # → add_custom_target(demo ...)
install: ...                                     # → install(TARGETS/FILES ...)
clean: ...                                       # → 不需要（rm -rf build）
-include $(DEP)                                  # → 不需要
```

**迁移时顺手做一个结构升级**：原 Makefile 把四个 .c 直接链成可执行。我们改成 **`tempmon_core` 静态库（app_config + sensor + logger）+ 薄可执行（main.c）**，为第八章的单元测试铺路——测试程序将链接同一个 core 库。

### 7.2 分步迁移

**第 1 步：项目声明与全局设置**

```cmake
cmake_minimum_required(VERSION 3.16)
project(temperature_monitor VERSION 1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)             # 对应 -std=c11
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)          # OFF 才是 -std=c11；ON 会变成 -std=gnu11
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 对应原 CFLAGS 里的 -O2 -g：没指定构建类型时兜底为 RelWithDebInfo
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "构建类型" FORCE)
endif()
```

**第 2 步：core 静态库（业务逻辑）**

```cmake
add_library(tempmon_core STATIC
    src/app_config.c
    src/sensor.c
    src/logger.c
)
# include/ 里的头是接口（main.c 和测试都要 include）→ PUBLIC
target_include_directories(tempmon_core PUBLIC include)
# _POSIX_C_SOURCE 影响系统头文件暴露哪些声明；core 的 .c 需要它。
# 头文件里没有依赖它的内容，本可 PRIVATE；但 main.c 同样用到 POSIX 接口
# （sigaction/nanosleep），设为 PUBLIC 让链接者统一获得，避免两处声明不一致。
target_compile_definitions(tempmon_core PUBLIC _POSIX_C_SOURCE=200809L)
# 警告选项是"对自己的要求"，不应强加给使用者 → PRIVATE
target_compile_options(tempmon_core PRIVATE -Wall -Wextra -Wpedantic)
```

**第 3 步：可执行文件**

```cmake
add_executable(temperature_monitor src/main.c)
target_compile_options(temperature_monitor PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(temperature_monitor PRIVATE tempmon_core)
# main.c 自动获得：-Iinclude（PUBLIC 传播）、-D_POSIX_C_SOURCE（PUBLIC 传播）、libtempmon_core.a
```

**第 4 步：demo 动作目标（对应 `.PHONY: demo`）**

```cmake
add_custom_target(demo
    COMMAND sh ${CMAKE_SOURCE_DIR}/scripts/run_demo.sh
            $<TARGET_FILE:temperature_monitor>          # 生成器表达式：可执行文件的最终路径
            ${CMAKE_SOURCE_DIR}/config/app.conf
    DEPENDS temperature_monitor                          # 先保证可执行是新的
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "运行演示脚本"
)
```

`add_custom_target` 就是 CMake 版伪目标：不产生文件、每次 `cmake --build build --target demo` 都执行。`$<TARGET_FILE:...>` 在 generate 阶段展开成产物绝对路径，比手拼 `./$(TARGET)` 健壮（不用关心构建目录在哪）。

**第 5 步：install 规则（对应 `install:` 目标）**

```cmake
# 原 Makefile：install -m 755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/
install(TARGETS temperature_monitor RUNTIME DESTINATION bin)
# 原 Makefile：install -m 644 config/app.conf $(DESTDIR)$(PREFIX)/etc/temperature_monitor.conf
install(FILES config/app.conf
        DESTINATION etc
        RENAME temperature_monitor.conf)
```

```bash
# 对应原来的 make install PREFIX=/opt DESTDIR=/tmp/rootfs
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/opt
cmake --build build -j
DESTDIR=/tmp/rootfs cmake --install build
# 结果：/tmp/rootfs/opt/bin/temperature_monitor
#       /tmp/rootfs/opt/etc/temperature_monitor.conf
```

`DESTDIR` 语义与 Makefile 世界完全一致（打包到 staging 目录/根文件系统），CMake 原生支持。

### 7.3 最终完整 CMakeLists.txt

```cmake
# ============================================================
# temperature_monitor 顶层 CMakeLists.txt
# 迁移自同目录 Makefile；新增：core 静态库拆分 + 单元测试
# 用法：
#   cmake -S . -B build && cmake --build build -j
#   ctest --test-dir build --output-on-failure
#   交叉编译：cmake -S . -B build-arm64 \
#             -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu.cmake
# ============================================================
cmake_minimum_required(VERSION 3.16)
project(temperature_monitor VERSION 1.0 LANGUAGES C)

# ---------- 全局设置 ----------
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "构建类型" FORCE)
endif()

option(BUILD_TESTING "构建单元测试" ON)

# ---------- core 静态库：可测试的业务逻辑 ----------
add_library(tempmon_core STATIC
    src/app_config.c
    src/sensor.c
    src/logger.c
)
target_include_directories(tempmon_core PUBLIC include)
target_compile_definitions(tempmon_core PUBLIC _POSIX_C_SOURCE=200809L)
target_compile_options(tempmon_core PRIVATE -Wall -Wextra -Wpedantic)

# ---------- 可执行：薄 main ----------
add_executable(temperature_monitor src/main.c)
target_compile_options(temperature_monitor PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(temperature_monitor PRIVATE tempmon_core)

# ---------- demo 动作目标 ----------
add_custom_target(demo
    COMMAND sh ${CMAKE_SOURCE_DIR}/scripts/run_demo.sh
            $<TARGET_FILE:temperature_monitor>
            ${CMAKE_SOURCE_DIR}/config/app.conf
    DEPENDS temperature_monitor
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "运行演示脚本"
)

# ---------- 安装 ----------
install(TARGETS temperature_monitor RUNTIME DESTINATION bin)
install(FILES config/app.conf
        DESTINATION etc
        RENAME temperature_monitor.conf)

# ---------- 单元测试（第八章） ----------
if(BUILD_TESTING)
    enable_testing()

    add_executable(test_app_config
        tests/test_app_config.c
        third_party/unity/unity.c
    )
    target_include_directories(test_app_config PRIVATE third_party/unity)
    target_compile_options(test_app_config PRIVATE -Wall -Wextra)
    target_link_libraries(test_app_config PRIVATE tempmon_core)

    add_test(NAME app_config COMMAND test_app_config)
endif()
```

### 7.4 迁移验证清单

| 验证项 | 命令 | 期望 |
|--------|------|------|
| 本机构建 | `cmake -S . -B build && cmake --build build -j` | 零警告编译出 `build/temperature_monitor` |
| 增量编译 | 改一下 `include/app_config.h` 再 build | app_config.c、main.c 重编（头依赖自动追踪生效） |
| demo | `cmake --build build --target demo` | 行为与 `make demo` 一致 |
| 安装 | `DESTDIR=/tmp/stage cmake --install build` | 与 `make install DESTDIR=/tmp/stage` 产物路径一致 |
| 交叉编译 | 用第六章 toolchain 文件 + `file` 检查 | ELF ARM aarch64 |
| clangd | 根目录软链 compile_commands.json | 跳转/诊断正常 |

---

## 八、单元测试：嵌入式 C 项目怎么测

### 8.1 为什么嵌入式 C 也要单元测试

常见的反对理由是"我的代码要跑在板子上，宿主机上测了也白测"。这个说法**混淆了两类代码**：

1. **硬件/系统 IO 层**：读 `/sys/class/hwmon`、termios 配串口、ioctl——这部分确实只能在板上验证（集成测试的事）。
2. **纯逻辑层**：协议解析、配置解析、滤波算法、状态机、环形缓冲区——这部分的输入输出都是内存数据，**在 x86 上和在 arm 上行为一致**（注意规避字长/字节序假设），完全可以在宿主机上以毫秒级速度反复验证。

嵌入式项目 bug 的大头恰恰在第 2 类：边界条件（空串、超长行、溢出）、协议角落 case。板上调试一轮要"改代码-交叉编译-烧写/scp-跑-看串口日志"几分钟，宿主机单元测试一轮 `ctest` 不到一秒——**单元测试是把调试循环从分钟级压缩到秒级的工具**，对嵌入式的收益比对服务器开发更大，因为板上调试更贵。

### 8.2 可测试设计：把纯逻辑与硬件 IO 隔离

能不能测，在写代码时就决定了。核心手法是**依赖注入的 C 语言版**——不可测的代码把 IO 和逻辑焊死：

```c
/* 反例：逻辑和 IO 焊死，不上板没法测 */
int read_temperature_bad(void)
{
    FILE *f = fopen("/sys/class/hwmon/hwmon0/temp1_input", "r");  /* IO */
    char buf[32];
    fgets(buf, sizeof(buf), f);                                    /* IO */
    fclose(f);
    long v = strtol(buf, NULL, 10);                                /* 逻辑 */
    if (v < -100000 || v > 200000) return -1;                      /* 逻辑 */
    return (int)v;
}
```

可测的写法是**切一刀**，让逻辑函数只吃内存数据：

```c
/* 正例：逻辑函数纯化——输入字符串，输出结果，无任何系统调用 */
int parse_milli_celsius(const char *text, int *out_milli_c);   /* ← 宿主机可测 */

/* IO 函数薄到"不值得测"：只是读文件 + 调上面的函数 */
int read_temperature(const char *path, int *out_milli_c);
```

`01_temperature_monitor` 的 `app_config_load` 基本符合这个思路：它虽然自己 `fopen`，但**输入是普通文件路径**——测试可以生成临时文件喂给它，不需要任何硬件。这是 IO 依赖里最容易伺候的一种（文件系统本身就是宿主机具备的"硬件"）。

> 追问准备：如果 IO 是 ioctl/寄存器读写这种没法用临时文件模拟的怎么办？答：把 IO 收敛到一层薄接口（函数指针表或链接期替换），测试时链接一个假实现（stub/fake）。C 语言没有 mock 框架的魔法，靠的是**链接期多态**：测试可执行链接 `fake_gpio.c`，产品可执行链接 `real_gpio.c`，接口头文件同一份。

### 8.3 Unity 框架：三个文件的测试框架

[Unity](https://github.com/ThrowTheSwitch/Unity)（注意不是游戏引擎）是嵌入式圈最流行的 C 测试框架，特点是**纯 C、零依赖、就三个文件**：`unity.c`、`unity.h`、`unity_internals.h`。拷进 `third_party/unity/` 即完成"安装"（vendor 方式，交叉编译也不愁）。

最小结构：

```c
#include "unity.h"

void setUp(void)   { /* 每个测试用例前执行（必须定义，可为空） */ }
void tearDown(void){ /* 每个测试用例后执行（必须定义，可为空） */ }

void test_addition_works(void)
{
    TEST_ASSERT_EQUAL_INT(4, 2 + 2);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_addition_works);
    return UNITY_END();      /* 返回失败用例数：0 = 全过，非 0 = 有挂 —— 正好是 exit code 约定 */
}
```

常用断言速查：

| 断言 | 用途 |
|------|------|
| `TEST_ASSERT_EQUAL_INT(期望, 实际)` | 整数相等（失败时打印两个值） |
| `TEST_ASSERT_EQUAL_STRING(期望, 实际)` | 字符串内容相等 |
| `TEST_ASSERT_TRUE(x)` / `TEST_ASSERT_FALSE(x)` | 布尔 |
| `TEST_ASSERT_NULL(p)` / `TEST_ASSERT_NOT_NULL(p)` | 指针 |
| `TEST_ASSERT_EQUAL_MEMORY(期望, 实际, 长度)` | 内存块比较（协议帧好用） |
| `TEST_ASSERT_INT_WITHIN(误差, 期望, 实际)` | 允许误差的整数比较 |

### 8.4 CTest：测试的注册与运行器（不是框架）

概念上必须分清：**Unity 负责"断言与报告"（测试程序内部），CTest 负责"登记与批量运行"（测试程序外部）**。CTest 对测试程序的全部要求就一条：**exit code 0 算过，非 0 算挂**——所以任何语言写的测试都能挂进来。

```cmake
enable_testing()                                  # 顶层调用一次
add_test(NAME app_config COMMAND test_app_config) # 登记：名字 + 怎么运行
set_tests_properties(app_config PROPERTIES TIMEOUT 10)   # 可选：超时保护（防死循环挂住 CI）
```

```bash
ctest --test-dir build                    # 跑全部
ctest --test-dir build --output-on-failure  # 失败时打印测试程序的输出（CI 必备）
ctest --test-dir build -R config          # 只跑名字匹配正则的
ctest --test-dir build -j4                # 并行跑
```

### 8.5 实战：给 app_config_load 写一组 Unity 测试

**先解决一个真实障碍**：`app_config.c` 里的 `trim`/`parse_integer`/`copy_path` 都是 `static`，测试文件链接不到它们。三种应对，按推荐度排序：

1. **通过公开接口测（本节采用）**：`app_config_load` 是唯一公开函数，所有 static 助手的行为都能通过精心构造的配置文件内容从外部驱动出来。优点：测的是真实对外契约，重构内部实现不用改测试。
2. **把纯逻辑提升为独立模块**：若 `parse_integer` 复杂到值得单测，就把它挪进 `config_parse.c` + `config_parse.h`（去掉 static），core 库里其他文件调用它。这同时改善了复用性——"难测"往往是"耦合"的信号。
3. `#include "app_config.c"`（在测试文件里直接包含 .c）：能碰到 static 函数，但脆弱（符号冲突、重复包含），只作为遗留代码的临时手段，面试提到时要说明缺点。

测试文件（配合 7.3 的 CMakeLists 可直接编译运行）：

```c
/* tests/test_app_config.c —— app_config_load 的单元测试
 * 策略：每个用例生成一个临时配置文件喂给被测函数，断言解析结果。
 */
#include "unity.h"
#include "app_config.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>      /* mkstemp, write, close, unlink */

static char g_temp_path[64];

/* 把 content 写入一个新的临时文件，返回其路径（每个用例独立文件，互不污染） */
static const char *write_temp_config(const char *content)
{
    snprintf(g_temp_path, sizeof(g_temp_path), "/tmp/tempmon_test_XXXXXX");
    int fd = mkstemp(g_temp_path);               /* 原子地创建唯一命名的文件 */
    TEST_ASSERT_TRUE_MESSAGE(fd >= 0, "mkstemp 失败");
    size_t len = strlen(content);
    TEST_ASSERT_EQUAL_INT((int)len, (int)write(fd, content, len));
    close(fd);
    return g_temp_path;
}

void setUp(void)    { g_temp_path[0] = '\0'; }
void tearDown(void)                              /* 每个用例后清理临时文件 */
{
    if (g_temp_path[0] != '\0') {
        unlink(g_temp_path);
    }
}

/* ---------- 正常路径 ---------- */

void test_full_valid_config_parsed(void)
{
    const char *path = write_temp_config(
        "sensor_path=/sys/class/hwmon/hwmon0/temp1_input\n"
        "log_path=/var/log/tm.log\n"
        "interval_ms=500\n"
        "threshold_milli_c=45000\n"
        "sample_count=10\n");

    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(0, app_config_load(path, &cfg));
    TEST_ASSERT_EQUAL_STRING("/sys/class/hwmon/hwmon0/temp1_input", cfg.sensor_path);
    TEST_ASSERT_EQUAL_STRING("/var/log/tm.log", cfg.log_path);
    TEST_ASSERT_EQUAL_INT(500, cfg.interval_ms);
    TEST_ASSERT_EQUAL_INT(45000, cfg.threshold_milli_c);
    TEST_ASSERT_EQUAL_INT(10, cfg.sample_count);
}

void test_missing_keys_fall_back_to_defaults(void)
{
    /* 只有注释和空行 → 全部字段应保持默认值 */
    const char *path = write_temp_config("# 只有注释\n\n   \n");

    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(0, app_config_load(path, &cfg));
    TEST_ASSERT_EQUAL_STRING("/tmp/temperature", cfg.sensor_path);
    TEST_ASSERT_EQUAL_INT(1000, cfg.interval_ms);
    TEST_ASSERT_EQUAL_INT(40000, cfg.threshold_milli_c);
    TEST_ASSERT_EQUAL_INT(0, cfg.sample_count);
}

void test_whitespace_around_key_and_value_trimmed(void)
{
    /* 覆盖 static trim()：键值两侧的空白应被剥掉 */
    const char *path = write_temp_config("  interval_ms  =  250  \r\n");

    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(0, app_config_load(path, &cfg));
    TEST_ASSERT_EQUAL_INT(250, cfg.interval_ms);
}

void test_unknown_key_is_ignored_not_fatal(void)
{
    /* 实现选择"警告但继续"，测试把这个契约钉住 */
    const char *path = write_temp_config(
        "future_option=1\n"
        "interval_ms=300\n");

    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(0, app_config_load(path, &cfg));
    TEST_ASSERT_EQUAL_INT(300, cfg.interval_ms);
}

void test_negative_threshold_within_range_accepted(void)
{
    /* threshold 合法区间是 [-100000, 200000]，负数是合法的 */
    const char *path = write_temp_config("threshold_milli_c=-5000\n");

    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(0, app_config_load(path, &cfg));
    TEST_ASSERT_EQUAL_INT(-5000, cfg.threshold_milli_c);
}

/* ---------- 错误路径（错误路径的测试价值往往更高） ---------- */

void test_nonexistent_file_fails(void)
{
    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(-1,
        app_config_load("/nonexistent/dir/app.conf", &cfg));
}

void test_line_without_equals_sign_fails(void)
{
    const char *path = write_temp_config("interval_ms 500\n");
    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(-1, app_config_load(path, &cfg));
}

void test_interval_below_minimum_rejected(void)
{
    /* 覆盖 static parse_integer() 的范围检查：interval_ms 下限是 10 */
    const char *path = write_temp_config("interval_ms=5\n");
    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(-1, app_config_load(path, &cfg));
}

void test_non_numeric_value_rejected(void)
{
    /* 覆盖 parse_integer 的 *end != '\0' 分支："100ms" 有非法尾巴 */
    const char *path = write_temp_config("interval_ms=100ms\n");
    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(-1, app_config_load(path, &cfg));
}

void test_empty_sensor_path_rejected(void)
{
    const char *path = write_temp_config("sensor_path=\n");
    struct app_config cfg;
    TEST_ASSERT_EQUAL_INT(-1, app_config_load(path, &cfg));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_full_valid_config_parsed);
    RUN_TEST(test_missing_keys_fall_back_to_defaults);
    RUN_TEST(test_whitespace_around_key_and_value_trimmed);
    RUN_TEST(test_unknown_key_is_ignored_not_fatal);
    RUN_TEST(test_negative_threshold_within_range_accepted);
    RUN_TEST(test_nonexistent_file_fails);
    RUN_TEST(test_line_without_equals_sign_fails);
    RUN_TEST(test_interval_below_minimum_rejected);
    RUN_TEST(test_non_numeric_value_rejected);
    RUN_TEST(test_empty_sensor_path_rejected);
    return UNITY_END();
}
```

运行：

```bash
cmake --build build -j && ctest --test-dir build --output-on-failure
# 期望输出（节选）：
#     Start 1: app_config
# 1/1 Test #1: app_config .......................   Passed    0.01 sec
# 100% tests passed, 0 tests failed out of 1
```

**用例设计要点**（面试可以直接说）：正常路径 1~2 条打底，**重心放在边界和错误路径**（范围下限、非数字尾巴、空值、缺 `=`、文件不存在）——因为正常路径写完代码手动跑一次就验证过了，回归时最先坏掉的是没人手测的角落。每个用例只测一件事、名字直接描述行为（`test_interval_below_minimum_rejected`），失败时看名字就知道坏了什么契约。

### 8.6 本章小坑速查

| 现象 | 原因 | 解法 |
|------|------|------|
| 链接测试程序报 `undefined reference to setUp` | Unity 要求必须定义 setUp/tearDown | 定义空函数体即可 |
| ctest 显示 "No tests were found" | `enable_testing()` 没在顶层调用，或在 `add_subdirectory` 之后才调用 | 顶层、且在进子目录前调用 |
| 测试想调 static 函数 | 符号不可见 | 8.5 的三种策略，优先走公开接口 |
| 交叉编译时测试也被编译成 arm 的，宿主机跑不了 | 测试和产品共用一个 build 目录 | 测试跑在本机 build 目录；交叉 build 目录里 `-DBUILD_TESTING=OFF` |

---

## 九、CI：让机器守住底线

### 9.1 概念：CI 到底解决什么

持续集成（CI）= **每次 push 都在一台干净机器上自动执行"编译 + 测试 + 检查"**。它防的不是高深 bug，而是最高频的低级事故：只在自己机器上能编过（依赖了本地环境）、改 A 模块弄坏 B 模块没发现、忘跑测试就合入。对嵌入式项目，CI 还额外守一条：**交叉编译不能坏**——很多人本机只用 gcc 开发，某次提交引入了 x86 特有假设，两周后要出板子镜像时才发现 arm 编不过。

### 9.2 GitHub Actions 最小 workflow

放在仓库 `.github/workflows/ci.yml`，push 后在 GitHub 网页的 Actions 标签页看结果：

```yaml
# .github/workflows/ci.yml
name: ci
on: [push, pull_request]          # 什么时候触发

jobs:
  build-and-test:                 # 作业一：本机编译 + 单元测试
    runs-on: ubuntu-latest        # GitHub 免费提供的干净虚拟机
    steps:
      - uses: actions/checkout@v4                       # 拉取代码
      - name: 配置
        run: cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
      - name: 编译（-Werror 让警告直接挂 CI）
        run: cmake --build build -j -- CFLAGS+=-Werror
      - name: 单元测试
        run: ctest --test-dir build --output-on-failure

  cross-compile:                  # 作业二：交叉编译验证（只编不跑）
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - name: 安装 aarch64 工具链
        run: sudo apt-get update && sudo apt-get install -y gcc-aarch64-linux-gnu
      - name: 交叉编译
        run: |
          cmake -S . -B build-arm64 \
                -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu.cmake \
                -DBUILD_TESTING=OFF
          cmake --build build-arm64 -j
      - name: 验证产物架构
        run: file build-arm64/temperature_monitor | grep -q aarch64

  static-analysis:                # 作业三：静态分析
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - name: 安装 cppcheck
        run: sudo apt-get update && sudo apt-get install -y cppcheck
      - name: cppcheck（--error-exitcode 让发现问题时作业失败）
        run: cppcheck --enable=warning,portability --std=c11 \
                      --error-exitcode=1 -Iinclude src/
```

要点：三个 job **并行**跑、相互独立；任何一步命令退出码非 0，该 job 标红、PR 页面直接可见。这就是 CTest "exit code 即结果"约定的价值延伸——整条 CI 链都靠退出码通信。

### 9.3 嵌入式项目 CI 能做/不能做什么

| 能力 | 可行性 | 说明 |
|------|--------|------|
| 宿主机编译 + 纯逻辑单元测试 | 强烈推荐 | 收益最大、成本最低 |
| 交叉编译验证（只编不跑） | 强烈推荐 | 守住"arm 编得过"底线，apt 直接装工具链 |
| cppcheck 静态分析 | 推荐 | 零配置上手，抓空指针/越界/资源泄漏类问题 |
| clang-tidy | 推荐 | 靠 compile_commands.json 驱动：`clang-tidy -p build src/*.c`，检查项更现代（可查 bugprone-*、cert-* 系列） |
| QEMU 用户态跑 arm 测试 | 进阶 | `qemu-aarch64 -L /usr/aarch64-linux-gnu ./test_xxx`，能在 CI 里真跑 arm 二进制，验证字节序/字长相关逻辑 |
| 真机硬件测试 | 需自建 | GitHub 云端机器没有你的板子；大厂做法是自托管 runner 接实验室板架（HIL 测试），个人项目一般到 QEMU 为止 |

---

## 十、常见坑与排错总表

按"现象 → 根因 → 解法"组织，前三条能解决日常 80% 的问题：

| # | 现象 | 根因 | 解法 |
|---|------|------|------|
| 1 | 改了配置（编译器/toolchain/option 默认值）不生效 | 缓存变量已存在，`set(... CACHE)` 不覆盖旧值 | `-D` 显式覆盖；换编译器/toolchain 必须删 build 目录 |
| 2 | 各种无法解释的构建异常 | 缓存与当前意图不一致（历史 configure 残留） | `rm -rf build` 重新 configure（成本极低，别犹豫） |
| 3 | `undefined reference` 但库明明链了 | 链接顺序：手写 `-lfoo` 字符串或用了全局 `link_libraries`，被依赖的库排在了引用者前面 | 用 target 名链接，CMake 按依赖图自动排序；静态库互相循环引用时考虑合并或（3.24+）`$<LINK_GROUP:RESCAN,a,b>` |
| 4 | `Could not find package Xxx` | 库没装 / Config 文件不在搜索路径 / 交叉编译时被 MODE_PACKAGE 挡在 sysroot 外 | 装 dev 包；`-DCMAKE_PREFIX_PATH=/opt/xxx` 指路；交叉编译时把库装进 sysroot |
| 5 | 头文件找不到，但另一个 target 能找到 | 传播语义：提供方用了 PRIVATE | 头文件出现在公开 .h 里就改 PUBLIC（见 2.3） |
| 6 | in-source 构建污染后 out-of-source 也开始报错 | 源码目录里的 CMakeCache.txt 抢先被读到 | 删源码目录下 CMakeCache.txt 和 CMakeFiles/ |
| 7 | 交叉编译产物是 x86 | toolchain 没在首次 configure 传入 | 新 build 目录 + `-DCMAKE_TOOLCHAIN_FILE` |
| 8 | 交叉链接报 "skipping incompatible" | find 命令搜到宿主机的库 | 检查 `CMAKE_FIND_ROOT_PATH` 与四条 `MODE_*`（见 6.3） |
| 9 | 编译无优化也无 -g | `CMAKE_BUILD_TYPE` 为空（默认） | 显式传，或 CMakeLists 里兜底（见 3.3） |
| 10 | clangd 满屏红色波浪线 | 找不到 compile_commands.json | `CMAKE_EXPORT_COMPILE_COMMANDS=ON` + 软链到根目录 |
| 11 | `add_test` 写了但 ctest 找不到测试 | `enable_testing()` 缺失或位置太晚 | 顶层 CMakeLists 早期调用 |
| 12 | 改 .h 后依赖它的 .c 没重编 | 基本不会发生（自动依赖）；若发生多半是该头文件是 configure 阶段生成的且路径没进 target | 检查生成文件是否用 `configure_file` 并正确加入 include 路径 |
| 13 | `No rule to make target 'xxx.c'` | CMakeLists 里列的源文件改名/删除了，Makefile 还是旧的 | 重新 configure（通常自动；缓存异常时手动） |

---

## 十一、面试高频问答

**Q1：CMake 和 Make 是什么关系？CMake 是构建系统吗？**
严格说不是。Make/Ninja 是构建系统（按依赖图执行编译命令）；CMake 是**构建系统生成器**：configure 阶段解释 CMakeLists.txt 并探测环境，generate 阶段产出 Makefile/build.ninja，实际构建仍由 make/ninja 执行。所以 `cmake --build build` 只是对底层工具的统一封装。

**Q2：PRIVATE/PUBLIC/INTERFACE 的区别？底层怎么实现的？**
回答分两层。语义层：设 A 链接 B，B 的某项设置——PRIVATE 只 B 自己用；INTERFACE 只给使用者 A 用；PUBLIC 两者都用。判断标准是"该依赖是否出现在 B 的公开头文件里"。实现层：每个 target 有两套属性（如 `INCLUDE_DIRECTORIES` 与 `INTERFACE_INCLUDE_DIRECTORIES`），关键字决定写入哪套；链接时 CMake 把被依赖方的 `INTERFACE_*` 内容沿依赖图传递合并到使用者的自用属性里。加分项：静态库的 PRIVATE 链接依赖仍会以 `$<LINK_ONLY:>` 形式传播到最终链接命令，因为静态库自身不做链接。

**Q3：为什么现代 CMake 反对 `include_directories()` 这类全局命令？**
全局命令按"目录 + 出现位置"隐式作用于之后创建的所有 target，影响面不可推理，且无法表达"我用"与"用我的人也要用"的区别；`target_*` 命令把设置绑定到明确的 target 并用传播关键字显式声明扩散范围，依赖关系成为可分析的图。

**Q4：普通变量和缓存变量的区别？为什么改了 CMakeLists 里的默认值不生效？**
普通变量存在于单次 configure 的目录作用域内；缓存变量持久化在 CMakeCache.txt，`-D` 就是写缓存。`set(... CACHE ...)` 仅在缓存无此条目时生效，已有旧值时静默跳过——所以改默认值要么 `-D` 覆盖要么删缓存。同名时普通变量遮蔽缓存变量。

**Q5：CMAKE_BUILD_TYPE 有哪些？不设会怎样？**
Debug（-g）、Release（-O3 -DNDEBUG）、RelWithDebInfo（-O2 -g -DNDEBUG）、MinSizeRel（-Os -DNDEBUG）。不设则为空串，**没有任何优化和调试标志**——这是常见事故点。嵌入式发布推荐 RelWithDebInfo：保留调试信息便于分析 core dump，部署前可另行 strip（符号可存档用于 addr2line）。

**Q6：交叉编译时 CMAKE_FIND_ROOT_PATH_MODE_PROGRAM 为什么是 NEVER，而 LIBRARY/INCLUDE 是 ONLY？**
构建期需要**运行**的程序必须是宿主机架构 → 只搜宿主路径（NEVER 进 root path）；要**链接/包含**进产物的库和头必须是目标机架构 → 只搜 sysroot（ONLY）。配错的典型后果是链接到宿主机 x86 库，报 incompatible。

**Q7：为什么链接 pthread 推荐 `Threads::Threads` 而不是 `-lpthread`？**
`-pthread` 是编译器开关，同时影响编译（定义 `_REENTRANT` 等）和链接，语义上是"启用线程支持"而非"链一个库"；且部分平台（musl、新版 glibc）线程实现并到 libc，没有独立 libpthread。`find_package(Threads)` 用试编译探测出当前平台的正确做法，并通过导入 target 的使用要求同时传播编译与链接设置。

**Q8：CTest 和 Unity（或 gtest）是什么关系？**
互补不重叠。Unity/gtest 是测试**框架**：提供断言宏、组织用例、生成报告，活在测试进程内部。CTest 是测试**运行器**：登记若干"命令 + 期望退出码 0"的条目，负责批量执行、并行、超时、过滤。`add_test` 登记的可以是任何可执行，包括 shell 脚本。

**Q9：嵌入式代码怎么做单元测试？代码跑在板子上，宿主机测有意义吗？**
把代码分成硬件 IO 层与纯逻辑层：解析、状态机、算法在宿主机测（输入输出都是内存数据，注意规避字长/字节序假设，必要时用 QEMU 用户态补测目标架构）；IO 层收敛成薄接口，测试时链接 fake 实现（链接期替换，C 语言版依赖注入）；真实硬件交互留给板上集成测试。单元测试把"改-编-烧-看串口"的分钟级循环压缩到秒级。

**Q10：静态库链接顺序为什么重要？CMake 怎么处理？**
单遍扫描的链接器（GNU ld）处理静态库时只提取"当前有未解决符号引用"的成员，所以引用者必须排在被引用库之前。CMake 用 `target_link_libraries` 构建依赖图并自动拓扑排序生成正确顺序；循环依赖时会重复列出库（默认重复两次），3.24+ 可用 `$<LINK_GROUP:RESCAN,...>`（对应 ld 的 `--start-group/--end-group`）。手写 Makefile 时这就是 `LDLIBS` 必须放在 `$(OBJ)` 之后的原因。

---

## 十二、自测题

> 先自己作答，再翻到下面的参考答案。

**T1.** `cmake -S . -B build` 和 `cmake --build build` 各自发生了什么？`message()` 的输出会出现在哪条命令里？

**T2.** 库 `net` 的公开头文件 `net.h` 里 `#include <openssl/ssl.h>` 并在结构体里用了 `SSL_CTX*`；它的 `net.c` 里另外用了 zlib（头文件里没出现）。写出 `net` 对 OpenSSL 和 ZLIB 两个依赖各应使用的传播关键字，并说明理由。

**T3.** 同事说："我把 CMakeLists.txt 里的 `set(ENABLE_LOG ON CACHE BOOL "")` 改成了 OFF，重新跑了 cmake，日志还是开着。" 解释原因并给出两种解法。

**T4.** 一个项目 configure 时没传 `CMAKE_BUILD_TYPE`，用 gdb 调试发现单步乱跳、变量 optimized out 都没有，但性能也不行。解释现象并给出修复。

**T5.** 写出一个针对 `arm-linux-gnueabihf` 工具链、sysroot 在 `/opt/rootfs` 的最小 toolchain 文件（含四条 find 搜索策略），并说明为什么它必须在首次 configure 时传入。

**T6.** `target_link_libraries(app PRIVATE pthread)` 在你的 Ubuntu 上能编译运行。指出这种写法的两个隐患和正确写法。

**T7.** CTest 判断一个测试通过/失败的唯一依据是什么？这个设计带来了什么好处？

**T8.** `app_config.c` 里的 `parse_integer` 是 static 函数，你想为它补充针对 `INT_MAX` 边界的测试。给出至少两种可行方案并比较优劣。

**T9.** CI 中交叉编译作业只做了 `cmake --build`，没有跑测试。这个作业的价值是什么？如果想在 CI 上真的运行 arm 架构的测试二进制，有什么办法？

**T10.** 链接时报 `undefined reference to 'moving_avg_push'`，该符号在 `libmath_utils.a` 里，且链接命令行上确实出现了这个库。给出至少两种可能原因及排查手段。

---

### 参考答案

**T1.** 第一条执行 configure（解释执行 CMakeLists.txt、编译器探测与试编译、写 CMakeCache.txt）+ generate（生成 Makefile/build.ninja，生成器表达式此时求值）；第二条只是转手调用底层构建工具执行真正的编译链接。`message()` 属于 configure 阶段脚本执行，输出出现在第一条命令里。

**T2.** OpenSSL 用 `PUBLIC`：`SSL_CTX*` 出现在公开头文件里，任何 include `net.h` 的使用者编译时都需要 OpenSSL 的头文件路径，因此使用要求必须传播。ZLIB 用 `PRIVATE`：纯实现细节，使用者不需要 zlib 的头和宏（作为静态库时 `-lz` 的链接需求仍会经 `$<LINK_ONLY:>` 传到最终链接，这不影响 PRIVATE 的选择）。

**T3.** 原因：`set(... CACHE ...)` 只在缓存中不存在该条目时写入；缓存里已有 ON，改源码里的默认值被跳过。解法一：`cmake -B build -DENABLE_LOG=OFF` 显式覆盖缓存；解法二：删除 build 目录（或 CMakeCache.txt 里该条目）后重新 configure。补充：`set(... CACHE ... FORCE)` 可强制覆盖，但会剥夺用户在命令行配置的能力，一般不推荐用于用户开关。

**T4.** `CMAKE_BUILD_TYPE` 为空时 CMake 不添加任何优化或调试标志，但编译器自身默认 `-O0` 也无 `-g`：没有调试信息（gdb 表现差），也没有优化（性能差）。"单步乱跳"更常见于误用了别的构建目录（如之前的 Release 目录）。修复：`cmake -B build -DCMAKE_BUILD_TYPE=Debug` 重新 configure，或项目里加兜底默认值（见 3.3）。

**T5.**
```cmake
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_C_COMPILER arm-linux-gnueabihf-gcc)
set(CMAKE_SYSROOT /opt/rootfs)
set(CMAKE_FIND_ROOT_PATH /opt/rootfs)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
```
必须首次传入的原因：configure 一开始就做编译器 ABI 探测并把结果（编译器路径、sizeof、特性）写入缓存；事后更换 toolchain 会造成缓存新旧混杂，CMake 明确要求换工具链用新 build 目录。

**T6.** 隐患一：`pthread` 被当作裸链接名 `-lpthread`，缺少编译阶段的 `-pthread` 效果（`_REENTRANT` 等宏），个别平台上与线程相关的库函数行为可能不正确；隐患二：可移植性——musl、Android、glibc 2.34+ 等平台没有独立 libpthread，硬编码可能失败。正确写法：`set(THREADS_PREFER_PTHREAD_FLAG ON)` + `find_package(Threads REQUIRED)` + `target_link_libraries(app PRIVATE Threads::Threads)`。

**T7.** 唯一依据是被登记命令的**退出码**（0 过，非 0 挂；另可配 `PASS_REGULAR_EXPRESSION` 等属性做输出匹配，但默认就是退出码）。好处：与语言和框架彻底解耦——Unity 可执行、shell 脚本、python 脚本都能登记为测试；也正因如此整条 CI 链（ctest → cmake → shell → Actions）都用同一种退出码语义串联。

**T8.** 方案一：通过公开接口 `app_config_load` 测——构造 `interval_ms=2147483647` 等配置内容（本例中会先撞上 3600000 的业务上限，能覆盖范围检查但覆盖不到 `strtol` 的 `LONG/INT` 边界细节）；优点是测真实契约、不动源码，缺点是某些内部分支难以到达。方案二：把 `parse_integer` 提升到独立编译单元（如 `config_parse.c/h`，去掉 static），直接对它写 `INT_MAX`、`INT_MAX+1`、前导空格、`errno==ERANGE` 等用例；优点是覆盖精确、逻辑获得复用性，缺点是改动了源码结构（通常是值得的）。方案三（应急）：测试文件 `#include "app_config.c"` 获得 static 可见性；缺点是符号冲突风险、耦合实现细节，仅适合遗留代码过渡。

**T9.** 价值：持续保证"目标架构编得过"——能在提交当下抓出 x86 特有假设（字长、对齐、平台头文件）导致的交叉编译失败，避免临近出镜像才发现；配合 `file ... | grep aarch64` 还验证了 toolchain 配置本身。要真的运行 arm 测试：用 QEMU 用户态模拟（`qemu-aarch64 -L /usr/aarch64-linux-gnu ./test_xxx`），或注册 CMAKE_CROSSCOMPILING_EMULATOR 让 ctest 自动经 QEMU 运行；更进一步是自托管 runner 连接真实板卡（HIL）。

**T10.** 可能一：**链接顺序**——`libmath_utils.a` 出现在引用它的目标文件/库**之前**，单遍链接器已经扫过它；排查：看完整链接命令行的相对顺序；修复：用 target 依赖而非手拼 `-l` 字符串，让 CMake 排序。可能二：**架构不匹配**——库是 x86 的、目标是 arm（或相反），链接器 skip 掉了它；排查：`file libmath_utils.a` 的成员或链接器的 "skipping incompatible" 警告。可能三：**库是旧的**——源码里刚加的函数没重新进库（构建目录缓存异常或者链接了系统里安装的旧版本）；排查：`nm libmath_utils.a | grep moving_avg_push` 确认符号是否真在；`-L` 路径是否指向了旧安装。可能四（C++ 混编场景）：name mangling——C++ 调 C 没加 `extern "C"`；排查：`nm` 看符号是否被修饰。
