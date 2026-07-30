# C++ 两周学习指南：嵌入式 Linux 应用方向

> 适用对象：已经了解 C/C++ 基本语法，能够阅读简单程序，准备使用 AI 辅助编写代码，并负责代码审查、测试、交叉编译和开发板集成。
>
> 建议标准：先使用 C++17。真正接入开发板前，必须确认 SDK 交叉编译器、标准库和编译选项是否支持所用特性。

---

## 1. 两周后的目标

这两周不是为了“学完 C++”，也不要求从空文件默写完整项目。目标是让你具备下面这些能力：

1. 能读懂一个由 `.hpp` 和 `.cpp` 组成的小型 C++ 项目。
2. 能判断对象、指针、文件描述符和线程分别由谁拥有、何时释放。
3. 能审查 AI 生成代码中的越界、悬空、泄漏、重复释放、死锁和无法退出等问题。
4. 能使用 RAII、`std::vector`、`std::string`、`std::unique_ptr` 等现代 C++ 工具组织代码。
5. 能理解 C++ 如何包装 Linux 的 `open/read/write/close` 等 C 接口。
6. 能编译、测试、制造异常，并依据警告、Sanitizer 和调试结果验收代码。
7. 能看懂多文件 Makefile，并知道以后怎样替换成交叉编译器。
8. 能与 AI 按“需求 → 接口 → 实现 → diff 审查 → 测试 → 提交”的方式协作。

两周结束时，你不必做到“完全不用 AI 写代码”，但至少应该能够：

- 独立修改 5～20 行局部逻辑。
- 增加日志、返回值检查和测试用例。
- 解释一个类的职责与资源生命周期。
- 看懂一条编译或链接错误。
- 说明一段多线程代码为什么安全或不安全。
- 拒绝一份虽然能运行、但无法可靠退出或缺少边界检查的 AI 代码。

---

## 2. 学习边界

### 2.1 两周内必须掌握

- 值、指针、引用和 `const` 的接口语义。
- `std::string`、`std::array`、`std::vector`、`std::deque`、`std::unordered_map`。
- 类、构造函数、析构函数、成员初始化和 `const` 成员函数。
- 对象生命周期、RAII、Rule of Zero、复制与移动。
- `std::unique_ptr`，了解 `std::shared_ptr` 与 `std::weak_ptr`。
- Lambda、简单回调、`std::optional`。
- `std::thread`、`std::mutex`、`std::condition_variable`、`std::atomic<bool>`。
- C++ 包装 Linux fd、短读写、`EINTR`、阻塞和超时的基本概念。
- `.hpp/.cpp` 分离、多文件构建、Makefile 和交叉编译的基本关系。
- AI 代码审查与异常测试方法。

### 2.2 两周内只要求能看懂

- 简单函数模板和类模板。
- 接口类、纯虚函数、虚析构函数和 `override`。
- `std::error_code` 的用途。
- C 与 C++ 混合调用、`extern "C"` 和 C 回调的基本边界。
- CMake 的用途。

### 2.3 暂时延后

- 高级模板、模板元编程、Concepts。
- 复杂继承、菱形继承、复杂运算符重载。
- 自己实现字符串、容器或智能指针。
- C++20 Ranges、协程和模块。
- 设计模式大全。
- 为了“优化”而过早使用复杂技巧。

原来的 [C++知识大全.md](./C++知识大全.md) 保留为速查资料，不建议按顺序重新通读。

---

## 3. 每天的固定学习流程

每天建议投入 1.5～2 小时：

1. **阅读 20～30 分钟**：理解当天概念和本章短例子。
2. **预测 10 分钟**：运行前写下输出、所有权和失败行为。
3. **AI 生成或修改 20～30 分钟**：一次只处理一个模块或一个功能。
4. **人工审查 20～30 分钟**：只看 diff，逐项检查生命周期、边界和错误路径。
5. **编译测试 20～30 分钟**：至少覆盖一个正常场景和两个异常场景。
6. **复盘 10 分钟**：记录今天发现的一个风险、一个工具证据和一个仍不确定的问题。

不要用下面这种提示词：

```text
帮我写一个完整的嵌入式 Linux 项目。
```

更好的做法是：

```text
先不要实现代码。

请为一个 C++17 配置解析模块设计接口。配置包含设备名、采样周期和端口。
要求：
1. 不使用第三方库；
2. 采样周期范围为 10～60000 ms；
3. 端口范围为 1～65535；
4. 必须区分文件不存在、字段缺失、格式错误和数值越界；
5. 说明对象所有权、失败行为和至少 8 个测试场景；
6. 等我确认接口后再实现 .cpp。
```

---

## 4. 编译环境与验证命令

### 4.1 普通调试构建

```bash
g++ -std=c++17 -O0 -g3 \
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
    -D_GLIBCXX_ASSERTIONS \
    example.cpp -o example
```

参数含义：

| 参数 | 作用 |
| --- | --- |
| `-std=c++17` | 使用 C++17 标准 |
| `-O0` | 暂时关闭优化，方便调试 |
| `-g3` | 生成调试信息 |
| `-Wall -Wextra -Wpedantic` | 打开常见警告 |
| `-Wconversion` | 提醒可能改变值的隐式转换 |
| `-Wshadow` | 提醒变量名遮蔽 |
| `-D_GLIBCXX_ASSERTIONS` | 为部分标准库操作增加运行期检查 |

“有警告但能运行”不能直接视为通过。应先理解警告，再决定是否修复或有理由地抑制。

### 4.2 内存与未定义行为检查

```bash
g++ -std=c++17 -O1 -g3 \
    -Wall -Wextra -Wpedantic \
    -fsanitize=address,undefined \
    -fno-omit-frame-pointer \
    example.cpp -o example_asan

./example_asan
```

- AddressSanitizer（ASan）：检查越界、释放后使用、重复释放等问题。
- UndefinedBehaviorSanitizer（UBSan）：检查部分未定义行为。

目标板不一定带有 Sanitizer 运行库，因此通常先在开发机完成检查，再交叉编译上板。

### 4.3 线程程序

```bash
g++ -std=c++17 -O0 -g3 \
    -Wall -Wextra -Wpedantic -Wconversion \
    -pthread queue.cpp -o queue
```

主机支持时，可以单独使用 ThreadSanitizer：

```bash
g++ -std=c++17 -O1 -g3 \
    -fsanitize=thread -pthread \
    queue.cpp -o queue_tsan
```

ASan 和 TSan 不要放进同一次构建。

### 4.4 接入 SDK 前必须确认

```bash
<cross-g++> --version
<cross-g++> -print-sysroot
<cross-g++> -dumpmachine
```

还要确认：

- SDK 是否启用了异常和 RTTI。
- 板端是否包含匹配版本的 `libstdc++.so`。
- 编译器是否完整支持 C++17 标准库。
- SDK 使用的 ABI、架构、浮点和链接选项。
- 应用应该独立构建，还是必须进入 SDK 总 Makefile。

如果 SDK、板级代码或文档属于实验室内部资料，先确认保密和 AI 使用规则。不要把完整 SDK、密钥、账号、内部地址或未经脱敏的日志上传到公共 AI；优先提供最小必要接口、编译错误和脱敏代码片段，或者使用实验室允许的本地工具。

---

## 5. 十四天路线总览

| 天数 | 主题 | 当日产出 |
| ---: | --- | --- |
| Day 1 | 项目构建、声明与定义 | 三文件小程序，能区分编译/链接/运行错误 |
| Day 2 | 类型、指针、引用、`const` | 接口参数审查表与解析例子 |
| Day 3 | `string`、容器和边界 | 有容量上限的读数集合 |
| Day 4 | 类、构造析构、RAII | 能解释一个资源类的完整生命周期 |
| Day 5 | 所有权与智能指针 | 一张对象所有权图 |
| Day 6 | 复制、移动、Rule of Zero | move-only 资源类审查记录 |
| Day 7 | 第一周综合复盘 | `DeviceConfigLoader` 需求、接口、测试和审查报告 |
| Day 8 | Lambda、接口和依赖注入 | `FakeSensor` 可替换真实输入 |
| Day 9 | 错误处理和输入校验 | 至少 8 个正常/异常解析测试 |
| Day 10 | 线程、锁和退出协议 | 可确定停止并 `join` 的后台任务 |
| Day 11 | 条件变量与有界队列 | 支持关闭和排空的队列 |
| Day 12 | Linux fd、C API 与协议边界 | RAII fd + 短读写审查 |
| Day 13 | 多文件 Makefile 与交叉编译 | 可一条命令构建的小项目 |
| Day 14 | 综合审查 | 模拟设备采集器骨架与验收报告 |

---

## 6. 从 C 过渡到现代 C++ 的关键差异

### 6.1 初始化和定宽整数

嵌入式协议字段优先使用 `<cstdint>` 中的定宽整数：

```cpp
#include <cstdint>

std::uint8_t command{0};
std::uint16_t payload_length{0};
std::uint32_t sequence{0};
```

使用 `{}` 初始化可以避免部分窄化转换：

```cpp
int normal = 3.9;   // 可以编译，但值变成 3，严格警告下会提示
// int checked{3.9}; // 编译错误：列表初始化拒绝窄化
```

注意：定宽类型适合协议和文件格式，但容器大小、内存长度通常使用 `std::size_t`。

### 6.2 值、引用和指针表达接口语义

| 写法 | 常见含义 | 是否可空 | 是否拥有对象 |
| --- | --- | --- | --- |
| `T value` | 传入副本或接收小对象 | 否 | 参数内部拥有副本 |
| `const T& value` | 只读借用，避免大对象复制 | 否 | 否 |
| `T& value` | 可修改借用或输出参数 | 否 | 否 |
| `const T* value` | 可空的只读借用 | 是 | 通常否 |
| `T* value` | 可空的可修改借用 | 是 | 需要文档说明 |
| `std::unique_ptr<T>` | 转移唯一所有权 | 可以为空 | 是 |

示例：

```cpp
bool set_device_name(const std::string& name); // 只读借用
void update_config(DeviceConfig& config);      // 修改调用者对象
const Sensor* find_sensor(int id);             // 找不到时返回 nullptr
void install(std::unique_ptr<Driver> driver);  // 接管所有权
```

审查 AI 代码时要问：

- 这个指针是否允许为空？
- 这个函数会不会保存引用或指针？
- 被引用对象能够活到什么时候？
- 参数是否真的需要复制？
- `T*` 到底是借用还是转移所有权？

### 6.3 `const` 的三种常见位置

```cpp
const int* p1 = nullptr; // 不能通过 p1 修改它指向的 int
int* const p2 = nullptr; // p2 自身不能改指向；这里只是语法展示

class Device {
public:
    int id() const noexcept { return id_; } // 不修改可观察状态

private:
    int id_{0};
};
```

不要把 `const` 当成装饰。它是在接口层表达“这个操作不会修改对象”的契约。

### 6.4 `std::string_view` 的生命周期风险

`std::string_view` 只观察字符，不拥有字符。下面的函数返回悬空视图：

```cpp
// 危险示例：不要这样写。
std::string_view bad_name() {                //在string_name下不能返回局部变量
    std::string name = "sensor";
    return name; // name 在函数结束时销毁
}
```

如果不确定被观察字符串的生命周期，先使用拥有数据的 `std::string`。

---

## 7. 示例一：安全的整数解析

这个例子演示 `std::string_view`、`std::optional`、定宽整数和完整输入校验。

```cpp
#include <charconv>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string_view>
#include <system_error>

// 成功时返回端口号，失败时返回 std::nullopt。
// string_view 只在函数调用期间使用，不会被保存，因此不会悬空。
std::optional<std::uint16_t>
parse_port(std::string_view text) noexcept {
    if (text.empty()) {
        return std::nullopt;
    }

    unsigned int value{0};
    const char* const begin = text.data();         //迭代器开头
    const char* const end = begin + text.size();   //迭代器结尾

    const auto result = std::from_chars(begin, end, value);  //字符串转int类型

    // 必须同时检查：
    // 1. 转换是否报错；
    // 2. 是否完整消费输入，避免把 "80abc" 接受为 80；
    // 3. 业务范围是否合法。
    if (result.ec != std::errc{} ||
        result.ptr != end ||
        value == 0U ||
        value > 65535U) {
        return std::nullopt;
    }

    return static_cast<std::uint16_t>(value);    //将int转化为无符号16位整型并返回
}

int main() {
    for (const std::string_view input :
         {"8080", "0", "65536", "80abc", ""}) {
        const auto port = parse_port(input);

        if (port) {
            std::cout << input << " -> " << *port << '\n';
        } else {
            std::cout << input << " -> invalid\n";
        }
    }
}
```

运行前先预测五个输入分别会输出什么。

只有8080会转化成功，其余的一般触发了转化失败的条件，最终invalid

审查任务：

1. 为什么这里不用 `std::stoi()`？
2. 如果调用者需要知道具体错误原因，`optional` 是否还够用？
3. 如果允许端口前后有空格，应该在哪一层处理？
4. AI 是否错误地接受了 `"12abc"`？
5. 是否测试了空输入、最小值、最大值和越界值？

---

## 8. 容器、边界与长期运行

### 8.1 常用容器如何选择

| 容器 | 适合场景 | 需要警惕 |
| --- | --- | --- |
| `std::array<T, N>` | 编译期固定容量的缓冲区 | `operator[]` 不检查越界 |
| `std::vector<T>` | 连续、动态长度的数据 | 扩容会使旧指针/引用/迭代器失效 |
| `std::deque<T>` | 两端操作、阻塞队列底层存储 | 仍需明确容量上限 |
| `std::unordered_map<K,V>` | 按 ID 快速查设备状态 | `operator[]` 会在键不存在时插入 |
| `std::queue<T>` | FIFO 语义 | 默认没有容量上限 |

嵌入式 Linux 并不是完全不能动态分配内存，但长期运行服务必须回答：

- 容器最大可能增长到多少？
- 输入速度高于处理速度时怎么办？
- 队列满时阻塞、丢弃旧数据、丢弃新数据，还是返回错误？
- 是否在循环中持续制造无意义的临时对象？

### 8.2 `vector` 的失效问题

```cpp
std::vector<int> values{1, 2, 3};
int* first = &values.front();

values.push_back(4); // 可能触发扩容
//vector容器属于是扩容的话，会导致原迭代器失效，复制到新的空间里面去
// first 可能已经悬空，不能继续解引用。
```

如果能够提前估计容量，可以使用 `reserve()` 减少扩容次数，但不能把它当成永久有效性保证。

### 8.3 查询 map 时避免意外插入

```cpp
std::unordered_map<int, int> states;

// states[42] 会在 42 不存在时插入默认值 0。
const auto it = states.find(42);
if (it != states.end()) {
    // 只在确实存在时读取。
    std::cout << it->second << '\n';
}
```

### 8.4 边界访问

- `vector[index]` 和 `array[index]` 不检查越界。
- array是有固定大小的容器，编译期就确定了大小
- `vector.at(index)` 会检查边界并在错误时抛出异常。
- 如果 SDK 禁用异常，不应依赖 `at()` 作为产品错误处理；应先显式检查索引。
- `container.size() - 1` 在空容器时会发生无符号下溢。

---

## 9. 类、生命周期与 RAII

### 9.1 类的核心不是“把变量放进去”

一个有价值的类应该维护清晰的不变量。例如：

- `Port` 对象一旦构造成功，其数值一定在 1～65535。
- `UniqueFd` 要么持有一个有效 fd，要么保存 `-1`。
- `BoundedQueue` 的元素数量永远不超过容量。

类的构造函数建立不变量，成员函数保持不变量，析构函数释放资源。

### 9.2 RAII

RAII（Resource Acquisition Is Initialization）表示：

> 对象在构造时获得资源，在析构时释放资源。

资源不仅是内存，还包括：

- 文件描述符
- `FILE*`
- Socket
- 互斥锁
- 线程
- `mmap` 映射
- 第三方库句柄

RAII 的价值在失败路径上最明显：函数中途 `return` 或发生异常时，局部对象仍然会析构。

### 9.3 Rule of Zero

优先让标准库成员管理资源：

```cpp
class Packet {
public:
    explicit Packet(std::size_t size) : data_(size) {}
       // explicit关键字是防止隐式转换   noexcept指定函数不会抛出异常
    std::uint8_t* data() noexcept { return data_.data(); }
    const std::uint8_t* data() const noexcept { return data_.data(); }
    std::size_t size() const noexcept { return data_.size(); }

private:
    std::vector<std::uint8_t> data_;    //rall的体现在成员变量是vector容器，构造初始化，析构函数释放资源
};
```

`Packet` 没有直接管理裸内存，因此通常不需要自己写析构、复制或移动操作。这就是 Rule of Zero。

不要为了学习而在业务项目里重复实现 `MyString`、`Vector` 或智能指针。

---

## 10. 示例二：Linux fd 的 RAII 包装

这是本指南最重要的例子之一。它把 C++ 所有权与 Linux 文件描述符结合起来。

```cpp
#include <array>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <iostream>
#include <unistd.h>
#include <utility>

class UniqueFd {
public:
    // 构造后接管 fd 所有权；-1 表示当前没有资源。
    explicit UniqueFd(int fd = -1) noexcept : fd_(fd) {} 
        //防止隐式转换，不抛异常，列表初始化，参数默认是-1
    ~UniqueFd() {
        reset();   //关闭文件
    }

    // 同一个 fd 不能由两个对象同时拥有，因此禁止复制。
    UniqueFd(const UniqueFd&) = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;   //禁止复制，防止运算符复制写法

    // 移动表示转移所有权。原对象移动后变成 -1。
    UniqueFd(UniqueFd&& other) noexcept
        : fd_(std::exchange(other.fd_, -1)) {}  //其实就是交换二者的成员变量

    UniqueFd& operator=(UniqueFd&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }   //关闭自身的成员变量，变为默认值，然后接管别的成员变量

    // 临时借用 fd，不转移所有权。
    [[nodiscard]] int get() const noexcept {
        return fd_;
    }  // [[nodiscard]]表示必须要有返回值

    [[nodiscard]] explicit operator bool() const noexcept {
        return fd_ >= 0;
    }

    // 放弃所有权，不关闭 fd；调用者从此负责关闭。
    [[nodiscard]] int release() noexcept {
        return std::exchange(fd_, -1);
    }

    // 关闭旧 fd，并接管 new_fd。
    void reset(int new_fd = -1) noexcept {
        if (fd_ == new_fd) {
            return;
        }

        const int old_fd = std::exchange(fd_, new_fd);
        if (old_fd >= 0) {
            // 析构函数不能抛异常。产品代码可以按项目策略记录 close 错误，
            // 但不要在 Linux 上盲目重试 close(EINTR)，旧 fd 可能已经释放并复用。
            (void)::close(old_fd);
        }
    }

private:
    int fd_{-1};
};

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "usage: unique_fd <file>\n";
        return 1;
    }

    UniqueFd file{::open(argv[1], O_RDONLY | O_CLOEXEC)};
    if (!file) {
        std::perror("open");
        return 1;
    }

    std::array<char, 256> buffer{};

    for (;;) {
        const ssize_t count =
            ::read(file.get(), buffer.data(), buffer.size());

        if (count > 0) {
            std::cout.write(
                buffer.data(),
                static_cast<std::streamsize>(count));
        } else if (count == 0) {
            break; // EOF
        } else if (errno == EINTR) {
            continue; // 被信号中断，重新读
        } else {
            std::perror("read");
            return 1;
        }
    }
}    //读取数据放入buffer缓存区，然后自动关闭资源
```

四种接口语义必须分清：

| 接口 | 含义 |
| --- | --- |
| 构造函数 | 接管 fd 所有权 |
| `get()` | 临时借用，不转移所有权 |
| `release()` | 放弃所有权，交给调用者 |
| `reset()` | 关闭旧 fd，接管新 fd |

常见 AI 错误：

```cpp
if (fd) {      // 错误：fd 可能为 0，而 -1 转 bool 反而为 true
    close(fd);
}
```

正确有效条件是 `fd >= 0`。

还要检查：

- 是否错误复制资源对象，导致重复 `close()`。
- 是否把一个借用 fd 包装成拥有 fd，意外关闭别人的资源。
- 是否忽略 `EINTR`、`EAGAIN`、EOF 和短读写。
- 是否忘记 `O_CLOEXEC`，导致子进程继承不需要的 fd。
- 非阻塞 fd 返回 `EAGAIN` 后是否进入忙循环。

---

## 11. 所有权、智能指针与移动

### 11.1 所有权选择顺序

通常按下面顺序选择：

1. 优先使用普通值成员和栈对象。
2. 需要动态多态或可选拥有对象时，优先 `std::unique_ptr`。
3. 只有确实存在多个共同所有者时才使用 `std::shared_ptr`。
4. 观察共享对象但不延长生命周期时使用 `std::weak_ptr`。
5. 引用和裸指针通常表示非拥有关系，并应通过接口或注释说明生命周期。

`shared_ptr` 不是“更安全的默认选项”。它有引用计数成本，也可能形成循环引用，而且不会自动保护对象内部数据的线程安全。

### 11.2 接口与唯一所有权示例

```cpp
#include <iostream>
#include <memory>

class Sensor {
public:
    // 通过基类指针销毁派生对象时，基类必须有虚析构函数。
    virtual ~Sensor() = default;
    virtual int read() const = 0;
};

class FakeSensor final : public Sensor {
public:
    int read() const override {
        return 25;
    }
};

std::unique_ptr<Sensor> make_sensor() {
    return std::make_unique<FakeSensor>();
}

void print_reading(const Sensor& sensor) {
    std::cout << sensor.read() << '\n';
}

int main() {
    auto sensor = make_sensor();
    print_reading(*sensor);
}
```

这里的所有权关系是：

```text
main 中的 unique_ptr
        |
        +-- 独占一个 FakeSensor 对象

print_reading(const Sensor&)
        |
        +-- 调用期间只借用，不拥有对象
```

### 11.3 `std::move` 到底做什么

`std::move` 本身不移动数据。它只是把表达式转换成可以匹配移动操作的形式。

```cpp
std::string first = "device";
std::string second = std::move(first);
```

移动后：

- `first` 仍是有效对象，可以赋值和析构。
- `first` 的具体内容通常处于未指定状态，不能假定一定为空。
- 如果资源类允许移动，移动操作必须确保资源只有一个所有者。
- 不要随意写 `return std::move(local);`，它可能妨碍返回值优化。

### 11.4 Rule of Five 何时出现

如果类直接管理 fd、裸内存或其他独占资源，通常要明确：

- 析构函数
- 拷贝构造
- 拷贝赋值
- 移动构造
- 移动赋值

更好的目标通常是：

- 禁止复制；
- 正确支持移动；
- 或把资源交给已有 RAII 类型，从而回到 Rule of Zero。

---

## 12. 错误处理策略

不同错误适合不同表达方式：

| 场景 | 建议方式 |
| --- | --- |
| 值可能不存在，但不关心详细原因 | `std::optional<T>` |
| 需要精确错误原因 | 结果结构体或 `enum class` 错误码 |
| Linux 系统调用失败 | 立即保存 `errno`，再转换或向上传递 |
| SDK 支持异常且项目允许 | 在清晰边界内使用异常，并在应用边界捕获 |
| SDK 使用 `-fno-exceptions` | 明确返回值/结果类型，不使用 `throw` |
| 内部不变量被破坏 | 断言、错误日志，并修复程序逻辑 |

示例结果类型：

```cpp
enum class ParseError {
    None,
    EmptyInput,
    InvalidFormat,
    OutOfRange
};

struct ParseResult {
    ParseError error{ParseError::None};
    int value{0};

    [[nodiscard]] bool ok() const noexcept {
        return error == ParseError::None;
    }
};
```

错误处理审查问题：

- 调用者怎样知道失败？
- 是否只打印日志，却仍然返回成功？
- 是否在调用其他函数后才读取 `errno`？
- 失败后输出参数是否仍被错误使用？
- 是否使用空的 `catch (...) {}` 吞掉故障？
- 异常是否可能逃出析构函数、线程入口或 C 回调？
- 是否对不可恢复错误进行无限重试，形成忙循环？

---

## 13. Lambda、回调与接口解耦

Lambda 很适合短小的过滤、排序和事件回调：

```cpp
std::vector<int> readings{21, -999, 25, 28};

readings.erase(
    std::remove_if(
        readings.begin(),
        readings.end(),
        [](int value) { return value < -100; }),
    readings.end());
```

但异步保存 Lambda 时要特别关注捕获对象的生命周期：

```cpp
// 危险思路：回调可能在 local 销毁后执行。
std::function<void()> make_bad_callback() {
    std::string local = "temporary";
    return [&local] { std::cout << local << '\n'; };
}
```

审查时问：

- Lambda 是立即执行还是稍后执行？
- `[&]` 捕获的对象在执行时还活着吗？
- 回调是否可能跨线程？
- 注册后怎样取消？
- `std::function` 的类型擦除与可能分配是否可接受？

硬件输入最好通过接口解耦：

```cpp
class IFrameSource {
public:
    virtual ~IFrameSource() = default;
    virtual bool read(Frame& output) = 0;
};
```

先使用 `MockFrameSource` 在主机测试。将来接入开发板时，再替换为 `CanFrameSource` 或 `SerialFrameSource`，业务层不应跟着重写。

---

## 14. 线程、锁和退出协议

### 14.1 `std::thread` 的生命周期

一个仍然 `joinable()` 的 `std::thread` 在析构时会调用 `std::terminate()`。因此业务线程必须明确：

- 谁启动线程？
- 谁发出停止请求？
- 阻塞中的线程如何被唤醒？
- 谁执行 `join()`？
- 对象销毁时线程是否已经停止？

`detach()` 通常不能解决生命周期问题，反而容易让后台线程访问已经销毁的对象。

### 14.2 锁保护的是不变量

互斥锁不是“给某一个变量加锁”，而是保护一组共享状态之间的关系。例如队列的元素、大小、关闭状态必须由同一套同步规则保护。

避免在持锁期间执行：

- 文件或日志 I/O
- 网络和串口 I/O
- 长时间计算
- 不受控制的外部回调

这些操作可能让其他线程长时间无法取得锁。

### 14.3 `volatile` 不能替代线程同步

`volatile` 主要表达特殊内存访问语义，不提供线程间原子性和同步保证。简单停止标志可以使用 `std::atomic<bool>`，复杂共享状态仍然需要互斥锁等同步机制。

---

## 15. 示例三：支持关闭的有界队列

```cpp
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <iostream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>

template <typename T>
class BlockingQueue {
public:
    explicit BlockingQueue(std::size_t capacity)
        : capacity_(capacity) {
        if (capacity_ == 0U) {
            throw std::invalid_argument("capacity must be greater than zero");
        }
    }

    bool push(T value) {
        std::unique_lock<std::mutex> lock(mutex_);

        not_full_.wait(lock, [this] {
            return closed_ || queue_.size() < capacity_;
        });

        if (closed_) {
            return false;
        }

        queue_.push_back(std::move(value));

        // 先释放锁再通知，减少刚唤醒线程立即争锁的机会。
        lock.unlock();
        not_empty_.notify_one();
        return true;
    }

    std::optional<T> pop() {
        std::unique_lock<std::mutex> lock(mutex_);

        not_empty_.wait(lock, [this] {
            return closed_ || !queue_.empty();
        });

        // 关闭且已经排空：通知调用者结束消费。
        if (queue_.empty()) {
            return std::nullopt;
        }

        T value = std::move(queue_.front());
        queue_.pop_front();

        lock.unlock();
        not_full_.notify_one();
        return value;
    }

    void close() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closed_ = true;
        }

        // 生产者和消费者都可能正在等待，因此全部唤醒。
        not_empty_.notify_all();
        not_full_.notify_all();
    }

private:
    const std::size_t capacity_;
    std::mutex mutex_;
    std::condition_variable not_empty_;
    std::condition_variable not_full_;
    std::deque<T> queue_;
    bool closed_{false};
};

int main() {
    BlockingQueue<int> queue{3};

    std::thread producer([&queue] {
        for (int value = 1; value <= 6; ++value) {
            if (!queue.push(value)) {
                return;
            }
        }
        queue.close();
    });

    std::thread consumer([&queue] {
        while (const auto value = queue.pop()) {
            std::cout << "consume " << *value << '\n';
        }
    });

    producer.join();
    consumer.join();
}
```

这个队列定义了清晰的关闭语义：

1. 关闭后不再接受新数据。
2. 已经进入队列的数据仍然可以消费。
3. 关闭且排空后，`pop()` 返回 `std::nullopt`。

必须审查的错误：

- 用 `if` 包围 `wait()`，没有处理虚假唤醒。
- 修改共享状态时没有使用同一把锁。
- `close()` 后没有 `notify_all()`。
- 队列没有容量上限。
- 持锁执行磁盘、网络或串口操作。
- 队列已经析构，仍有线程在 `wait()`。
- 一个普通 `bool` 在没有锁的情况下被多个线程读写。

如果 SDK 禁用异常，可以把构造时容量检查移到工厂函数，返回明确错误；不要直接照搬 `throw`。

---

## 16. Linux I/O 与 C++ 审查重点

### 16.1 一次调用不等于一次完整业务操作

- `read()` 可能只读到一部分数据。
- `write()` 可能只写入一部分数据。
- TCP 是字节流，没有业务消息边界。
- 串口可读只表示当前有一些字节，不表示完整帧已经到达。
- 非阻塞 I/O 可能返回 `EAGAIN/EWOULDBLOCK`。
- 系统调用可能被信号打断并返回 `EINTR`。

因此 AI 生成的下面代码通常不够可靠：

```cpp
const ssize_t count = ::read(fd, buffer, expected_size);
if (count > 0) {
    handle_complete_frame(buffer); // 错误地假定已经收到完整帧
}
```

正确做法通常是：

1. 将已收到的字节追加到受限缓冲区。
2. 检查是否至少包含帧头。
3. 解码并验证长度字段。
4. 等待完整帧。
5. 校验 CRC/校验和。
6. 取出一帧并保留后续字节。
7. 对超长或非法输入执行明确恢复策略。

### 16.2 不要直接序列化结构体

```cpp
struct FrameHeader {
    std::uint8_t type;
    std::uint32_t length;
};

// 不要直接 write(fd, &header, sizeof(header)) 作为跨平台协议。
```

原因包括：

- 编译器可能插入 padding。
- ARM 和 x86 的对齐行为可能不同。
- 多字节整数存在字节序问题。
- 不同编译选项或 ABI 可能改变布局。

协议应逐字段编码、解码，并显式处理字节序和范围。

### 16.3 C API 和所有权边界

- C API 返回的资源由哪个函数释放，必须查文档。
- `malloc()` 必须配对 `free()`，不能配对 `delete`。
- `new[]` 必须配对 `delete[]`，但业务代码优先用标准容器。
- `FILE*` 和它的底层 fd 不应同时被两个 RAII 对象拥有。
- 传给 C API 的 `vector.data()`、`string.c_str()` 只在缓冲区仍有效时可用。
- C 回调常使用静态函数和 `void* context` 转回 C++ 对象。
- 异常不能穿过 C ABI 边界。
- `extern "C"` 只解决链接名，不自动解决内存、线程和所有权问题。

### 16.4 信号处理边界

传统信号处理函数中不要调用 `std::cout`、加互斥锁、分配内存或执行复杂对象操作。通常只修改 `volatile sig_atomic_t` 标志，或者在服务架构中使用 `signalfd` 把信号纳入事件循环。

---

## 17. 工程结构和 Makefile

### 17.1 推荐的小项目结构

```text
device-agent/
├── Makefile
├── include/
│   ├── config.hpp
│   ├── frame.hpp
│   └── frame_source.hpp
├── src/
│   ├── config.cpp
│   ├── frame_parser.cpp
│   └── main.cpp
├── tests/
├── config/
└── README.md
```

职责原则：

- 头文件只暴露调用者真正需要的接口。
- 不在头文件中写 `using namespace std;`。
- 避免在头文件中定义非 `inline` 的普通函数或全局变量。
- 一个模块尽量只有一个主要职责。
- `main.cpp` 负责参数、对象组装、启动、停止和退出码，不堆积全部业务逻辑。

### 17.2 最小多文件 Makefile

```makefile
CXX ?= g++
CPPFLAGS += -Iinclude
CXXFLAGS ?= -std=c++17 -O0 -g3
CXXFLAGS += -Wall -Wextra -Wpedantic -Wconversion -Wshadow -pthread
LDLIBS += -pthread

TARGET := device-agent
SRC := \
	src/main.cpp \
	src/config.cpp \
	src/frame_parser.cpp
OBJ := $(SRC:.cpp=.o)
DEP := $(OBJ:.o=.d)

.PHONY: all clean release

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CXX) $(LDFLAGS) -o $@ $(OBJ) $(LDLIBS)

src/%.o: src/%.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

release:
	$(MAKE) clean
	$(MAKE) CXXFLAGS="-std=c++17 -O2 -DNDEBUG \
		-Wall -Wextra -Wpedantic -Wconversion -Wshadow -pthread" all

clean:
	rm -f $(TARGET) $(OBJ) $(DEP)

-include $(DEP)
```

重要变量：

| 变量 | 用途 |
| --- | --- |
| `CXX` | C++ 编译器，例如 `g++` 或交叉 `g++` |
| `CPPFLAGS` | 预处理选项，例如头文件路径和宏 |
| `CXXFLAGS` | C++ 编译选项 |
| `LDFLAGS` | 链接器选项，例如库目录 |
| `LDLIBS` | 要链接的库，例如 `-pthread`、`-lm` |

交叉编译时可能这样调用：

```bash
make clean
make CXX=aarch64-none-linux-gnu-g++

file device-agent
readelf -h device-agent
readelf -l device-agent
```

具体编译器名称、sysroot 和额外选项必须以开发板 SDK 为准。

---

## 18. 十四天详细任务

### Day 1：构建过程、头文件和链接

学习内容：

- `.hpp` 放声明，`.cpp` 放实现。
- 预处理、编译、汇编、链接的基本顺序。
- 编译错误、链接错误和运行错误的区别。
- 头文件保护或 `#pragma once`。
- 命名空间和 ODR（一个定义规则）的直观概念。

任务：

1. 让 AI 创建 `main.cpp`、`sensor.hpp`、`sensor.cpp`。
2. 故意删除一个函数定义，观察 `undefined reference`。
3. 故意在两个 `.cpp` 重复定义同一全局变量，观察链接错误。
4. 打开全部严格警告并做到零警告构建。

验收：

- 能解释一条 `g++` 命令。
- 能判断错误发生在编译还是链接阶段。
- 能说明为什么不能默认用宿主机 `g++` 生成目标板程序。

### Day 2：指针、引用、`const` 与生命周期

任务：

1. 为配置查询、设备查找、数据更新分别设计值、引用或指针接口。
2. 审查一次返回局部变量引用/指针的错误代码。
3. 将一个不必要的大对象值传递改为 `const&`。
4. 测试空指针、空字符串、最大长度和整数边界。

验收：

- 能明确每个接口是否可空、是否拥有对象、是否会修改对象。
- 能识别悬空引用和 `string_view` 生命周期风险。

### Day 3：字符串、容器和边界

任务：

1. 使用 `vector<uint8_t>` 保存受限接收缓冲区。
2. 使用 `unordered_map<int, DeviceState>` 保存最新状态。
3. 为队列或缓存定义最大容量及超限策略。
4. 审查 `vector` 扩容后的旧指针失效。

验收：

- 所有持续增长的数据结构都有上限。
- 能解释 `operator[]`、`at()` 和显式范围检查的区别。

### Day 4：类和 RAII

任务：

1. 阅读并运行本指南的 `UniqueFd`。
2. 画出 fd 在构造、移动、`release()`、`reset()` 和析构时的状态。
3. 制造一次 `open()` 成功后中途返回，确认 fd 自动释放。
4. 审查双重关闭和借用 fd 被错误接管的问题。

验收：

- 能解释 RAII 怎样覆盖正常和失败路径。
- 能判断一个资源包装类是否应该允许复制。

### Day 5：智能指针和所有权图

任务：

1. 为 `Application → FrameSource → Device` 画所有权图。
2. 将不必要的堆对象改回栈对象。
3. 将唯一所有权表达为 `unique_ptr`。
4. 让 AI 制造一次 `shared_ptr` 循环，再用 `weak_ptr` 修复。

验收：

- 能区分“拥有”和“观察”。
- 能解释为什么不能把所有对象都换成 `shared_ptr`。

### Day 6：复制、移动和 Rule of Zero

任务：

1. 阅读 `Packet` 和 `UniqueFd`，比较它们的复制/移动策略。
2. 测试移动后原对象仍可析构和重新赋值。
3. 审查移动赋值是否释放目标原有资源。
4. 找出一次没有意义或妨碍优化的 `std::move`。

验收：

- 能解释 `std::move` 不负责实际移动。
- 不依赖移动后字符串“一定为空”。
- 能说明 Rule of Zero 为什么优先。

### Day 7：第一周综合——配置加载器

目标模块：`DeviceConfigLoader`。

配置建议包含：

- 设备名
- 采样周期
- 日志路径
- 网络端口

开发流程：

1. 先自己写需求、范围和失败行为。
2. 让 AI 只设计 `.hpp` 接口。
3. 审查所有权和错误模型。
4. 确认后再实现 `.cpp`。
5. 只看 diff，不整体替换。
6. 测试正常配置、文件不存在、字段缺失、未知字段、重复字段、非法数字、越界数字和超长行。

验收：

- 多文件零警告构建。
- 至少 8 个测试场景。
- 能指出 AI 初稿至少 3 个具体风险或改进点。

### Day 8：接口、Lambda 和可替换输入

任务：

1. 定义 `IFrameSource` 或 `ISensor`。
2. 实现 `MockFrameSource`，不依赖真实硬件。
3. 让业务层只依赖接口。
4. 审查基类虚析构、`override` 和回调捕获生命周期。

验收：

- 不修改业务逻辑即可替换假输入和未来真实输入。
- 能解释组合优先于复杂继承。

### Day 9：错误处理和异常策略

任务：

1. 完善配置解析错误类型。
2. 明确项目是否允许异常；尚未确认 SDK 时准备无异常方案。
3. 测试失败后是否仍使用未初始化输出。
4. 审查 `errno` 读取时机和无限重试。

验收：

- 所有失败行为都有定义。
- 错误能够传递到 `main()` 并形成合理退出码。

### Day 10：线程、锁和停止

任务：

1. 让 AI 生成一个周期采样线程。
2. 故意遗漏 `join()`，观察问题并修复。
3. 审查 `detach()` 后访问已销毁对象。
4. 把慢日志和 I/O 移出锁区。
5. 主机支持时使用 TSan 检查数据竞争。

验收：

- 所有共享状态都有明确同步策略。
- 程序能够确定性停止并回收线程。

### Day 11：有界队列和关闭协议

任务：

1. 阅读并运行本指南的 `BlockingQueue`。
2. 测试队列为空、队列满、生产者等待、消费者等待、关闭唤醒和关闭后入队。
3. 把 `wait(lock, predicate)` 错改成一次 `if` 等待，再解释风险。
4. 连续启动停止 20 次，观察是否死锁。

验收：

- 能画出正常、队满、关闭、排空四种状态。
- 所有等待线程都能被关闭操作唤醒。

### Day 12：Linux fd、短读写和 C SDK

任务：

1. 使用 `pipe()`、`socketpair()` 或普通文件测试 `UniqueFd`。
2. 发送包含 `0x00` 的二进制数据，禁止使用字符串函数猜长度。
3. 审查一次 `read()` 被错误当成完整帧的问题。
4. 研究 SDK 一个 C 接口的资源创建和释放规则。
5. 确认异常不会穿过 C 回调边界。

验收：

- 能说明短读、短写、EOF、`EINTR` 和 `EAGAIN` 的差别。
- 所有 fd 都有唯一、清晰的所有者。

### Day 13：多文件构建和交叉编译准备

任务：

1. 把前面的配置、接口和队列整理成 `include/src/tests` 结构。
2. 使用本指南 Makefile 完成本机构建。
3. 修改一个 `.cpp`，观察增量编译。
4. 盘点 SDK 的交叉 `g++`、sysroot、目标架构和 `libstdc++`。
5. 条件允许时执行第一次交叉编译，并用 `file/readelf` 检查。

验收：

- 一条命令可以构建，多文件仍然零警告。
- 能解释 `CXX`、`CPPFLAGS`、`CXXFLAGS`、`LDFLAGS`、`LDLIBS`。
- 能区分宿主可执行文件与目标板可执行文件。

### Day 14：综合审查——模拟设备采集器

建议模块：

- `Frame`：帧数据结构。
- `IFrameSource`：输入接口。
- `MockFrameSource`：模拟 CAN/串口输入。
- `FrameParser`：长度、字段和校验检查。
- `StateStore`：保存最新设备状态。
- `BlockingQueue<Frame>`：线程间传递。
- `Application`：启动、停止和资源编排。
- `main.cpp`：参数、对象组装和退出码。

开发规则：

1. 先写一页需求，不让 AI 直接生成整个项目。
2. 先审查模块图、接口、线程模型和所有权。
3. 每次只实现一个模块。
4. 每次修改只审查 diff。
5. 使用假输入完成主机测试。
6. 测试正常帧、空帧、短帧、错误长度、超范围字段、队列满和停止。

最终验收：

- Debug 构建零警告。
- ASan/UBSan 无报告；线程部分条件允许时通过 TSan。
- 至少 10 个正常与异常测试。
- 连续启动、停止 20 次不崩溃、不死锁。
- 能解释模块职责、所有权、线程模型和错误路径。
- 能指出 AI 初稿至少 5 个具体风险，并说明验证或修复方式。
- 能说明以后怎样把 `MockFrameSource` 替换为开发板 CAN/UART 输入。

---

## 19. AI 代码生成模板

```text
你正在为嵌入式 Linux 应用设计 C++ 模块。

环境约束：
- 当前使用 C++17；禁止使用 C++20 特性。
- 不引入第三方库。
- 必须通过 -Wall -Wextra -Wpedantic -Wconversion -Wshadow。
- 资源使用 RAII。
- 所有队列和缓冲区必须有容量上限。
- 所有阻塞操作必须说明超时、唤醒或退出方式。
- 不假设一次 read/recv 就能获得完整消息。
- 不让异常穿过析构函数、线程入口或 C ABI。

目标：
[只描述一个明确模块或一次小改动]

输入及范围：
[输入格式、长度、合法范围]

输出：
[成功结果]

失败行为：
[错误类型、返回方式、日志和资源清理]

请先只输出：
1. 接口设计；
2. 对象和资源所有权；
3. 边界与失败场景；
4. 线程安全分析；
5. 测试清单；
6. 目标 SDK 可能不支持的特性。

等我确认后再实现代码。实现时按文件给出最小 diff，不要重写无关文件。
```

---

## 20. AI 代码审查总清单

### 20.1 需求和接口

- 代码是否真正符合输入、输出和失败约定？
- 空值、最大值、最小值和非法值是否定义行为？
- 参数是否清楚表达可空、可修改和所有权？
- 模块是否承担了过多职责？

### 20.2 生命周期和所有权

- 每个对象、指针、引用、fd 和线程由谁拥有？
- 正常路径和所有失败路径都会释放资源吗？
- 是否返回局部对象的引用、指针或 `string_view`？
- 是否把借用资源错误包装成拥有资源？
- 是否存在重复 `delete`、`free` 或 `close`？
- 多态基类是否需要虚析构函数？
- 回调执行时捕获的对象是否仍然存活？

### 20.3 容器和内存

- 队列、缓存和日志是否可能无限增长？
- 最大内存用量能否估算？
- `vector` 扩容后是否继续使用旧指针、引用或迭代器？
- 是否在空容器上执行 `size() - 1`？
- 是否存在无意义的大对象复制？

### 20.4 Linux I/O 和协议

- 是否完整检查系统调用返回值？
- 是否处理短读、短写、`EINTR`、`EAGAIN`、EOF 和断开？
- 阻塞操作是否有超时或唤醒机制？
- 是否错误假定一次读取对应一条完整消息？
- 是否显式处理长度、字节序、对齐和 CRC？
- 是否直接把结构体内存当成网络/文件协议？
- `errno` 是否在失败后立即保存？

### 20.5 并发和退出

- 哪些数据会被多个线程访问？
- 是否由 mutex 或 atomic 正确保护？
- 条件变量是否使用谓词等待？
- 多把锁的加锁顺序是否一致？
- 是否在持锁期间执行慢 I/O 或不受控回调？
- 队列关闭后是否唤醒所有等待线程？
- 所有退出路径都能停止并 `join` 线程吗？
- 是否误用 `volatile` 代替线程同步？

### 20.6 构建和平台

- AI 是否使用了 SDK 编译器不支持的标准或库？
- 是否无意引入新的第三方依赖？
- 异常和 RTTI 是否符合 SDK 策略？
- 是否区分宿主构建与交叉构建？
- 编译是否做到零警告？
- 结论是否由测试或工具验证，而不只是“看起来正确”？

---

## 21. 两周结业自检

不看答案，口头回答：

1. 值、引用、指针和 `unique_ptr` 分别表达什么接口语义？
2. 什么是悬空引用？`string_view` 为什么需要特别关注生命周期？
3. `vector` 扩容会让哪些对象失效？
4. RAII 为什么比在每个错误分支手动清理可靠？
5. 为什么 fd 资源类通常禁止复制但允许移动？
6. `std::move` 做了什么，没有做什么？
7. `shared_ptr` 为什么不能作为默认指针？
8. Rule of Zero 和 Rule of Five 分别适用于什么情况？
9. 为什么移动后的对象仍能析构，但不能依赖其具体内容？
10. 系统调用失败后为什么要立即读取或保存 `errno`？
11. 为什么一次 `read()` 或 `recv()` 不等于一条完整消息？
12. 为什么不能直接把结构体写入网络作为跨平台协议？
13. 条件变量为什么必须配合状态、互斥锁和谓词？
14. 为什么 `detach()` 通常不适合长期业务线程？
15. 队列满时应该有哪些可选策略？
16. 线程正在永久阻塞时，仅修改停止标志为什么可能无法退出？
17. `CXXFLAGS`、`LDFLAGS` 和 `LDLIBS` 有什么区别？
18. 为什么宿主机编译成功不代表能在 ARM 开发板运行？
19. C 回调为什么不能让 C++ 异常逃出去？
20. 收到 AI 生成的一个新模块，你首先检查哪五件事？

如果其中超过 5 题说不清楚，不需要重新通读整份文档。回到对应章节，重新做一次“预测 → 审查 → 异常测试 → 解释”即可。

---

## 22. 两周之后的下一步

完成本指南后，建议按下面顺序进入现有项目和开发板：

1. 阅读 [temperature_monitor/README.md](../10_应用项目实战/01_temperature_monitor/README.md) 和 Makefile。
2. 画出配置、传感器、日志和主循环的关系。
3. 审查全部错误路径与资源生命周期。
4. 在主机运行正常和异常场景。
5. 使用开发板 SDK 第一次交叉编译。
6. 用 `file`、`readelf` 检查目标文件。
7. 把程序部署到开发板，用 `/tmp` 文件先跑通完整流程。
8. 再把模拟输入逐步替换为开发板的 CAN、UART 或其他真实接口。

两周学习的真正完成标志不是“文档看完了”，而是：

> 你能够约束 AI 写出一个小模块，指出其中的风险，设计异常测试，并用编译器、工具和板端运行结果证明它是否可靠。s
