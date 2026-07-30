# C++ 知识大全

---

## 目录

1. [C++ 概述与开发环境](#1-c-概述与开发环境)
2. [基本数据类型与变量](#2-基本数据类型与变量)
3. [运算符](#3-运算符)
4. [控制流语句](#4-控制流语句)
5. [函数](#5-函数)
6. [数组与字符串](#6-数组与字符串)
7. [指针与引用](#7-指针与引用)
8. [结构体、联合体与枚举](#8-结构体联合体与枚举)
9. [面向对象编程 - 类与对象](#9-面向对象编程---类与对象)
10. [继承与多态](#10-继承与多态)
11. [模板编程](#11-模板编程)
12. [STL 标准模板库](#12-stl-标准模板库)
13. [异常处理](#13-异常处理)
14. [文件与流操作](#14-文件与流操作)
15. [智能指针与内存管理](#15-智能指针与内存管理)
16. [多线程编程](#16-多线程编程)
17. [C++11/14/17/20 新特性](#17-c11141720-新特性)
18. [综合实战示例](#18-综合实战示例)

---

## 1. C++ 概述与开发环境

### 1.1 C++ 简介

C++ 是由 Bjarne Stroustrup 于 1979 年在贝尔实验室开发的编程语言，是 C 语言的超集，增加了面向对象、泛型编程、异常处理等特性。C++ 广泛应用于系统软件、游戏引擎、嵌入式开发、高频交易等领域。

**C++ 标准演进：**

| 标准 | 年份 | 关键特性 |
|------|------|----------|
| C++98 | 1998 | STL、模板、异常 |
| C++03 | 2003 | 小幅修复 |
| C++11 | 2011 | auto、lambda、智能指针、移动语义 |
| C++14 | 2014 | 泛型 lambda、返回类型推导 |
| C++17 | 2017 | structured bindings、std::optional、filesystem |
| C++20 | 2020 | concepts、ranges、coroutines、modules |

### 1.2 第一个程序

```cpp
#include <iostream>  // 预处理指令：包含输入输出流头文件

int main() {                       // main 函数 - 程序入口
    std::cout << "Hello, C++!" << std::endl;
    return 0;                      // 返回 0 表示程序正常退出
}
```

编译与运行（g++）：

```bash
g++ -std=c++17 -o hello hello.cpp
./hello
```

### 1.3 命名空间（Namespace）

命名空间用于避免命名冲突。

```cpp
#include <iostream>

namespace Math {
    const double PI = 3.14159265358979;
    double square(double x) { return x * x; }
}

namespace Physics {
    const double G = 9.8;
    double square(double x) { return x * x * x; }  // 立方
}

int main() {
    // 使用完整限定名
    std::cout << Math::PI << std::endl;           // 3.14159
    std::cout << Math::square(3.0) << std::endl;  // 9

    // using 声明
    using Physics::G;
    std::cout << G << std::endl;                  // 9.8

    // using 指令（谨慎使用，尤其在头文件中）
    using namespace Math;
    std::cout << square(3.0) << std::endl;        // 9 (Math::square)

    return 0;
}
```

---

## 2. 基本数据类型与变量

### 2.1 基本数据类型

```cpp
#include <iostream>
#include <climits>
#include <cfloat>

int main() {
    // ========== 整型 ==========
    short          s  = 32767;
    int            i  = 2147483647;
    long           l  = 2147483647L;
    long long      ll = 9223372036854775807LL;

    unsigned int   ui = 4294967295U;
    unsigned short us = 65535;

    // ========== 浮点型 ==========
    float          f  = 3.14f;            // 约 6-7 位有效数字
    double         d  = 3.14159265358979; // 约 15-16 位有效数字
    long double    ld = 3.14159265358979L;

    // ========== 字符型 ==========
    char           c  = 'A';
    wchar_t        wc = L'中';
    char16_t       c16 = u'中';
    char32_t       c32 = U'中';

    // ========== 布尔型 ==========
    bool b1 = true;
    bool b2 = false;

    // ========== 查看大小 ==========
    std::cout << "char:      " << sizeof(char)      << " bytes" << std::endl;
    std::cout << "short:     " << sizeof(short)     << " bytes" << std::endl;
    std::cout << "int:       " << sizeof(int)       << " bytes" << std::endl;
    std::cout << "long long: " << sizeof(long long) << " bytes" << std::endl;
    std::cout << "float:     " << sizeof(float)     << " bytes" << std::endl;
    std::cout << "double:    " << sizeof(double)    << " bytes" << std::endl;
    std::cout << "bool:      " << sizeof(bool)      << " bytes" << std::endl;
    std::cout << "pointer:   " << sizeof(int*)      << " bytes" << std::endl;

    return 0;
}
```

### 2.2 变量与常量

```cpp
#include <iostream>

int globalVar = 100;                   // 全局变量
const double TAX_RATE = 0.13;          // const 常量
constexpr int MAX_SIZE = 1024;         // constexpr 编译期常量（C++11）

int main() {
    // ===== 初始化方式 =====
    int a = 10;        // 拷贝初始化
    int b(20);         // 直接初始化
    int c{30};         // 列表初始化（推荐，防止窄化转换）
    int d = {40};      // 列表初始化

    // ===== auto 自动类型推导（C++11）=====
    auto x = 42;       // int
    auto y = 3.14;     // double
    auto z = "hello";  // const char*

    // ===== decltype（C++11）=====
    decltype(x) x2 = 100;  // x2 类型与 x 相同 = int

    // ===== 作用域 =====
    {
        int localVar = 20;
        static int count = 0;  // 静态局部变量，生命周期贯穿程序
        count++;
    }
    // localVar 在此不可访问

    // ===== 类型转换 =====
    double pi = 3.99;
    int i1 = static_cast<int>(pi);   // i1 = 3，推荐的显式转换

    return 0;
}
```

### 2.3 字面量

```cpp
#include <iostream>

int main() {
    // 整数
    int dec = 42;          // 十进制
    int oct = 052;         // 八进制 = 42
    int hex = 0x2A;        // 十六进制 = 42
    int bin = 0b101010;    // 二进制（C++14）= 42

    // 浮点
    double d1 = 3.14;
    double d2 = 3.14e2;   // 314.0

    // 字符串
    const char* s1 = "Hello";
    auto s2 = u8"UTF-8";

    // 原始字符串（C++11），不转义
    const char* raw = R"(Hello\nWorld)";       // \n 是两个字符
    const char* raw2 = R"delim(含)括号)delim";

    std::cout << raw << std::endl;  // Hello\nWorld

    return 0;
}
```

---

## 3. 运算符

### 3.1 算术运算符

```cpp
#include <iostream>

int main() {
    int a = 17, b = 5;

    std::cout << "a + b  = " << (a + b)  << std::endl;  // 22
    std::cout << "a - b  = " << (a - b)  << std::endl;  // 12
    std::cout << "a * b  = " << (a * b)  << std::endl;  // 85
    std::cout << "a / b  = " << (a / b)  << std::endl;  // 3（整数除法）
    std::cout << "a % b  = " << (a % b)  << std::endl;  // 2（取模）

    double x = 17.0, y = 5.0;
    std::cout << "x / y  = " << (x / y) << std::endl;   // 3.4

    // 自增自减
    int c = 5;
    std::cout << "c++  = " << c++ << std::endl;  // 5（先用后加）
    std::cout << "c    = " << c   << std::endl;  // 6
    std::cout << "++c  = " << ++c << std::endl;  // 7（先加后用）

    return 0;
}
```

### 3.2 关系与逻辑运算符

```cpp
#include <iostream>

int main() {
    int a = 5, b = 10;

    // 关系运算符：返回 bool
    std::cout << (a == b) << std::endl;  // 0 (false)
    std::cout << (a != b) << std::endl;  // 1 (true)
    std::cout << (a < b)  << std::endl;  // 1
    std::cout << (a > b)  << std::endl;  // 0
    std::cout << (a <= b) << std::endl;  // 1
    std::cout << (a >= b) << std::endl;  // 0

    // 逻辑运算符
    bool x = true, y = false;
    std::cout << (x && y) << std::endl;  // 0 (与)
    std::cout << (x || y) << std::endl;  // 1 (或)
    std::cout << (!x)     << std::endl;  // 0 (非)

    // 短路求值
    int i = 0;
    if (i != 0 && 10 / i > 1) {
        // 不会执行除法，因为 i != 0 已经为 false
    }

    return 0;
}
```

### 3.3 位运算符

```cpp
#include <iostream>
#include <bitset>

int main() {
    unsigned int a = 0b11001010;  // 202
    unsigned int b = 0b10110101;  // 181

    std::cout << "a         = " << std::bitset<8>(a)         << std::endl;
    std::cout << "b         = " << std::bitset<8>(b)         << std::endl;
    std::cout << "a & b     = " << std::bitset<8>(a & b)     << " (" << (a & b)     << ")" << std::endl;  // 按位与
    std::cout << "a | b     = " << std::bitset<8>(a | b)     << " (" << (a | b)     << ")" << std::endl;  // 按位或
    std::cout << "a ^ b     = " << std::bitset<8>(a ^ b)     << " (" << (a ^ b)     << ")" << std::endl;  // 按位异或
    std::cout << "~a        = " << std::bitset<8>(~a)        << " (" << (~a & 0xFF) << ")" << std::endl;  // 按位取反
    std::cout << "a << 2    = " << std::bitset<8>(a << 2)    << " (" << (a << 2)    << ")" << std::endl;  // 左移
    std::cout << "a >> 2    = " << std::bitset<8>(a >> 2)    << " (" << (a >> 2)    << ")" << std::endl;  // 右移

    return 0;
}
```

### 3.4 赋值与条件运算符

```cpp
#include <iostream>

int main() {
    // 复合赋值运算符
    int a = 10;
    a += 5;   // a = a + 5   = 15
    a -= 3;   // a = a - 3   = 12
    a *= 2;   // a = a * 2   = 24
    a /= 4;   // a = a / 4   = 6
    a %= 4;   // a = a % 4   = 2
    a &= 3;   // a = a & 3
    a |= 8;   // a = a | 8
    a ^= 5;   // a = a ^ 5
    a <<= 1;  // a = a << 1
    a >>= 1;  // a = a >> 1

    // 三元条件运算符
    int x = 10, y = 20;
    int max = (x > y) ? x : y;  // max = 20
    std::cout << "max = " << max << std::endl;

    // 逗号运算符（从左到右求值，返回最右边的值）
    int result = (1, 2, 3, 4);  // result = 4
    std::cout << "result = " << result << std::endl;

    // sizeof 运算符
    std::cout << "sizeof(int) = " << sizeof(int) << std::endl;

    return 0;
}
```

---

## 4. 控制流语句

### 4.1 条件语句

```cpp
#include <iostream>

int main() {
    int score = 85;

    // if-else if-else
    if (score >= 90) {
        std::cout << "优秀" << std::endl;
    } else if (score >= 80) {
        std::cout << "良好" << std::endl;
    } else if (score >= 60) {
        std::cout << "及格" << std::endl;
    } else {
        std::cout << "不及格" << std::endl;
    }

    // if 初始化语句（C++17）
    if (int val = 42; val > 0) {
        std::cout << "val = " << val << " 是正数" << std::endl;
    }
    // val 在此不可访问

    // switch 语句
    int day = 3;
    switch (day) {
        case 1: std::cout << "Monday"    << std::endl; break;
        case 2: std::cout << "Tuesday"   << std::endl; break;
        case 3: std::cout << "Wednesday" << std::endl; break;
        case 4: std::cout << "Thursday"  << std::endl; break;
        case 5: std::cout << "Friday"    << std::endl; break;
        case 6: // fall through（贯穿）
        case 7: std::cout << "Weekend"   << std::endl; break;
        default: std::cout << "Invalid"  << std::endl; break;
    }

    // switch 初始化语句（C++17）
    switch (int n = 42 % 3; n) {
        case 0: std::cout << "能被3整除" << std::endl; break;
        case 1: std::cout << "余1"       << std::endl; break;
        case 2: std::cout << "余2"       << std::endl; break;
    }

    return 0;
}
```

### 4.2 循环语句

```cpp
#include <iostream>
#include <vector>

int main() {
    // ===== for 循环 =====
    for (int i = 0; i < 5; i++) {
        std::cout << i << " ";
    }
    std::cout << std::endl;  // 0 1 2 3 4

    // 多变量 for
    for (int i = 0, j = 10; i < j; i++, j--) {
        std::cout << "(" << i << "," << j << ") ";
    }
    std::cout << std::endl;  // (0,10) (1,9) (2,8) (3,7) (4,6)

    // ===== range-based for（C++11）=====
    std::vector<int> nums = {1, 2, 3, 4, 5};
    for (auto& n : nums) {
        std::cout << n * 2 << " ";
    }
    std::cout << std::endl;  // 2 4 6 8 10

    // ===== while 循环 =====
    int count = 0;
    while (count < 3) {
        std::cout << "while: " << count << std::endl;
        count++;
    }

    // ===== do-while 循环（至少执行一次）=====
    int n = 0;
    do {
        std::cout << "do-while: " << n << std::endl;
        n++;
    } while (n < 3);

    return 0;
}
```

### 4.3 跳转语句

```cpp
#include <iostream>

int main() {
    // break —— 跳出当前循环或 switch
    for (int i = 0; i < 10; i++) {
        if (i == 5) break;
        std::cout << i << " ";
    }
    std::cout << std::endl;  // 0 1 2 3 4

    // continue —— 跳过本次迭代
    for (int i = 0; i < 10; i++) {
        if (i % 2 == 0) continue;  // 跳过偶数
        std::cout << i << " ";
    }
    std::cout << std::endl;  // 1 3 5 7 9

    // goto（不推荐使用，但了解即可）
    int x = 0;
    if (x == 0) goto skip;
    std::cout << "不会执行" << std::endl;
skip:
    std::cout << "跳到这里" << std::endl;

    // 嵌套循环中的 break —— 只跳出最内层
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            if (j == 1) break;  // 只跳出内层 for
            std::cout << "(" << i << "," << j << ") ";
        }
    }
    std::cout << std::endl;  // (0,0) (1,0) (2,0)

    return 0;
}
```

---

## 5. 函数

### 5.1 函数基础

```cpp
#include <iostream>
#include <cmath>

// 函数声明（原型）
int add(int a, int b);
double calculateArea(double radius);

// 函数定义
int add(int a, int b) {
    return a + b;
}

double calculateArea(double radius) {
    return M_PI * radius * radius;
}

// 无返回值函数
void greet(const std::string& name) {
    std::cout << "Hello, " << name << "!" << std::endl;
}

int main() {
    std::cout << add(3, 5) << std::endl;           // 8
    std::cout << calculateArea(5.0) << std::endl;  // 78.5398
    greet("Alice");
    return 0;
}
```

### 5.2 参数传递

```cpp
#include <iostream>
#include <string>

// 值传递（拷贝参数）
void byValue(int x) {
    x = 100;  // 不影响原变量
}

// 引用传递（直接操作原变量）
void byReference(int& x) {
    x = 100;  // 修改原变量
}

// const 引用（只读，避免拷贝，推荐用于大对象）
void byConstRef(const std::string& s) {
    std::cout << s << std::endl;
    // s = "new";  // 编译错误！不能修改
}

// 指针传递
void byPointer(int* p) {
    *p = 200;  // 通过指针修改原变量
}

int main() {
    int a = 10;

    byValue(a);
    std::cout << "byValue:      " << a << std::endl;  // 10

    byReference(a);
    std::cout << "byReference:  " << a << std::endl;  // 100

    a = 10;
    byPointer(&a);
    std::cout << "byPointer:    " << a << std::endl;  // 200

    byConstRef("hello");
    return 0;
}
```

### 5.3 函数重载

```cpp
#include <iostream>
#include <string>

// 同名函数，参数列表不同（类型、数量、顺序）
int add(int a, int b) {
    std::cout << "int version: ";
    return a + b;
}

double add(double a, double b) {
    std::cout << "double version: ";
    return a + b;
}

std::string add(const std::string& a, const std::string& b) {
    std::cout << "string version: ";
    return a + b;
}

int add(int a, int b, int c) {
    std::cout << "three-arg version: ";
    return a + b + c;
}

int main() {
    std::cout << add(1, 2)          << std::endl;  // int version: 3
    std::cout << add(1.5, 2.5)      << std::endl;  // double version: 4
    std::cout << add("Hi", " C++")  << std::endl;  // string version: Hi C++
    std::cout << add(1, 2, 3)       << std::endl;  // three-arg version: 6
    return 0;
}
```

### 5.4 默认参数与内联函数

```cpp
#include <iostream>

// 默认参数（从右往左设置）
void printMessage(const std::string& msg, int times = 1, char end = '\n') {
    for (int i = 0; i < times; i++) {
        std::cout << msg << end;
    }
}

// 内联函数（建议编译器内联展开，适合短小频繁调用的函数）
inline int square(int x) {
    return x * x;
}

// constexpr 函数（编译期求值）
constexpr int factorial(int n) {
    return (n <= 1) ? 1 : n * factorial(n - 1);
}

int main() {
    printMessage("Hello");            // Hello\n
    printMessage("Hi", 3);            // Hi\nHi\nHi\n
    printMessage("OK", 2, '!');       // OK!OK!

    std::cout << square(5) << std::endl;  // 25

    // 编译期计算
    constexpr int fact5 = factorial(5);   // 120
    std::cout << fact5 << std::endl;

    return 0;
}
```

### 5.5 函数指针与 Lambda 表达式

```cpp
#include <iostream>
#include <algorithm>
#include <vector>
#include <functional>

// 函数指针
int multiply(int a, int b) { return a * b; }

// 接受函数指针的高阶函数
int apply(int a, int b, int (*func)(int, int)) {
    return func(a, b);
}

int main() {
    // 函数指针
    int (*fp)(int, int) = multiply;
    std::cout << fp(3, 4) << std::endl;         // 12
    std::cout << apply(3, 4, multiply) << std::endl;  // 12

    // Lambda 表达式（C++11）
    // [捕获列表](参数列表) -> 返回类型 { 函数体 }
    auto add = [](int a, int b) -> int { return a + b; };
    std::cout << add(3, 5) << std::endl;  // 8

    // 捕获外部变量
    int factor = 10;
    auto scale = [factor](int x) { return x * factor; };  // 值捕获
    std::cout << scale(5) << std::endl;  // 50

    auto increment = [&factor]() { factor++; };  // 引用捕获
    increment();
    std::cout << factor << std::endl;  // 11

    // 捕获全部
    auto captureAll = [=]() { return factor; };   // 全部值捕获
    auto captureRef = [&]() { factor++; };        // 全部引用捕获

    // 泛型 Lambda（C++14）
    auto genericAdd = [](auto a, auto b) { return a + b; };
    std::cout << genericAdd(1, 2)     << std::endl;  // 3
    std::cout << genericAdd(1.5, 2.5) << std::endl;  // 4.0

    // Lambda 与 STL 算法
    std::vector<int> v = {5, 2, 8, 1, 9, 3};
    std::sort(v.begin(), v.end(), [](int a, int b) { return a > b; });
    for (auto n : v) std::cout << n << " ";  // 9 8 5 3 2 1
    std::cout << std::endl;

    // std::function（通用函数包装器）
    std::function<int(int, int)> func = add;
    std::cout << func(3, 4) << std::endl;  // 7

    func = multiply;
    std::cout << func(3, 4) << std::endl;  // 12

    return 0;
}
```

---

## 6. 数组与字符串

### 6.1 数组

```cpp
#include <iostream>
#include <array>    // C++11 固定大小数组
#include <vector>   // 动态数组

int main() {
    // ===== C 风格数组 =====
    int arr1[5] = {1, 2, 3, 4, 5};
    int arr2[] = {10, 20, 30};           // 自动推导大小为 3
    int arr3[5] = {1, 2};                // 剩余元素初始化为 0
    int arr4[5] = {};                     // 全部初始化为 0

    // 访问与遍历
    for (int i = 0; i < 5; i++) {
        std::cout << arr1[i] << " ";
    }
    std::cout << std::endl;

    // range-based for
    for (auto& n : arr2) {
        std::cout << n << " ";
    }
    std::cout << std::endl;

    // ===== std::array（C++11，推荐）=====
    std::array<int, 5> a = {10, 20, 30, 40, 50};
    std::cout << "size: " << a.size() << std::endl;     // 5
    std::cout << "front: " << a.front() << std::endl;   // 10
    std::cout << "back: "  << a.back()  << std::endl;   // 50
    std::cout << "at(2): " << a.at(2)   << std::endl;   // 30（带边界检查）

    // ===== 二维数组 =====
    int matrix[3][4] = {
        {1,  2,  3,  4},
        {5,  6,  7,  8},
        {9, 10, 11, 12}
    };

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            std::cout << matrix[i][j] << "\t";
        }
        std::cout << std::endl;
    }

    return 0;
}
```

### 6.2 字符串

```cpp
#include <iostream>
#include <string>
#include <cstring>   // C 风格字符串函数
#include <sstream>   // 字符串流

int main() {
    // ===== C 风格字符串 =====
    char str1[] = "Hello";
    char str2[] = {'W', 'o', 'r', 'l', 'd', '\0'};  // 必须有 \0
    std::cout << strlen(str1) << std::endl;  // 5

    // ===== std::string（C++ 推荐）=====
    std::string s1 = "Hello";
    std::string s2("World");
    std::string s3(5, '*');       // "*****"
    std::string s4 = s1 + " " + s2;  // 拼接

    // 基本操作
    std::cout << "length: " << s4.length() << std::endl;   // 11
    std::cout << "empty:  " << s4.empty()  << std::endl;   // 0 (false)
    std::cout << "char:   " << s4[0]       << std::endl;   // H
    std::cout << "at:     " << s4.at(6)    << std::endl;   // W

    // 查找
    size_t pos = s4.find("World");
    if (pos != std::string::npos) {
        std::cout << "found at: " << pos << std::endl;  // 6
    }

    // 子串
    std::string sub = s4.substr(6, 5);  // "World"
    std::cout << sub << std::endl;

    // 替换
    s4.replace(6, 5, "C++");
    std::cout << s4 << std::endl;  // "Hello C++"

    // 插入与删除
    s4.insert(5, ",");
    std::cout << s4 << std::endl;  // "Hello, C++"
    s4.erase(5, 1);
    std::cout << s4 << std::endl;  // "Hello C++"

    // 比较
    std::string a = "abc", b = "abd";
    if (a < b) std::cout << "a < b" << std::endl;  // true

    // 数字转字符串
    std::string numStr = std::to_string(42);
    std::cout << numStr << std::endl;  // "42"

    // 字符串转数字
    int num = std::stoi("123");
    double d = std::stod("3.14");
    std::cout << num << ", " << d << std::endl;

    // ===== 字符串流 =====
    std::stringstream ss;
    ss << "Name: " << "Alice" << ", Age: " << 25;
    std::string result = ss.str();
    std::cout << result << std::endl;  // "Name: Alice, Age: 25"

    // 解析字符串
    std::string data = "100 3.14 Hello";
    std::istringstream iss(data);
    int i; double f; std::string word;
    iss >> i >> f >> word;
    std::cout << i << " " << f << " " << word << std::endl;  // 100 3.14 Hello

    return 0;
}
```

---

## 7. 指针与引用

### 7.1 指针基础

```cpp
#include <iostream>

int main() {
    int x = 42;
    int* p = &x;       // p 指向 x 的地址

    std::cout << "x  = " << x   << std::endl;  // 42
    std::cout << "&x = " << &x  << std::endl;  // x 的地址
    std::cout << "p  = " << p   << std::endl;  // 同 &x
    std::cout << "*p = " << *p  << std::endl;  // 42（解引用）

    // 通过指针修改值
    *p = 100;
    std::cout << "x  = " << x << std::endl;    // 100

    // nullptr（C++11，代替 NULL）
    int* np = nullptr;
    if (np == nullptr) {
        std::cout << "指针为空" << std::endl;
    }

    // 指针运算
    int arr[] = {10, 20, 30, 40, 50};
    int* ap = arr;           // 指向数组首元素
    std::cout << *ap << std::endl;       // 10
    std::cout << *(ap + 2) << std::endl; // 30
    ap++;
    std::cout << *ap << std::endl;       // 20

    return 0;
}
```

### 7.2 指针与数组、const 指针

```cpp
#include <iostream>

void printArray(const int* arr, int size) {
    for (int i = 0; i < size; i++) {
        std::cout << arr[i] << " ";  // arr[i] 等价于 *(arr + i)
    }
    std::cout << std::endl;
}

int main() {
    // ===== const 指针 =====
    int x = 10, y = 20;

    const int* p1 = &x;      // 指向常量的指针：不能通过 p1 修改 *p1
    // *p1 = 100;             // 编译错误
    p1 = &y;                  // 可以改变指向

    int* const p2 = &x;      // 常量指针：不能改变 p2 的指向
    *p2 = 100;                // 可以通过 p2 修改 *p2
    // p2 = &y;               // 编译错误

    const int* const p3 = &x; // 指向常量的常量指针：都不能改

    // ===== 指针数组 =====
    int a = 1, b = 2, c = 3;
    int* ptrArr[] = {&a, &b, &c};
    for (auto p : ptrArr) {
        std::cout << *p << " ";
    }
    std::cout << std::endl;  // 1 2 3

    // ===== 二级指针 =====
    int val = 42;
    int* ptr = &val;
    int** pptr = &ptr;
    std::cout << **pptr << std::endl;  // 42

    // ===== void 指针（通用指针）=====
    void* vp = &val;
    int* ip = static_cast<int*>(vp);   // 需要显式转换
    std::cout << *ip << std::endl;     // 42

    return 0;
}
```

### 7.3 引用

```cpp
#include <iostream>
#include <string>

int main() {
    // ===== 引用是别名 =====
    int x = 42;
    int& ref = x;       // ref 是 x 的别名
    ref = 100;
    std::cout << x << std::endl;  // 100

    // 引用必须初始化，且不能改变绑定
    // int& bad;          // 编译错误！必须初始化

    // ===== const 引用 =====
    const int& cref = x;
    // cref = 200;        // 编译错误！不能通过 const 引用修改
    x = 200;              // 可以直接修改原变量

    // const 引用可以绑定到临时值
    const int& temp = 42;   // 合法，延长临时值生命周期
    const std::string& s = std::string("hello") + " world";  // 合法

    // ===== 引用 vs 指针 =====
    // 引用：不能为空、不能重新绑定、语法更简洁
    // 指针：可以为空、可以改变指向、更灵活

    // ===== 左值引用和右值引用（C++11）=====
    int lv = 10;
    int& lref = lv;           // 左值引用
    // int& lref2 = 42;       // 编译错误：不能绑定到右值

    int&& rref = 42;          // 右值引用（绑定到临时值/右值）
    std::cout << rref << std::endl;  // 42

    // 右值引用在移动语义中非常重要，后续章节详述

    return 0;
}
```

### 7.4 动态内存管理

```cpp
#include <iostream>

int main() {
    // ===== new / delete =====
    int* p = new int(42);          // 分配单个 int
    std::cout << *p << std::endl;  // 42
    delete p;                       // 释放
    p = nullptr;

    // ===== 动态数组 =====
    int* arr = new int[5]{1, 2, 3, 4, 5};
    for (int i = 0; i < 5; i++) {
        std::cout << arr[i] << " ";
    }
    std::cout << std::endl;
    delete[] arr;  // 注意是 delete[]，不是 delete
    arr = nullptr;

    // ===== 动态二维数组 =====
    int rows = 3, cols = 4;
    int** matrix = new int*[rows];
    for (int i = 0; i < rows; i++) {
        matrix[i] = new int[cols]{};
    }

    // 使用
    matrix[1][2] = 42;
    std::cout << matrix[1][2] << std::endl;

    // 释放（先释放每行，再释放行指针）
    for (int i = 0; i < rows; i++) {
        delete[] matrix[i];
    }
    delete[] matrix;
    matrix = nullptr;

    // ===== 内存泄漏示例（错误示范）=====
    // int* leak = new int(100);
    // 忘记 delete leak; → 内存泄漏！

    // 注意：现代 C++ 推荐使用智能指针代替裸 new/delete，见第15章

    return 0;
}
```

---

## 8. 结构体、联合体与枚举

### 8.1 结构体（struct）

```cpp
#include <iostream>
#include <string>
#include <vector>

struct Student {
    // 成员变量
    int id;
    std::string name;
    int age;
    double score;

    // 成员函数（C++ 中 struct 可以有方法）
    void print() const {
        std::cout << "ID: " << id
                  << ", Name: " << name
                  << ", Age: " << age
                  << ", Score: " << score << std::endl;
    }

    // 构造函数
    Student() : id(0), name(""), age(0), score(0.0) {}
    Student(int i, const std::string& n, int a, double s)
        : id(i), name(n), age(a), score(s) {}

    // 运算符重载
    bool operator<(const Student& other) const {
        return score < other.score;
    }
};

int main() {
    // 初始化方式
    Student s1;                               // 默认构造
    Student s2{1, "Alice", 20, 95.5};         // 列表初始化
    Student s3(2, "Bob", 21, 88.0);           // 构造函数

    s1 = {3, "Charlie", 19, 72.0};            // 赋值

    s2.print();  // ID: 1, Name: Alice, Age: 20, Score: 95.5

    // 结构体数组
    std::vector<Student> students = {s1, s2, s3};
    for (const auto& s : students) {
        s.print();
    }

    // 排序
    std::sort(students.begin(), students.end());
    std::cout << "排序后（按分数升序）：" << std::endl;
    for (const auto& s : students) {
        s.print();
    }

    return 0;
}
```

### 8.2 联合体（union）

```cpp
#include <iostream>
#include <cstring>

// 联合体：所有成员共享同一块内存，大小等于最大成员的大小
union Data {
    int i;
    float f;
    char str[20];
};

int main() {
    Data d;

    d.i = 42;
    std::cout << "i: " << d.i << std::endl;  // 42

    d.f = 3.14f;
    std::cout << "f: " << d.f << std::endl;  // 3.14
    // 此时 d.i 的值已不确定！

    strcpy(d.str, "Hello");
    std::cout << "str: " << d.str << std::endl;  // Hello
    // 此时 d.i 和 d.f 的值已不确定！

    std::cout << "sizeof(Data): " << sizeof(Data) << std::endl;  // 20

    // 匿名联合体（常用于实现 variant 类型）
    struct Value {
        enum Type { INT, FLOAT, STRING } type;
        union {
            int i;
            float f;
            char str[20];
        };
    };

    Value v;
    v.type = Value::INT;
    v.i = 100;

    return 0;
}
```

### 8.3 枚举（enum）

```cpp
#include <iostream>
#include <string>

// 传统枚举（不推荐，会污染命名空间）
enum Color { RED, GREEN, BLUE };        // RED=0, GREEN=1, BLUE=2
enum Fruit { APPLE = 10, BANANA, CHERRY }; // APPLE=10, BANANA=11, CHERRY=12

// 强类型枚举（C++11，推荐）
enum class Direction : uint8_t {     // 可指定底层类型
    North = 0,
    South = 1,
    East  = 2,
    West  = 3
};

enum class TrafficLight : uint8_t {
    Red,
    Yellow,
    Green
};

std::string toString(Direction d) {
    switch (d) {
        case Direction::North: return "North";
        case Direction::South: return "South";
        case Direction::East:  return "East";
        case Direction::West:  return "West";
        default:               return "Unknown";
    }
}

int main() {
    Color c = RED;
    // 传统枚举可以直接当 int 使用（不推荐）
    int val = c;  // val = 0

    Direction d = Direction::North;
    // int x = d;  // 编译错误！不能隐式转换
    int x = static_cast<int>(d);  // 必须显式转换

    std::cout << toString(d) << std::endl;  // North

    // 强类型枚举不会命名冲突
    // 传统枚举中 RED 和 GREEN 在同一作用域内
    // 但 enum class 中 Color::Red 和 Fruit::Apple 不冲突

    TrafficLight light = TrafficLight::Red;
    if (light == TrafficLight::Red) {
        std::cout << "Stop!" << std::endl;
    }

    return 0;
}
```

---

## 9. 面向对象编程 - 类与对象

### 9.1 类的定义与访问控制

```cpp
#include <iostream>
#include <string>

class Person {
private:    // 私有成员，只能在类内部访问
    std::string name_;
    int age_;

protected:  // 保护成员，类内部和子类可以访问
    std::string address_;

public:     // 公有成员，任何地方都可以访问
    // 构造函数
    Person() : name_("Unknown"), age_(0), address_("") {}

    Person(const std::string& name, int age, const std::string& addr = "")
        : name_(name), age_(age), address_(addr) {}

    // 拷贝构造函数
    Person(const Person& other)
        : name_(other.name_), age_(other.age_), address_(other.address_) {}

    // 析构函数
    ~Person() {
        std::cout << name_ << " 被销毁" << std::endl;
    }

    // Getter / Setter
    const std::string& getName() const { return name_; }
    void setName(const std::string& name) { name_ = name; }

    int getAge() const { return age_; }
    void setAge(int age) {
        if (age >= 0 && age <= 150) age_ = age;
    }

    // 成员函数
    void introduce() const {
        std::cout << "我是 " << name_ << "，今年 " << age_ << " 岁";
        if (!address_.empty()) std::cout << "，住在 " << address_;
        std::cout << std::endl;
    }

    // 静态成员变量（所有对象共享）
    static int count;

    // 静态成员函数
    static int getCount() { return count; }
};

// 静态成员初始化
int Person::count = 0;

int main() {
    Person p1;                              // 默认构造
    Person p2("Alice", 25, "北京");         // 带参构造
    Person p3 = p2;                         // 拷贝构造
    Person p4("Bob", 30);

    p2.introduce();  // 我是 Alice，今年 25 岁，住在北京
    p3.introduce();  // 我是 Alice，今年 25 岁，住在北京

    p1.setName("Charlie");
    p1.setAge(28);
    p1.introduce();  // 我是 Charlie，今年 28 岁

    return 0;
}
```

### 9.2 深拷贝与浅拷贝

```cpp
#include <iostream>
#include <cstring>

class MyString {
private:
    char* data_;
    int length_;

public:
    // 构造函数
    MyString(const char* str = "") {
        length_ = strlen(str);
        data_ = new char[length_ + 1];
        strcpy(data_, str);
    }

    // 浅拷贝（默认）—— 两个对象指向同一块内存，析构时会 double free
    // MyString(const MyString& other) = default;  // 浅拷贝，危险！

    // 深拷贝 —— 分配新内存，复制内容
    MyString(const MyString& other) {
        length_ = other.length_;
        data_ = new char[length_ + 1];
        strcpy(data_, other.data_);
    }

    // 拷贝赋值运算符（深拷贝）
    MyString& operator=(const MyString& other) {
        if (this != &other) {   // 自我赋值检查
            delete[] data_;      // 释放旧内存
            length_ = other.length_;
            data_ = new char[length_ + 1];
            strcpy(data_, other.data_);
        }
        return *this;
    }

    // 析构函数
    ~MyString() {
        delete[] data_;
    }

    void print() const {
        std::cout << data_ << " (length: " << length_ << ")" << std::endl;
    }
};

int main() {
    MyString s1("Hello");
    MyString s2 = s1;     // 深拷贝
    MyString s3("World");

    s1.print();  // Hello (length: 5)
    s2.print();  // Hello (length: 5)

    s3 = s1;     // 拷贝赋值
    s3.print();  // Hello (length: 5)

    return 0;
}
```

### 9.3 运算符重载

```cpp
#include <iostream>

class Vector2D {
public:
    double x, y;

    Vector2D(double x = 0, double y = 0) : x(x), y(y) {}

    // 二元运算符重载（成员函数）
    Vector2D operator+(const Vector2D& rhs) const {
        return Vector2D(x + rhs.x, y + rhs.y);
    }

    Vector2D operator-(const Vector2D& rhs) const {
        return Vector2D(x - rhs.x, y - rhs.y);
    }

    // 标量乘法
    Vector2D operator*(double scalar) const {
        return Vector2D(x * scalar, y * scalar);
    }

    // 复合赋值运算符
    Vector2D& operator+=(const Vector2D& rhs) {
        x += rhs.x;
        y += rhs.y;
        return *this;
    }

    // 比较运算符
    bool operator==(const Vector2D& rhs) const {
        return x == rhs.x && y == rhs.y;
    }

    bool operator!=(const Vector2D& rhs) const {
        return !(*this == rhs);
    }

    // 下标运算符
    double& operator[](int index) {
        return (index == 0) ? x : y;
    }

    // 函数调用运算符（仿函数）
    double dot(const Vector2D& rhs) const {
        return x * rhs.x + y * rhs.y;
    }

    // 自增运算符
    Vector2D& operator++() {       // 前置 ++v
        ++x; ++y;
        return *this;
    }

    Vector2D operator++(int) {     // 后置 v++（int 参数用于区分）
        Vector2D temp = *this;
        ++(*this);
        return temp;
    }

    // 友元：允许非成员函数访问私有成员
    friend std::ostream& operator<<(std::ostream& os, const Vector2D& v);
    friend Vector2D operator*(double scalar, const Vector2D& v);
};

// 流插入运算符（通常作为友元函数）
std::ostream& operator<<(std::ostream& os, const Vector2D& v) {
    os << "(" << v.x << ", " << v.y << ")";
    return os;
}

// 标量 * 向量（非成员函数，支持 2 * v）
Vector2D operator*(double scalar, const Vector2D& v) {
    return Vector2D(v.x * scalar, v.y * scalar);
}

int main() {
    Vector2D a(1, 2), b(3, 4);

    std::cout << "a + b     = " << (a + b)     << std::endl;  // (4, 6)
    std::cout << "a - b     = " << (a - b)     << std::endl;  // (-2, -2)
    std::cout << "a * 3     = " << (a * 3)     << std::endl;  // (3, 6)
    std::cout << "3 * a     = " << (3 * a)     << std::endl;  // (3, 6)
    std::cout << "a == b    = " << (a == b)    << std::endl;  // 0
    std::cout << "a[0]      = " << a[0]        << std::endl;  // 1
    std::cout << "a.dot(b)  = " << a.dot(b)    << std::endl;  // 11

    Vector2D c = a;
    std::cout << "c++       = " << c++         << std::endl;  // (1, 2)
    std::cout << "c now     = " << c           << std::endl;  // (2, 3)

    return 0;
}
```

### 9.4 友元

```cpp
#include <iostream>

class Box {
private:
    double width_;

public:
    Box(double w) : width_(w) {}

    // 友元函数：可以访问 Box 的私有成员
    friend void printWidth(const Box& b);

    // 友元类：Camera 可以访问 Box 的所有成员
    friend class Camera;
};

void printWidth(const Box& b) {
    std::cout << "Width: " << b.width_ << std::endl;  // 直接访问私有成员
}

class Camera {
public:
    void lookAt(const Box& b) {
        std::cout << "Camera sees box width: " << b.width_ << std::endl;
    }
};

int main() {
    Box box(10.5);
    printWidth(box);          // Width: 10.5
    Camera cam;
    cam.lookAt(box);          // Camera sees box width: 10.5
    return 0;
}
```

---

## 10. 继承与多态

### 10.1 继承

```cpp
#include <iostream>
#include <string>

// 基类
class Animal {
protected:
    std::string name_;
    int age_;

public:
    Animal(const std::string& name, int age)
        : name_(name), age_(age) {}

    virtual ~Animal() = default;  // 虚析构函数（重要！）

    void eat() const {
        std::cout << name_ << " is eating." << std::endl;
    }

    virtual void speak() const {
        std::cout << name_ << " makes a sound." << std::endl;
    }

    virtual std::string getType() const = 0;  // 纯虚函数 → 抽象类

    const std::string& getName() const { return name_; }
};

// 公有继承（最常用）
class Dog : public Animal {
private:
    std::string breed_;

public:
    Dog(const std::string& name, int age, const std::string& breed)
        : Animal(name, age), breed_(breed) {}

    // 重写基类虚函数
    void speak() const override {
        std::cout << name_ << " says: Woof!" << std::endl;
    }

    std::string getType() const override { return "Dog"; }

    void fetch() const {
        std::cout << name_ << " fetches the ball!" << std::endl;
    }
};

class Cat : public Animal {
public:
    Cat(const std::string& name, int age)
        : Animal(name, age) {}

    void speak() const override {
        std::cout << name_ << " says: Meow!" << std::endl;
    }

    std::string getType() const override { return "Cat"; }
};

int main() {
    // Animal a("Test", 1);  // 编译错误！不能实例化抽象类

    Dog dog("Buddy", 3, "Golden Retriever");
    Cat cat("Whiskers", 5);

    dog.eat();      // Buddy is eating.
    dog.speak();    // Buddy says: Woof!
    dog.fetch();    // Buddy fetches the ball!

    cat.eat();      // Whiskers is eating.
    cat.speak();    // Whiskers says: Meow!

    std::cout << dog.getType() << std::endl;  // Dog
    std::cout << cat.getType() << std::endl;  // Cat

    return 0;
}
```

### 10.2 多态

```cpp
#include <iostream>
#include <vector>
#include <memory>

// 基类（同上 Animal 定义）
class Shape {
public:
    virtual ~Shape() = default;
    virtual double area() const = 0;
    virtual double perimeter() const = 0;
    virtual void describe() const {
        std::cout << "Area: " << area()
                  << ", Perimeter: " << perimeter() << std::endl;
    }
};

class Circle : public Shape {
    double radius_;
public:
    Circle(double r) : radius_(r) {}
    double area() const override { return 3.14159265 * radius_ * radius_; }
    double perimeter() const override { return 2 * 3.14159265 * radius_; }
};

class Rectangle : public Shape {
    double width_, height_;
public:
    Rectangle(double w, double h) : width_(w), height_(h) {}
    double area() const override { return width_ * height_; }
    double perimeter() const override { return 2 * (width_ + height_); }
};

class Triangle : public Shape {
    double a_, b_, c_;  // 三条边
public:
    Triangle(double a, double b, double c) : a_(a), b_(b), c_(c) {}
    double area() const override {
        double s = (a_ + b_ + c_) / 2.0;
        return std::sqrt(s * (s - a_) * (s - b_) * (s - c_));  // 海伦公式
    }
    double perimeter() const override { return a_ + b_ + c_; }
};

int main() {
    // 多态：基类指针/引用指向派生类对象
    std::vector<std::unique_ptr<Shape>> shapes;
    shapes.push_back(std::make_unique<Circle>(5.0));
    shapes.push_back(std::make_unique<Rectangle>(4.0, 6.0));
    shapes.push_back(std::make_unique<Triangle>(3.0, 4.0, 5.0));

    double totalArea = 0;
    for (const auto& shape : shapes) {
        shape->describe();  // 动态多态：运行时调用正确的函数
        totalArea += shape->area();
    }
    std::cout << "Total area: " << totalArea << std::endl;

    // RTTI（运行时类型识别）
    Shape* p = shapes[0].get();
    if (auto* c = dynamic_cast<Circle*>(p)) {
        std::cout << "It's a circle!" << std::endl;
    }

    return 0;
}
```

### 10.3 继承方式与菱形继承

```cpp
#include <iostream>

// 继承方式
class Base {
public:    int a = 1;
protected: int b = 2;
private:   int c = 3;
};

class PubDerived  : public Base    { /* a public,    b protected, c 不可访问 */ };
class ProDerived  : protected Base { /* a protected, b protected, c 不可访问 */ };
class PriDerived  : private Base   { /* a private,   b private,   c 不可访问 */ };

// ===== 菱形继承问题 =====
class Animal2 {
public:
    int age = 0;
    void eat() { std::cout << "eating" << std::endl; }
};

class Mammal : public Animal2 { /* ... */ };
class Bird   : public Animal2 { /* ... */ };

// 虚继承解决菱形继承
class Bat : public virtual Mammal, public virtual Bird {
    // 只有 一份 Animal2 的 age 和 eat()
};

int main() {
    Bat bat;
    bat.age = 5;         // 不会歧义，虚继承只有一份
    bat.eat();           // eating

    // 如果不用虚继承，bat.age 会报歧义错误

    return 0;
}
```

---

## 11. 模板编程

### 11.1 函数模板

```cpp
#include <iostream>
#include <string>

// 函数模板
template <typename T>
T maximum(T a, T b) {
    return (a > b) ? a : b;
}

// 多类型参数
template <typename T, typename U>
auto add(T a, U b) -> decltype(a + b) {  // 尾置返回类型
    return a + b;
}

// 模板特化
template <>
std::string maximum<std::string>(std::string a, std::string b) {
    return (a.length() > b.length()) ? a : b;
}

// 非类型模板参数
template <int N>
int factorial() {
    return N * factorial<N - 1>();
}

template <>
int factorial<0>() { return 1; }

// 变参模板（C++11）
template <typename T>
T sum(T t) { return t; }

template <typename T, typename... Args>
T sum(T first, Args... rest) {
    return first + sum(rest...);
}

int main() {
    std::cout << maximum(3, 5)          << std::endl;  // 5
    std::cout << maximum(3.14, 2.72)    << std::endl;  // 3.14
    std::cout << maximum<std::string>("abc", "ab") << std::endl;  // abc (更长)

    std::cout << add(3, 4.5) << std::endl;   // 7.5

    std::cout << factorial<5>() << std::endl; // 120

    std::cout << sum(1, 2, 3, 4, 5) << std::endl;  // 15

    return 0;
}
```

### 11.2 类模板

```cpp
#include <iostream>
#include <stdexcept>

template <typename T>
class Stack {
private:
    static const int MAX_SIZE = 100;
    T data_[MAX_SIZE];
    int top_;

public:
    Stack() : top_(-1) {}

    void push(const T& item) {
        if (top_ >= MAX_SIZE - 1) {
            throw std::overflow_error("Stack overflow");
        }
        data_[++top_] = item;
    }

    T pop() {
        if (empty()) {
            throw std::underflow_error("Stack underflow");
        }
        return data_[top_--];
    }

    const T& peek() const {
        if (empty()) throw std::underflow_error("Stack is empty");
        return data_[top_];
    }

    bool empty() const { return top_ < 0; }
    int size() const { return top_ + 1; }
};

// 类模板的默认参数
template <typename T, typename Container = Stack<T>>
class StackManager {
    Container container_;
public:
    void push(const T& item) { container_.push(item); }
    T pop() { return container_.pop(); }
    bool empty() const { return container_.empty(); }
};

int main() {
    Stack<int> intStack;
    intStack.push(10);
    intStack.push(20);
    intStack.push(30);
    std::cout << intStack.pop() << std::endl;  // 30
    std::cout << intStack.peek() << std::endl; // 20

    Stack<std::string> strStack;
    strStack.push("Hello");
    strStack.push("World");
    std::cout << strStack.pop() << std::endl;  // World

    return 0;
}
```

### 11.3 Concepts（C++20）

```cpp
#include <iostream>
#include <concepts>
#include <string>

// 定义概念
template <typename T>
concept Numeric = std::integral<T> || std::floating_point<T>;

template <typename T>
concept Hashable = requires(T a) {
    { std::hash<T>{}(a) } -> std::convertible_to<std::size_t>;
};

// 使用概念约束模板
template <Numeric T>
T add(T a, T b) {
    return a + b;
}

// 简写语法（C++20）
auto multiply(Numeric auto a, Numeric auto b) {
    return a * b;
}

// requires 子句
template <typename T>
    requires std::copy_constructible<T> && std::equality_comparable<T>
bool isEqual(const T& a, const T& b) {
    return a == b;
}

int main() {
    std::cout << add(3, 5) << std::endl;        // 8
    std::cout << add(3.14, 2.86) << std::endl;  // 6.0
    std::cout << multiply(3, 4.5) << std::endl; // 13.5
    std::cout << isEqual(std::string("abc"), std::string("abc")) << std::endl;  // 1

    // add("a", "b");  // 编译错误！string 不满足 Numeric 概念

    return 0;
}
```

---

## 12. STL 标准模板库

### 12.1 序列容器

```cpp
#include <iostream>
#include <vector>
#include <list>
#include <deque>
#include <array>
#include <forward_list>

int main() {
    // ===== vector（动态数组，最常用）=====
    std::vector<int> v;
    v.push_back(10);
    v.push_back(20);
    v.push_back(30);
    v.emplace_back(40);  // 原地构造，效率更高

    std::cout << "size: " << v.size() << std::endl;         // 4
    std::cout << "capacity: " << v.capacity() << std::endl;
    std::cout << "front: " << v.front() << std::endl;       // 10
    std::cout << "back: " << v.back() << std::endl;         // 40
    std::cout << "at(1): " << v.at(1) << std::endl;         // 20

    // 遍历
    for (auto it = v.begin(); it != v.end(); ++it) {
        std::cout << *it << " ";
    }
    std::cout << std::endl;

    for (auto& n : v) { std::cout << n << " "; }
    std::cout << std::endl;

    // 初始化
    std::vector<int> v2 = {5, 3, 1, 4, 2};
    std::vector<int> v3(10, 0);    // 10 个 0
    std::vector<int> v4(v2.begin(), v2.end());

    // 删除
    v.pop_back();                    // 删除末尾
    v.erase(v.begin());              // 删除第一个
    v.erase(v.begin(), v.begin() + 1);  // 删除范围

    // 插入
    v.insert(v.begin(), 100);
    v.insert(v.begin() + 1, 3, 200);  // 插入 3 个 200

    // ===== deque（双端队列）=====
    std::deque<int> dq;
    dq.push_back(1);
    dq.push_front(0);
    dq.push_back(2);
    // 支持 O(1) 头尾插入

    // ===== list（双向链表）=====
    std::list<int> lst = {3, 1, 4, 1, 5};
    lst.push_back(9);
    lst.push_front(0);
    lst.sort();
    lst.unique();   // 去除连续重复元素
    lst.reverse();

    for (auto& n : lst) std::cout << n << " ";
    std::cout << std::endl;

    // ===== forward_list（单向链表，C++11）=====
    std::forward_list<int> fl = {1, 2, 3};
    fl.push_front(0);
    fl.emplace_front(-1);

    return 0;
}
```

### 12.2 关联容器

```cpp
#include <iostream>
#include <set>
#include <map>
#include <unordered_set>
#include <unordered_map>

int main() {
    // ===== set（有序集合，自动排序，无重复）=====
    std::set<int> s = {5, 3, 1, 4, 2, 3};
    s.insert(6);
    s.erase(3);

    for (auto& n : s) std::cout << n << " ";
    std::cout << std::endl;  // 1 2 4 5 6

    auto it = s.find(4);
    if (it != s.end()) std::cout << "found: " << *it << std::endl;
    std::cout << "count(4): " << s.count(4) << std::endl;  // 1

    // ===== multiset（允许重复）=====
    std::multiset<int> ms = {1, 1, 2, 2, 3};
    std::cout << "count(1): " << ms.count(1) << std::endl;  // 2

    // ===== map（有序键值对）=====
    std::map<std::string, int> ages;
    ages["Alice"] = 25;
    ages["Bob"] = 30;
    ages.insert({"Charlie", 35});
    ages.emplace("Diana", 28);

    // 遍历
    for (const auto& [name, age] : ages) {  // 结构化绑定（C++17）
        std::cout << name << ": " << age << std::endl;
    }

    // 查找
    auto mapIt = ages.find("Bob");
    if (mapIt != ages.end()) {
        std::cout << "Bob is " << mapIt->second << std::endl;
    }

    // 安全访问
    if (ages.count("Eve")) {
        std::cout << ages["Eve"] << std::endl;
    }

    // [] 会自动插入不存在的键（注意！）
    // ages["Eve"];  // 会插入 Eve -> 0

    // at() 不会插入，但键不存在会抛异常
    // ages.at("Eve");  // 抛 std::out_of_range

    // ===== unordered_set / unordered_map（哈希表，O(1) 平均查找）=====
    std::unordered_map<std::string, double> prices;
    prices["apple"] = 3.5;
    prices["banana"] = 2.0;
    prices["cherry"] = 8.0;

    for (const auto& [item, price] : prices) {
        std::cout << item << ": $" << price << std::endl;
    }

    return 0;
}
```

### 12.3 容器适配器

```cpp
#include <iostream>
#include <stack>
#include <queue>
#include <deque>

int main() {
    // ===== stack（栈：后进先出 LIFO）=====
    std::stack<int> stk;
    stk.push(10);
    stk.push(20);
    stk.push(30);
    std::cout << "top: " << stk.top() << std::endl;  // 30
    stk.pop();
    std::cout << "top: " << stk.top() << std::endl;  // 20
    std::cout << "size: " << stk.size() << std::endl; // 2

    // ===== queue（队列：先进先出 FIFO）=====
    std::queue<std::string> q;
    q.push("first");
    q.push("second");
    q.push("third");
    std::cout << "front: " << q.front() << std::endl;  // first
    std::cout << "back:  " << q.back()  << std::endl;  // third
    q.pop();
    std::cout << "front: " << q.front() << std::endl;  // second

    // ===== priority_queue（优先队列，默认大顶堆）=====
    std::priority_queue<int> pq;
    pq.push(30);
    pq.push(10);
    pq.push(50);
    pq.push(20);
    std::cout << "max: " << pq.top() << std::endl;  // 50
    pq.pop();
    std::cout << "max: " << pq.top() << std::endl;  // 30

    // 小顶堆
    std::priority_queue<int, std::vector<int>, std::greater<int>> minPQ;
    minPQ.push(30);
    minPQ.push(10);
    minPQ.push(50);
    std::cout << "min: " << minPQ.top() << std::endl;  // 10

    return 0;
}
```

### 12.4 常用算法

```cpp
#include <iostream>
#include <vector>
#include <algorithm>
#include <numeric>
#include <functional>

int main() {
    std::vector<int> v = {5, 2, 8, 1, 9, 3, 7, 4, 6};

    // 排序
    std::sort(v.begin(), v.end());
    for (auto n : v) std::cout << n << " ";
    std::cout << std::endl;  // 1 2 3 4 5 6 7 8 9

    std::sort(v.begin(), v.end(), std::greater<int>());
    // 9 8 7 6 5 4 3 2 1

    // 二分查找（要求已排序）
    std::sort(v.begin(), v.end());
    bool found = std::binary_search(v.begin(), v.end(), 5);
    std::cout << "found 5: " << found << std::endl;  // 1

    // 查找
    auto it = std::find(v.begin(), v.end(), 7);
    if (it != v.end()) {
        std::cout << "found at index: " << (it - v.begin()) << std::endl;
    }

    // 计数
    int cnt = std::count_if(v.begin(), v.end(), [](int n) { return n > 5; });
    std::cout << "count > 5: " << cnt << std::endl;  // 4

    // 最大最小
    auto [minIt, maxIt] = std::minmax_element(v.begin(), v.end());
    std::cout << "min: " << *minIt << ", max: " << *maxIt << std::endl;

    // 累加
    int sum = std::accumulate(v.begin(), v.end(), 0);
    std::cout << "sum: " << sum << std::endl;  // 45

    // 内积
    std::vector<int> a = {1, 2, 3}, b = {4, 5, 6};
    int dot = std::inner_product(a.begin(), a.end(), b.begin(), 0);
    std::cout << "dot product: " << dot << std::endl;  // 32

    // 反转
    std::reverse(v.begin(), v.end());

    // 去重（先排序）
    std::vector<int> dup = {1, 1, 2, 2, 3, 3};
    auto last = std::unique(dup.begin(), dup.end());
    dup.erase(last, dup.end());
    // dup = {1, 2, 3}

    // 替换
    std::replace(v.begin(), v.end(), 5, 50);  // 把 5 替换为 50

    // 分区
    std::vector<int> p = {1, 2, 3, 4, 5, 6};
    auto pivot = std::partition(p.begin(), p.end(), [](int n) { return n % 2 == 0; });
    // 偶数在前，奇数在后

    // for_each
    std::for_each(v.begin(), v.end(), [](int& n) { n *= 2; });

    // transform
    std::vector<int> result(v.size());
    std::transform(v.begin(), v.end(), result.begin(), [](int n) { return n * n; });

    // all_of, any_of, none_of
    bool allPos = std::all_of(v.begin(), v.end(), [](int n) { return n > 0; });
    bool anyNeg = std::any_of(v.begin(), v.end(), [](int n) { return n < 0; });

    return 0;
}
```

---

## 13. 异常处理

### 13.1 基本异常处理

```cpp
#include <iostream>
#include <stdexcept>
#include <string>

double divide(double a, double b) {
    if (b == 0) {
        throw std::invalid_argument("Division by zero!");
    }
    return a / b;
}

int main() {
    // try-catch
    try {
        double result = divide(10, 0);
        std::cout << result << std::endl;
    } catch (const std::invalid_argument& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Standard exception: " << e.what() << std::endl;
    } catch (...) {
        std::cerr << "Unknown exception" << std::endl;
    }

    // 异常捕获顺序：从具体到一般
    // catch(...) 必须放在最后

    std::cout << "Program continues..." << std::endl;

    return 0;
}
```

### 13.2 自定义异常

```cpp
#include <iostream>
#include <stdexcept>
#include <string>

class DatabaseException : public std::runtime_error {
    int errorCode_;
public:
    DatabaseException(const std::string& msg, int code)
        : std::runtime_error(msg), errorCode_(code) {}

    int getErrorCode() const { return errorCode_; }
};

class ConnectionException : public DatabaseException {
public:
    ConnectionException(const std::string& host)
        : DatabaseException("Cannot connect to " + host, 1001) {}
};

class QueryException : public DatabaseException {
    std::string query_;
public:
    QueryException(const std::string& query, const std::string& msg)
        : DatabaseException("Query failed: " + msg, 2001), query_(query) {}

    const std::string& getQuery() const { return query_; }
};

void connectToDatabase(const std::string& host) {
    if (host.empty()) {
        throw ConnectionException("localhost");
    }
}

void executeQuery(const std::string& query) {
    if (query.find("DROP") != std::string::npos) {
        throw QueryException(query, "DROP not allowed");
    }
}

int main() {
    try {
        connectToDatabase("");
    } catch (const ConnectionException& e) {
        std::cerr << "Connection error [" << e.getErrorCode() << "]: "
                  << e.what() << std::endl;
    }

    try {
        executeQuery("DROP TABLE users");
    } catch (const QueryException& e) {
        std::cerr << "Query error [" << e.getErrorCode() << "]: "
                  << e.what() << "\nQuery: " << e.getQuery() << std::endl;
    }

    return 0;
}
```

### 13.3 noexcept 与 RAII

```cpp
#include <iostream>
#include <stdexcept>

// noexcept 指定函数不抛异常
void safeFunction() noexcept {
    // 如果这里抛出异常，程序直接 std::terminate
}

// 条件 noexcept
template <typename T>
void swapValues(T& a, T& b) noexcept(noexcept(T(std::move(a)))) {
    T temp = std::move(a);
    a = std::move(b);
    b = std::move(temp);
}

// RAII 示例：资源获取即初始化
class FileHandle {
    FILE* file_;
public:
    FileHandle(const char* filename, const char* mode) {
        file_ = fopen(filename, mode);
        if (!file_) {
            throw std::runtime_error("Cannot open file");
        }
    }

    ~FileHandle() {  // 析构函数自动释放资源
        if (file_) {
            fclose(file_);
            std::cout << "File closed automatically" << std::endl;
        }
    }

    // 禁止拷贝
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;

    FILE* get() const { return file_; }
};

int main() {
    try {
        FileHandle fh("test.txt", "w");
        fprintf(fh.get(), "Hello, RAII!\n");
        // 即使这里抛异常，析构函数也会关闭文件
        // throw std::runtime_error("oops");
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
    // File closed automatically

    return 0;
}
```

---

## 14. 文件与流操作

### 14.1 文件读写

```cpp
#include <iostream>
#include <fstream>
#include <string>
#include <vector>

int main() {
    // ===== 写文件 =====
    {
        std::ofstream outFile("example.txt");
        if (!outFile) {
            std::cerr << "Cannot open file for writing" << std::endl;
            return 1;
        }
        outFile << "Hello, File!" << std::endl;
        outFile << "Line 2" << std::endl;
        outFile << 42 << " " << 3.14 << std::endl;
        // outFile 析构时自动关闭
    }

    // ===== 读文件 =====
    {
        std::ifstream inFile("example.txt");
        if (!inFile) {
            std::cerr << "Cannot open file for reading" << std::endl;
            return 1;
        }

        // 逐行读取
        std::string line;
        while (std::getline(inFile, line)) {
            std::cout << line << std::endl;
        }
    }

    // ===== 追加模式 =====
    {
        std::ofstream appendFile("example.txt", std::ios::app);
        appendFile << "Appended line" << std::endl;
    }

    // ===== 二进制读写 =====
    {
        // 写二进制
        struct Record {
            int id;
            char name[50];
            double score;
        };

        Record records[] = {
            {1, "Alice", 95.5},
            {2, "Bob", 88.0},
            {3, "Charlie", 72.5}
        };

        std::ofstream binOut("data.bin", std::ios::binary);
        binOut.write(reinterpret_cast<char*>(records), sizeof(records));
        binOut.close();

        // 读二进制
        std::ifstream binIn("data.bin", std::ios::binary);
        Record loaded[3];
        binIn.read(reinterpret_cast<char*>(loaded), sizeof(loaded));

        for (const auto& r : loaded) {
            std::cout << r.id << " " << r.name << " " << r.score << std::endl;
        }
    }

    // ===== stringstream =====
    {
        std::stringstream ss;
        ss << "Name: Alice" << std::endl;
        ss << "Age: 25" << std::endl;
        ss << "Score: 95.5" << std::endl;

        std::string content = ss.str();
        std::cout << content;

        // 解析
        std::string word;
        int age;
        ss.clear();
        ss.seekg(0);
        ss >> word >> word >> word;  // Name: Alice
        ss >> word >> age;            // Age: 25
        std::cout << "Parsed age: " << age << std::endl;
    }

    return 0;
}
```

### 14.2 流控制

```cpp
#include <iostream>
#include <iomanip>

int main() {
    // 格式化输出
    int n = 255;

    // 进制
    std::cout << std::dec << n << std::endl;     // 255
    std::cout << std::hex << n << std::endl;     // ff
    std::cout << std::oct << n << std::endl;     // 377
    std::cout << std::showbase << std::hex << n << std::endl;  // 0xff
    std::cout << std::dec;  // 恢复十进制

    // 浮点精度
    double pi = 3.14159265358979;
    std::cout << std::fixed << std::setprecision(2) << pi << std::endl;       // 3.14
    std::cout << std::scientific << std::setprecision(4) << pi << std::endl;  // 3.1416e+00

    // 宽度与填充
    std::cout << std::setw(10) << std::setfill('*') << 42 << std::endl;  // ********42
    std::cout << std::setw(10) << std::left << 42 << std::endl;          // 42********
    std::cout << std::setw(10) << std::right << 42 << std::endl;         // ********42

    // bool 输出
    std::cout << std::boolalpha << true << std::endl;   // true
    std::cout << std::noboolalpha << false << std::endl; // 0

    return 0;
}
```

---

## 15. 智能指针与内存管理

### 15.1 unique_ptr

```cpp
#include <iostream>
#include <memory>
#include <vector>

class Resource {
    std::string name_;
public:
    Resource(const std::string& n) : name_(n) {
        std::cout << name_ << " acquired" << std::endl;
    }
    ~Resource() {
        std::cout << name_ << " released" << std::endl;
    }
    void use() const { std::cout << "Using " << name_ << std::endl; }
};

int main() {
    // unique_ptr：独占所有权，不能拷贝，只能移动
    std::unique_ptr<Resource> up1 = std::make_unique<Resource>("Resource1");
    up1->use();

    // std::unique_ptr<Resource> up2 = up1;  // 编译错误！不能拷贝
    std::unique_ptr<Resource> up2 = std::move(up1);  // 移动所有权
    // up1 现在为 nullptr
    if (!up1) std::cout << "up1 is null" << std::endl;

    up2->use();

    // 自定义删除器
    auto deleter = [](Resource* p) {
        std::cout << "Custom delete" << std::endl;
        delete p;
    };
    std::unique_ptr<Resource, decltype(deleter)> up3(
        new Resource("Resource3"), deleter);

    // unique_ptr 数组
    auto arr = std::make_unique<int[]>(5);
    for (int i = 0; i < 5; i++) arr[i] = i * 10;

    // 存入容器
    std::vector<std::unique_ptr<Resource>> resources;
    resources.push_back(std::make_unique<Resource>("A"));
    resources.push_back(std::make_unique<Resource>("B"));

    for (const auto& r : resources) {
        r->use();
    }

    return 0;
}
// 离开作用域时自动释放所有资源
```

### 15.2 shared_ptr 与 weak_ptr

```cpp
#include <iostream>
#include <memory>

class Node {
public:
    std::string name;
    std::shared_ptr<Node> next;
    std::weak_ptr<Node> prev;  // weak_ptr 打破循环引用

    Node(const std::string& n) : name(n) {
        std::cout << name << " created" << std::endl;
    }
    ~Node() {
        std::cout << name << " destroyed" << std::endl;
    }
};

int main() {
    // shared_ptr：共享所有权，引用计数
    std::shared_ptr<Resource> sp1 = std::make_shared<Resource>("Shared");
    std::cout << "use_count: " << sp1.use_count() << std::endl;  // 1

    {
        std::shared_ptr<Resource> sp2 = sp1;  // 共享
        std::cout << "use_count: " << sp1.use_count() << std::endl;  // 2

        sp2->use();
    }  // sp2 离开作用域，引用计数减 1

    std::cout << "use_count: " << sp1.use_count() << std::endl;  // 1

    // weak_ptr：不影响引用计数的弱引用
    std::weak_ptr<Resource> wp = sp1;
    std::cout << "use_count: " << sp1.use_count() << std::endl;  // 1（不变）

    // 使用 weak_ptr 需要先 lock()
    if (auto locked = wp.lock()) {
        locked->use();  // 安全使用
    }

    // 循环引用问题
    {
        auto node1 = std::make_shared<Node>("Node1");
        auto node2 = std::make_shared<Node>("Node2");

        node1->next = node2;
        node2->prev = node1;  // 用 weak_ptr 而非 shared_ptr

        std::cout << "node1 use_count: " << node1.use_count() << std::endl;  // 1
        std::cout << "node2 use_count: " << node2.use_count() << std::endl;  // 2
    }
    // 两个节点都被正确销毁，不会内存泄漏

    return 0;
}
```

---

## 16. 多线程编程

### 16.1 线程基础

```cpp
#include <iostream>
#include <thread>
#include <vector>
#include <chrono>

void printNumbers(const std::string& name, int count) {
    for (int i = 0; i < count; i++) {
        std::cout << name << ": " << i << std::endl;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

int main() {
    // 创建线程
    std::thread t1(printNumbers, "Thread-A", 5);
    std::thread t2(printNumbers, "Thread-B", 5);

    // join：等待线程完成
    t1.join();
    t2.join();

    // detach：分离线程（后台运行）
    // std::thread t3(printNumbers, "Detached", 3);
    // t3.detach();

    // Lambda 线程
    std::thread t3([]() {
        std::cout << "Lambda thread" << std::endl;
    });
    t3.join();

    // 硬件并发数
    std::cout << "Hardware concurrency: "
              << std::thread::hardware_concurrency() << std::endl;

    return 0;
}
```

### 16.2 互斥锁与同步

```cpp
#include <iostream>
#include <thread>
#include <mutex>
#include <vector>

std::mutex mtx;
int sharedCounter = 0;

// 互斥锁保护共享资源
void incrementWithMutex(int n) {
    for (int i = 0; i < n; i++) {
        std::lock_guard<std::mutex> lock(mtx);  // RAII 自动加锁/解锁
        sharedCounter++;
    }
}

// unique_lock（更灵活，可以手动 lock/unlock）
void incrementWithUniqueLock(int n) {
    for (int i = 0; i < n; i++) {
        std::unique_lock<std::mutex> lock(mtx);
        sharedCounter++;
        lock.unlock();  // 提前解锁
        // 做其他不需要锁的操作...
        lock.lock();    // 重新加锁
    }
}

// 递归锁（同一线程可以多次加锁）
std::recursive_mutex rmtx;
void recursiveFunction(int depth) {
    if (depth <= 0) return;
    std::lock_guard<std::recursive_mutex> lock(rmtx);
    recursiveFunction(depth - 1);
}

// 死锁避免
std::mutex mtx1, mtx2;
void taskA() {
    std::lock(mtx1, mtx2);  // 同时锁定，避免死锁
    std::lock_guard<std::mutex> lk1(mtx1, std::adopt_lock);
    std::lock_guard<std::mutex> lk2(mtx2, std::adopt_lock);
    // 或使用 scoped_lock（C++17）
    // std::scoped_lock lock(mtx1, mtx2);
    std::cout << "Task A" << std::endl;
}

int main() {
    const int numThreads = 4;
    const int increments = 100000;

    std::vector<std::thread> threads;
    for (int i = 0; i < numThreads; i++) {
        threads.emplace_back(incrementWithMutex, increments);
    }

    for (auto& t : threads) t.join();

    std::cout << "Expected: " << numThreads * increments << std::endl;
    std::cout << "Actual:   " << sharedCounter << std::endl;

    return 0;
}
```

### 16.3 条件变量与异步

```cpp
#include <iostream>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <future>

// 生产者-消费者模型
std::mutex mtx;
std::condition_variable cv;
std::queue<int> taskQueue;
bool finished = false;

void producer(int count) {
    for (int i = 0; i < count; i++) {
        {
            std::lock_guard<std::mutex> lock(mtx);
            taskQueue.push(i);
            std::cout << "Produced: " << i << std::endl;
        }
        cv.notify_one();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    {
        std::lock_guard<std::mutex> lock(mtx);
        finished = true;
    }
    cv.notify_all();
}

void consumer(const std::string& name) {
    while (true) {
        std::unique_lock<std::mutex> lock(mtx);
        cv.wait(lock, [] { return !taskQueue.empty() || finished; });

        while (!taskQueue.empty()) {
            int task = taskQueue.front();
            taskQueue.pop();
            lock.unlock();
            std::cout << name << " consumed: " << task << std::endl;
            lock.lock();
        }

        if (finished && taskQueue.empty()) break;
    }
}

// async / future
int computeSum(int n) {
    int sum = 0;
    for (int i = 1; i <= n; i++) sum += i;
    return sum;
}

int main() {
    // 生产者消费者
    std::thread prod(producer, 10);
    std::thread cons1(consumer, "Consumer-1");
    std::thread cons2(consumer, "Consumer-2");

    prod.join();
    cons1.join();
    cons2.join();

    // std::async
    std::future<int> result = std::async(std::launch::async, computeSum, 1000);
    std::cout << "Sum 1..1000 = " << result.get() << std::endl;

    // std::promise
    std::promise<int> prom;
    std::future<int> fut = prom.get_future();

    std::thread t([&prom]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        prom.set_value(42);
    });

    std::cout << "Promise result: " << fut.get() << std::endl;
    t.join();

    return 0;
}
```

---

## 17. C++11/14/17/20 新特性

### 17.1 移动语义与右值引用

```cpp
#include <iostream>
#include <cstring>
#include <utility>
#include <vector>

class Buffer {
    char* data_;
    size_t size_;

public:
    // 构造函数
    Buffer(size_t size) : size_(size), data_(new char[size]) {
        std::cout << "Constructed (" << size_ << " bytes)" << std::endl;
    }

    // 拷贝构造（深拷贝，代价高）
    Buffer(const Buffer& other) : size_(other.size_), data_(new char[other.size_]) {
        std::memcpy(data_, other.data_, size_);
        std::cout << "Copied (" << size_ << " bytes)" << std::endl;
    }

    // 移动构造（转移所有权，O(1)）
    Buffer(Buffer&& other) noexcept : data_(other.data_), size_(other.size_) {
        other.data_ = nullptr;
        other.size_ = 0;
        std::cout << "Moved (" << size_ << " bytes)" << std::endl;
    }

    // 移动赋值
    Buffer& operator=(Buffer&& other) noexcept {
        if (this != &other) {
            delete[] data_;
            data_ = other.data_;
            size_ = other.size_;
            other.data_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    ~Buffer() {
        delete[] data_;
    }

    size_t size() const { return size_; }
};

// 返回局部对象时编译器会自动使用移动语义
Buffer createBuffer(size_t size) {
    Buffer buf(size);
    return buf;  // 移动（或 RVO 优化）
}

int main() {
    Buffer b1(1024);
    Buffer b2 = b1;            // 拷贝
    Buffer b3 = std::move(b1); // 移动，b1 不再有效
    Buffer b4 = createBuffer(2048); // 移动（或 RVO）

    // std::move 将左值转为右值引用
    std::vector<std::string> vec;
    std::string s = "Hello World";
    vec.push_back(std::move(s));  // 移动 s，避免拷贝
    // s 现在为空

    std::cout << "s = \"" << s << "\"" << std::endl;  // s = ""

    return 0;
}
```

### 17.2 结构化绑定与 optional（C++17）

```cpp
#include <iostream>
#include <tuple>
#include <optional>   // C++17
#include <variant>    // C++17
#include <any>        // C++17
#include <map>
#include <string>

// 结构化绑定
std::tuple<int, double, std::string> getData() {
    return {42, 3.14, "hello"};
}

struct Point {
    double x, y;
};

// optional：安全表示可能没有值
std::optional<int> parseInt(const std::string& s) {
    try {
        return std::stoi(s);
    } catch (...) {
        return std::nullopt;
    }
}

// variant：类型安全的 union
using Value = std::variant<int, double, std::string>;

void printValue(const Value& v) {
    std::visit([](const auto& val) {
        std::cout << val << std::endl;
    }, v);
}

int main() {
    // 结构化绑定
    auto [id, score, name] = getData();
    std::cout << id << " " << score << " " << name << std::endl;

    // 绑定 pair/tuple
    std::map<std::string, int> m = {{"a", 1}, {"b", 2}};
    for (const auto& [key, value] : m) {
        std::cout << key << ": " << value << std::endl;
    }

    // 绑定结构体
    Point p{1.0, 2.0};
    auto [px, py] = p;
    std::cout << px << ", " << py << std::endl;

    // optional
    auto result = parseInt("123");
    if (result.has_value()) {
        std::cout << "Parsed: " << result.value() << std::endl;
    }

    auto bad = parseInt("abc");
    if (!bad) {
        std::cout << "Parse failed" << std::endl;
    }

    // optional 可以用 value_or 提供默认值
    int val = bad.value_or(-1);
    std::cout << "value_or: " << val << std::endl;  // -1

    // variant
    Value v1 = 42;
    Value v2 = 3.14;
    Value v3 = std::string("hello");

    printValue(v1);  // 42
    printValue(v2);  // 3.14
    printValue(v3);  // hello

    // any
    std::any a = 42;
    std::cout << std::any_cast<int>(a) << std::endl;  // 42
    a = std::string("hello");
    std::cout << std::any_cast<std::string>(a) << std::endl;  // hello

    return 0;
}
```

### 17.3 Ranges（C++20）

```cpp
#include <iostream>
#include <vector>
#include <ranges>
#include <algorithm>

int main() {
    std::vector<int> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

    // views::filter + views::transform（惰性求值）
    auto result = data
        | std::views::filter([](int n) { return n % 2 == 0; })
        | std::views::transform([](int n) { return n * n; });

    for (auto n : result) {
        std::cout << n << " ";
    }
    std::cout << std::endl;  // 4 16 36 64 100

    // views::iota 生成序列
    auto range = std::views::iota(1, 11);  // 1 到 10
    for (auto n : range | std::views::filter([](int n) { return n > 5; })) {
        std::cout << n << " ";
    }
    std::cout << std::endl;  // 6 7 8 9 10

    // views::take / views::drop
    auto first3 = data | std::views::take(3);
    auto skip3  = data | std::views::drop(3);

    for (auto n : first3) std::cout << n << " ";  // 1 2 3
    std::cout << std::endl;
    for (auto n : skip3) std::cout << n << " ";   // 4 5 6 7 8 9 10
    std::cout << std::endl;

    // views::reverse
    for (auto n : data | std::views::reverse | std::views::take(3)) {
        std::cout << n << " ";
    }
    std::cout << std::endl;  // 10 9 8

    return 0;
}
```

---

## 18. 综合实战示例

### 18.1 学生成绩管理系统

```cpp
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <numeric>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <memory>
#include <map>

// ==================== 学生类 ====================
class Student {
    int id_;
    std::string name_;
    std::vector<double> scores_;

public:
    Student(int id, const std::string& name)
        : id_(id), name_(name) {}

    void addScore(double score) { scores_.push_back(score); }

    int getId() const { return id_; }
    const std::string& getName() const { return name_; }
    const std::vector<double>& getScores() const { return scores_; }

    double average() const {
        if (scores_.empty()) return 0.0;
        return std::accumulate(scores_.begin(), scores_.end(), 0.0) / scores_.size();
    }

    double highest() const {
        if (scores_.empty()) return 0.0;
        return *std::max_element(scores_.begin(), scores_.end());
    }

    double lowest() const {
        if (scores_.empty()) return 0.0;
        return *std::min_element(scores_.begin(), scores_.end());
    }

    // 序列化为字符串
    std::string serialize() const {
        std::ostringstream oss;
        oss << id_ << "," << name_;
        for (auto s : scores_) oss << "," << s;
        return oss.str();
    }

    // 从字符串反序列化
    static Student deserialize(const std::string& line) {
        std::istringstream iss(line);
        std::string token;

        std::getline(iss, token, ',');
        int id = std::stoi(token);

        std::getline(iss, token, ',');
        std::string name = token;

        Student s(id, name);
        while (std::getline(iss, token, ',')) {
            s.addScore(std::stod(token));
        }
        return s;
    }

    void display() const {
        std::cout << std::left << std::setw(6) << id_
                  << std::setw(12) << name_
                  << "Avg: " << std::fixed << std::setprecision(1) << std::setw(6) << average()
                  << "High: " << std::setw(6) << highest()
                  << "Low: " << std::setw(6) << lowest()
                  << "Scores: ";
        for (auto s : scores_) std::cout << s << " ";
        std::cout << std::endl;
    }
};

// ==================== 管理系统类 ====================
class StudentManager {
    std::vector<Student> students_;
    std::string filename_;

public:
    StudentManager(const std::string& filename = "students.csv")
        : filename_(filename) {}

    void addStudent(const Student& student) {
        students_.push_back(student);
    }

    Student* findById(int id) {
        auto it = std::find_if(students_.begin(), students_.end(),
            [id](const Student& s) { return s.getId() == id; });
        return (it != students_.end()) ? &(*it) : nullptr;
    }

    bool removeById(int id) {
        auto it = std::remove_if(students_.begin(), students_.end(),
            [id](const Student& s) { return s.getId() == id; });
        if (it != students_.end()) {
            students_.erase(it, students_.end());
            return true;
        }
        return false;
    }

    // 按平均分排序
    void sortByAverage(bool descending = true) {
        std::sort(students_.begin(), students_.end(),
            [descending](const Student& a, const Student& b) {
                return descending ? a.average() > b.average()
                                  : a.average() < b.average();
            });
    }

    // 获取统计信息
    void statistics() const {
        if (students_.empty()) {
            std::cout << "没有学生数据" << std::endl;
            return;
        }

        std::vector<double> avgs;
        for (const auto& s : students_) avgs.push_back(s.average());

        double totalAvg = std::accumulate(avgs.begin(), avgs.end(), 0.0) / avgs.size();
        auto [minIt, maxIt] = std::minmax_element(avgs.begin(), avgs.end());

        // 按等级统计
        std::map<std::string, int> gradeCount;
        for (auto avg : avgs) {
            if (avg >= 90) gradeCount["优秀(A)"]++;
            else if (avg >= 80) gradeCount["良好(B)"]++;
            else if (avg >= 70) gradeCount["中等(C)"]++;
            else if (avg >= 60) gradeCount["及格(D)"]++;
            else gradeCount["不及格(F)"]++;
        }

        std::cout << "\n===== 统计信息 =====" << std::endl;
        std::cout << "总人数: " << students_.size() << std::endl;
        std::cout << "平均分: " << std::fixed << std::setprecision(1) << totalAvg << std::endl;
        std::cout << "最高平均分: " << *maxIt << std::endl;
        std::cout << "最低平均分: " << *minIt << std::endl;
        std::cout << "\n等级分布:" << std::endl;
        for (const auto& [grade, count] : gradeCount) {
            std::cout << "  " << grade << ": " << count << " 人" << std::endl;
        }
    }

    // 保存到文件
    void saveToFile() const {
        std::ofstream file(filename_);
        if (!file) {
            std::cerr << "无法打开文件: " << filename_ << std::endl;
            return;
        }
        for (const auto& s : students_) {
            file << s.serialize() << "\n";
        }
        std::cout << "已保存 " << students_.size() << " 条记录到 " << filename_ << std::endl;
    }

    // 从文件加载
    void loadFromFile() {
        std::ifstream file(filename_);
        if (!file) return;

        students_.clear();
        std::string line;
        while (std::getline(file, line)) {
            if (!line.empty()) {
                students_.push_back(Student::deserialize(line));
            }
        }
        std::cout << "已加载 " << students_.size() << " 条记录" << std::endl;
    }

    void displayAll() const {
        std::cout << "\n===== 学生成绩列表 =====" << std::endl;
        std::cout << std::left << std::setw(6) << "ID"
                  << std::setw(12) << "姓名"
                  << "平均分     最高分    最低分    各科成绩" << std::endl;
        std::cout << std::string(70, '-') << std::endl;
        for (const auto& s : students_) {
            s.display();
        }
    }
};

// ==================== 主函数 ====================
int main() {
    StudentManager mgr("students.csv");

    // 添加学生
    Student s1(1, "张三");
    s1.addScore(85); s1.addScore(90); s1.addScore(78);
    mgr.addStudent(s1);

    Student s2(2, "李四");
    s2.addScore(92); s2.addScore(88); s2.addScore(95);
    mgr.addStudent(s2);

    Student s3(3, "王五");
    s3.addScore(70); s3.addScore(65); s3.addScore(72);
    mgr.addStudent(s3);

    Student s4(4, "赵六");
    s4.addScore(55); s4.addScore(60); s4.addScore(58);
    mgr.addStudent(s4);

    Student s5(5, "钱七");
    s5.addScore(98); s5.addScore(95); s5.addScore(100);
    mgr.addStudent(s5);

    // 显示所有学生
    mgr.displayAll();

    // 按平均分排序后显示
    mgr.sortByAverage();
    std::cout << "\n按平均分降序排列：" << std::endl;
    mgr.displayAll();

    // 统计信息
    mgr.statistics();

    // 查找学生
    auto* found = mgr.findById(3);
    if (found) {
        std::cout << "\n查找 ID=3：" << std::endl;
        found->display();
    }

    // 保存到文件
    mgr.saveToFile();

    return 0;
}
```

### 18.2 简易智能指针实现

```cpp
#include <iostream>
#include <utility>

template <typename T>
class UniquePtr {
    T* ptr_;

public:
    explicit UniquePtr(T* p = nullptr) : ptr_(p) {}

    // 析构
    ~UniquePtr() { delete ptr_; }

    // 禁止拷贝
    UniquePtr(const UniquePtr&) = delete;
    UniquePtr& operator=(const UniquePtr&) = delete;

    // 移动语义
    UniquePtr(UniquePtr&& other) noexcept : ptr_(other.ptr_) {
        other.ptr_ = nullptr;
    }

    UniquePtr& operator=(UniquePtr&& other) noexcept {
        if (this != &other) {
            delete ptr_;
            ptr_ = other.ptr_;
            other.ptr_ = nullptr;
        }
        return *this;
    }

    // 解引用
    T& operator*() const { return *ptr_; }
    T* operator->() const { return ptr_; }
    T* get() const { return ptr_; }

    // 布尔转换
    explicit operator bool() const { return ptr_ != nullptr; }

    // release：释放所有权
    T* release() {
        T* tmp = ptr_;
        ptr_ = nullptr;
        return tmp;
    }

    // reset：替换管理的对象
    void reset(T* p = nullptr) {
        delete ptr_;
        ptr_ = p;
    }
};

// 辅助函数（类似 std::make_unique）
template <typename T, typename... Args>
UniquePtr<T> makeUnique(Args&&... args) {
    return UniquePtr<T>(new T(std::forward<Args>(args)...));
}

// 测试类
class Resource {
    std::string name_;
public:
    Resource(const std::string& n) : name_(n) {
        std::cout << name_ << " created" << std::endl;
    }
    ~Resource() {
        std::cout << name_ << " destroyed" << std::endl;
    }
    void greet() const { std::cout << "Hello from " << name_ << std::endl; }
};

int main() {
    {
        auto p1 = makeUnique<Resource>("Alice");
        p1->greet();

        // auto p2 = p1;            // 编译错误：禁止拷贝
        auto p2 = std::move(p1);    // 移动

        if (!p1) std::cout << "p1 is null" << std::endl;
        p2->greet();

        auto p3 = makeUnique<Resource>("Charlie");
        p3.reset(new Resource("Diana"));  // 销毁 Charlie，管理 Diana
    }
    // 离开作用域，自动销毁所有资源

    return 0;
}
```

### 18.3 观察者模式

```cpp
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
#include <functional>
#include <map>

// 事件总线（观察者模式）
class EventBus {
    using Handler = std::function<void(const std::string&)>;
    std::map<std::string, std::vector<Handler>> listeners_;

public:
    // 订阅事件
    void subscribe(const std::string& event, Handler handler) {
        listeners_[event].push_back(handler);
    }

    // 发布事件
    void publish(const std::string& event, const std::string& data = "") {
        auto it = listeners_.find(event);
        if (it != listeners_.end()) {
            for (auto& handler : it->second) {
                handler(data);
            }
        }
    }
};

// 示例：用户系统
class UserService {
    EventBus& bus_;

public:
    UserService(EventBus& bus) : bus_(bus) {}

    void registerUser(const std::string& username) {
        std::cout << "[UserService] 用户注册: " << username << std::endl;
        bus_.publish("user_registered", username);
    }

    void loginUser(const std::string& username) {
        std::cout << "[UserService] 用户登录: " << username << std::endl;
        bus_.publish("user_logged_in", username);
    }
};

// 邮件服务（观察者）
class EmailService {
public:
    void onUserRegistered(const std::string& username) {
        std::cout << "[EmailService] 发送欢迎邮件给: " << username << std::endl;
    }
};

// 日志服务（观察者）
class LogService {
public:
    void onEvent(const std::string& data) {
        std::cout << "[LogService] 记录事件: " << data << std::endl;
    }
};

// 积分服务（观察者）
class PointsService {
public:
    void onUserRegistered(const std::string& username) {
        std::cout << "[PointsService] 赠送 " << username << " 100 积分" << std::endl;
    }
};

int main() {
    EventBus bus;

    // 创建观察者
    EmailService emailSvc;
    LogService logSvc;
    PointsService pointsSvc;

    // 注册事件处理
    bus.subscribe("user_registered", [&](const std::string& data) {
        emailSvc.onUserRegistered(data);
    });
    bus.subscribe("user_registered", [&](const std::string& data) {
        logSvc.onEvent("注册: " + data);
    });
    bus.subscribe("user_registered", [&](const std::string& data) {
        pointsSvc.onUserRegistered(data);
    });
    bus.subscribe("user_logged_in", [&](const std::string& data) {
        logSvc.onEvent("登录: " + data);
    });

    // 触发事件
    UserService userService(bus);
    userService.registerUser("Alice");
    std::cout << "---" << std::endl;
    userService.loginUser("Alice");
    std::cout << "---" << std::endl;
    userService.registerUser("Bob");

    return 0;
}
```

---

## 附录：C++ 编码最佳实践

| 序号 | 实践 | 说明 |
|------|------|------|
| 1 | 优先使用 `auto` | 减少冗余类型声明 |
| 2 | 优先使用 `{}` 初始化 | 防止窄化转换 |
| 3 | 用 `nullptr` 代替 `NULL` | 类型安全 |
| 4 | 用 `enum class` 代替 `enum` | 避免命名污染 |
| 5 | 用智能指针代替裸指针 | 避免内存泄漏 |
| 6 | 用 `std::string` 代替 `char*` | 安全、方便 |
| 7 | 用 `std::array`/`std::vector` 代替 C 数组 | 有边界检查和丰富接口 |
| 8 | RAII 管理资源 | 构造获取，析构释放 |
| 9 | 用 `const` 尽可能标注 | 不变的就不该变 |
| 10 | 用 `override` 标注重写 | 防止拼写错误 |
| 11 | 用 `noexcept` 标记不抛异常的函数 | 有助于优化 |
| 12 | 用 range-based for 遍历容器 | 简洁、不易出错 |
| 13 | 用 `emplace_back` 代替 `push_back` | 避免临时对象拷贝 |
| 14 | 避免 `using namespace std` | 在头文件中尤其避免 |
| 15 | 编译时能做的事不要留到运行时 | `constexpr` |

---

> 本文档覆盖了 C++ 从基础语法到高级特性的核心知识点，适合作为学习参考和速查手册。每个章节均配有可运行的代码示例。
