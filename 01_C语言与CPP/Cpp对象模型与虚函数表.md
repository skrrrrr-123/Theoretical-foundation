# C++ 对象模型与虚函数机制

> **本文定位**：承接本仓库 `01_C语言与CPP/C++知识大全.md` 第 9 章（类与对象）、第 10 章（继承与多态）。那份笔记已经讲清了 virtual/override/纯虚函数/菱形继承的**语法与用法**，本文只讲它没讲的部分：**对象在内存里长什么样、虚函数调用在机器层面如何发生、编译器为多态付出了哪些隐藏成本**。这是面试官在"你会用多态"之后必然追问的一层，也是嵌入式岗位判断你是否真的理解 `-fno-rtti`、`-fno-exceptions` 这类编译选项的分水岭。
>
> **阅读前提**：C 语言熟练（指针、结构体内存布局、函数指针）、会用 gcc/gdb/nm/objdump、读过字符设备驱动框架（后文会把 `file_operations` 和虚表做对照）。
>
> **实验环境**：本文所有输出和偏移量均基于 **x86-64 Linux + g++（Itanium C++ ABI，指针 8 字节）**，命令均可在你的交叉编译环境中用 `arm-linux-gnueabihf-g++` 复现（32 位 ARM 下把 8 字节换成 4 字节即可，结论不变）。文中"窥探内存"的代码大量使用**未定义行为（UB）**，仅用于理解实现，严禁写进生产代码。

---

## 目录

1. [对象内存布局：sizeof、对齐与空基类优化](#1-对象内存布局sizeof对齐与空基类优化)
2. [虚函数机制：vptr 与 vtable（单继承）](#2-虚函数机制vptr-与-vtable单继承)
3. [亲手窥探 vtable](#3-亲手窥探-vtable)
4. [多继承与虚继承的内存布局](#4-多继承与虚继承的内存布局)
5. [构造、析构与虚函数的交汇](#5-构造析构与虚函数的交汇)
6. [RTTI 与 dynamic_cast 的实现原理](#6-rtti-与-dynamic_cast-的实现原理)
7. [成员函数指针为什么是 16 字节](#7-成员函数指针为什么是-16-字节)
8. [对象切片与 placement new](#8-对象切片与-placement-new)
9. [运行期多态 vs 编译期多态：嵌入式的取舍](#9-运行期多态-vs-编译期多态嵌入式的取舍)
10. [工具箱：让编译器亲口说出布局](#10-工具箱让编译器亲口说出布局)
11. [面试高频问答](#11-面试高频问答)
12. [常见坑与排错总表](#12-常见坑与排错总表)
13. [自测题](#13-自测题)
14. [自测题参考答案](#14-自测题参考答案)

---

## 1. 对象内存布局：sizeof、对齐与空基类优化

### 1.1 空类为什么是 1 字节，而不是 0

C++ 标准要求：**同一类型的两个不同对象必须有不同的地址**。如果 `sizeof(Empty) == 0`，那么 `Empty arr[10]` 的十个元素地址将全部相同，指针算术彻底失效。所以编译器给空类"垫"了 1 个字节。

```cpp
// empty.cpp —— g++ -std=c++17 empty.cpp && ./a.out
#include <cstdio>

struct Empty {};

int main() {
    printf("sizeof(Empty) = %zu\n", sizeof(Empty));   // 1
    Empty arr[10];
    // 相邻元素地址差 1，证明每个对象独占 1 字节
    printf("&arr[0]=%p  &arr[1]=%p\n", (void*)&arr[0], (void*)&arr[1]);
    return 0;
}
```

### 1.2 成员排布与对齐填充（padding）

规则和 C 结构体完全一致（这部分你在驱动里写寄存器映射结构体时已经踩过）：

- 每个成员放在**自身对齐值的整数倍**偏移上，中间不够就填充（padding）；
- 整个类的大小是**最大对齐值的整数倍**（保证数组中每个元素都对齐）；
- **成员声明顺序决定布局**——同一访问控制段内，标准保证按声明顺序排列，编译器不会帮你重排。

```cpp
// padding.cpp —— g++ -std=c++17 padding.cpp && ./a.out
#include <cstdio>
#include <cstddef>   // offsetof

struct Bad {          // 声明顺序糟糕
    char   c1;        // 偏移 0
    // 7 字节填充：double 要求 8 字节对齐
    double d;         // 偏移 8
    char   c2;        // 偏移 16
    // 7 字节尾部填充：总大小须为 8 的倍数
};                    // 共 24 字节，有效数据只有 10 字节

struct Good {         // 按对齐值从大到小声明
    double d;         // 偏移 0
    char   c1;        // 偏移 8
    char   c2;        // 偏移 9
    // 6 字节尾部填充
};                    // 共 16 字节

int main() {
    printf("Bad : size=%zu align=%zu | c1@%zu d@%zu c2@%zu\n",
           sizeof(Bad), alignof(Bad),
           offsetof(Bad, c1), offsetof(Bad, d), offsetof(Bad, c2));
    printf("Good: size=%zu align=%zu\n", sizeof(Good), alignof(Good));
    return 0;
}
// 输出：
// Bad : size=24 align=8 | c1@0 d@8 c2@16
// Good: size=16 align=8
```

> 排查填充问题的利器是 `pahole`（`sudo apt install dwarves`，对带 `-g` 编译的目标文件运行 `pahole a.out`），它会把每一处 hole 标出来。嵌入式里结构体数组一大，填充浪费的 RAM 非常可观。

### 1.3 EBO：空基类优化与 `[[no_unique_address]]`

1.1 的"至少 1 字节"规则有个例外：**空类作为基类时，允许它不占空间**（Empty Base Optimization）。因为标准只要求"两个同类型对象地址不同"，基类子对象和派生类对象是不同类型，可以重叠。

```cpp
// ebo.cpp —— g++ -std=c++20 ebo.cpp && ./a.out
#include <cstdio>

struct Empty {};

struct Inherit : Empty { int x; };   // EBO：基类被优化到 0 字节
struct Member  { Empty e; int x; };  // 成员必须有独立地址，无法优化

// C++20：显式请求对成员做同样的优化
struct Member20 { [[no_unique_address]] Empty e; int x; };

int main() {
    printf("sizeof(Inherit)  = %zu\n", sizeof(Inherit));   // 4：Empty 消失了
    printf("sizeof(Member)   = %zu\n", sizeof(Member));    // 8：1 + 3 填充 + 4
    printf("sizeof(Member20) = %zu\n", sizeof(Member20));  // 4（GCC/Clang）
    return 0;
}
```

**为什么要关心 EBO？** 标准库大量依赖它：`std::unique_ptr<T, D>` 中无状态的删除器 `D`、`std::vector` 中无状态的分配器，都通过 EBO（或 `[[no_unique_address]]`）做到零开销。这就是"`sizeof(unique_ptr<T>) == sizeof(T*)`"的实现基础——面试常问"unique_ptr 有开销吗"，答案的一半就在这里。

注意 EBO 失效场景：如果派生类的**第一个非静态成员和空基类是同一类型**，两者不能重叠（同类型对象地址必须不同），EBO 不生效。

### 1.4 本章坑表

| 坑 | 现象 | 排错/对策 |
|---|---|---|
| 结构体跨平台大小不一致 | x86-64 上 24 字节，ARM32 上 16 字节 | 用 `static_assert(sizeof(X)==N)` 固化假设；通信协议结构体用定长类型 + 显式填充字段 |
| 用 `#pragma pack(1)` 一把梭 | 未对齐访问在 ARM 上性能骤降甚至 SIGBUS（老核心） | 只对协议边界结构体 pack，内部处理用自然对齐副本 |
| 以为编译器会重排成员省空间 | Bad 结构体白白浪费 14 字节 | C++ 不重排（保证与 C 兼容），自己按对齐值降序声明 |
| `offsetof` 用在非标准布局类上 | 有虚函数/虚基类的类，行为是条件支持 | 只对 standard-layout 类型用 `offsetof`，可用 `std::is_standard_layout_v` 断言 |

---

## 2. 虚函数机制：vptr 与 vtable（单继承）

### 2.1 加一个 `virtual`，对象就胖了 8 字节【面试高频】

```cpp
// vsize.cpp —— g++ -std=c++17 vsize.cpp && ./a.out
#include <cstdio>

struct Plain    { void f() {} };                       // 非虚成员函数不占对象空间
struct Poly     { virtual void f() {} };               // 引入 vptr
struct Poly2    { virtual void f() {} virtual void g() {} };  // 两个虚函数
struct Child    : Poly { virtual void h() {} };        // 单继承：复用基类的 vptr

int main() {
    printf("sizeof(Plain) = %zu\n", sizeof(Plain));    // 1
    printf("sizeof(Poly)  = %zu\n", sizeof(Poly));     // 8：一个 vptr
    printf("sizeof(Poly2) = %zu\n", sizeof(Poly2));    // 8：虚函数再多，vptr 也只有一个
    printf("sizeof(Child) = %zu\n", sizeof(Child));    // 8：单继承不会新增 vptr
    return 0;
}
```

三个关键结论（面试连环问的标准弹药）：

1. **虚函数的成本记在"每个对象 + 每个类"两本账上**：每个对象多一个 vptr（8 字节），每个类多一张 vtable（放在只读数据段，全类共享一份）；
2. **虚函数个数不影响对象大小**，只影响 vtable 的长度；
3. **单继承链上只有一个 vptr**，派生类新增虚函数是追加到同一张表的尾部。

### 2.2 Itanium ABI 下的 vtable 布局

GCC/Clang 在 Linux 上遵循 Itanium C++ ABI。一个单继承多态类的 vtable 长这样（vptr 指向的位置称为 address point，注意它**不是表头**，前面还有两个负索引条目）：

```text
            ┌─────────────────────────┐
   [-2]     │ offset-to-top = 0       │  本子对象到完整对象顶部的偏移（多继承时非 0）
   [-1]     │ &typeinfo for Derived   │  RTTI 信息入口（typeid / dynamic_cast 用）
            ├─────────────────────────┤
vptr ─────► │ &Derived::f             │  [0] 虚函数槽位，按声明顺序排列
   [ 1]     │ &Base::g                │      没被覆盖的槽位仍指向基类实现
   [ 2]     │ &Derived::~Derived (D1) │      完整对象析构函数
   [ 3]     │ &Derived::~Derived (D0) │      deleting 析构函数（析构 + operator delete）
            └─────────────────────────┘
```

- 虚析构函数占**两个**槽位：`D1`（只析构）和 `D0`（析构后再释放内存），5.3 节解释为什么需要两个。
- vtable 与 typeinfo 都是链接期确定的**只读数据**（`.rodata`），用 `nm` 能直接看到符号：

```bash
$ g++ -std=c++17 -c vsize.cpp && nm -C vsize.o | grep -E "vtable|typeinfo"
0000000000000000 V typeinfo for Poly       # _ZTI4Poly
0000000000000000 V typeinfo name for Poly  # _ZTS4Poly（就是那个类名字符串）
0000000000000000 V vtable for Poly         # _ZTV4Poly
...
```

### 2.3 汇编级：一次虚调用到底发生了什么

```cpp
// vasm.cpp —— g++ -std=c++17 -O2 -S -masm=intel vasm.cpp -o - | less
struct Shape {
    virtual double area() const;   // 只声明不定义，防止编译器去虚化
};
double vcall(const Shape* s) { return s->area(); }

struct Circle {
    double r;
    double area() const;           // 普通成员函数，用作对照
};
double ncall(const Circle* c) { return c->area(); }
```

生成的核心汇编（Intel 语法，已加注释）：

```asm
vcall(Shape const*):
    mov  rax, QWORD PTR [rdi]     ; 第 1 次访存：从对象头部 8 字节取出 vptr
    jmp  QWORD PTR [rax]          ; 第 2 次访存：取 vtable[0] 里的函数地址，间接跳转
                                  ; （尾调用被优化成 jmp；非尾调用时是 call [rax]）

ncall(Circle const*):
    jmp  Circle::area() const     ; 直接跳转：目标地址在指令里编死，链接期已定
```

一次虚调用 = **两次相互依赖的内存读 + 一次间接跳转**。`this` 照常放在 `rdi` 传入，被调函数并不知道自己是"被虚调用的"。

### 2.4 虚调用为什么比普通调用慢：三重代价【面试高频】

面试标准答案不是"要查表所以慢"，而是分三层说：

1. **间接寻址**：两次依赖性访存（先读 vptr，再读函数地址），如果对象或 vtable 不在缓存中，每次 miss 是上百周期。直接调用的目标地址编码在指令流里，取指阶段就知道。
2. **无法内联（最大的隐性代价）**：直接调用时编译器能内联函数体，进而触发常量传播、死代码消除等连锁优化；虚调用的目标编译期未知，优化链条整个断掉。一个 `area()` 只有一条乘法指令，内联后近乎免费，虚调用则至少付出完整的调用序言/结语。
3. **分支预测压力**：间接跳转依赖 BTB（分支目标缓冲）预测目标地址。调用点如果轮流指向多种派生类（典型场景：`vector<Shape*>` 混合遍历），预测失败率高，每次误预测罚 15~20 周期。Spectre 之后部分环境用 retpoline 缓解投机执行漏洞，间接跳转的代价进一步上升。

数量级感受：预测良好、缓存命中时虚调用只比直接调用多 1~2ns，**真正拉开差距的是内联机会的丧失**——这也是第 9 章 CRTP 存在的意义。

### 2.5 去虚化：编译器什么时候能省掉查表

虚函数**不一定**走虚表，编译器能证明动态类型时会直接调用甚至内联（devirtualization）：

```cpp
// devirt.cpp —— g++ -std=c++17 -O2 -S -masm=intel devirt.cpp -o - | grep -A3 "direct\|final_call"
#include <cstdio>
struct Base { virtual int f() { return 1; } };
struct Leaf final : Base { int f() override { return 2; } };  // final：不可能再有派生类

int direct_call() {
    Leaf x;
    return x.f();       // 通过对象（而非指针/引用）调用：静态绑定，直接内联为 return 2
}
int final_call(Leaf* p) {
    return p->f();      // Leaf 是 final，p 的动态类型只能是 Leaf → 去虚化
}
```

`-O2` 下两个函数都被编译成 `mov eax, 2; ret`，一次访存都没有。给不再被继承的类/虚函数加 `final`，不只是设计意图声明，也是实打实的优化开关。GCC 还有 `-fdevirtualize-speculatively`（-O2 默认开）做投机去虚化。

### 2.6 本章坑表

| 坑 | 现象 | 排错/对策 |
|---|---|---|
| 以为每个对象一张虚表 | 算内存占用时高估 | vtable 每类一份在 rodata，对象里只有 8 字节 vptr |
| 用 `memcpy` 拷贝多态对象 | vptr 被按字节复制，看似能跑 | 多态类型非 trivially copyable，`memcpy` 是 UB；用拷贝构造 |
| 用 `memset(this, 0, sizeof(*this))` 清零 | vptr 被清零，下一次虚调用跳到地址 0 段错误 | 多态类严禁 memset，逐成员初始化或用成员默认初始化器 |
| 性能测试测不出虚调用差距 | 单一类型循环里 BTB 预测 100% 命中 | 用混合类型、乱序的对象序列测试才接近真实负载 |
| 期望虚调用被内联 | 热路径性能不达标 | 能 `final` 就 `final`；封闭集合用 `variant`+`visit` 或 CRTP |

---

## 3. 亲手窥探 vtable

> **重要声明**：本节代码把对象头部强转成 `void**` 来读取 vptr，这依赖 Itanium ABI 的实现细节，是**未定义行为**，换编译器/开 LTO/开激进优化都可能失效。它唯一的用途是把第 2 章的图变成你亲眼看到的数字。

### 3.1 打印 vptr 与虚函数地址，并手动完成一次"虚调用"

```cpp
// peek.cpp —— g++ -std=c++17 -O0 peek.cpp && ./a.out
#include <cstdio>

struct Base {
    virtual void f() { puts("Base::f"); }      // 槽位 0
    virtual void g() { puts("Base::g"); }      // 槽位 1
    virtual ~Base() = default;                 // 槽位 2(D1) 和 3(D0)
    long data = 0x1122334455667788;
};
struct Derived : Base {
    void f() override { puts("Derived::f"); }  // 覆盖槽位 0
};

int main() {
    Derived d;

    // 对象头部 8 字节就是 vptr（UB：仅用于教学）
    void** vptr = *reinterpret_cast<void***>(&d);
    printf("对象地址 : %p\n", (void*)&d);
    printf("vptr     : %p  (指向 .rodata 中 Derived 的 vtable)\n", (void*)vptr);
    printf("紧随其后 : 0x%lx  (成员 data，验证 vptr 只占前 8 字节)\n",
           *reinterpret_cast<long*>(reinterpret_cast<char*>(&d) + 8));

    // 手动做编译器为 p->f() 生成的事：取槽位、转函数指针、把 this 当第一参数传入
    using Fn = void (*)(Base*);                // this 走第一个参数（x86-64: rdi）
    auto slot0 = reinterpret_cast<Fn>(vptr[0]);
    auto slot1 = reinterpret_cast<Fn>(vptr[1]);
    slot0(&d);   // 输出 Derived::f —— 槽位 0 被覆盖
    slot1(&d);   // 输出 Base::g    —— 槽位 1 没被覆盖，仍是基类实现
    return 0;
}
```

这段代码跑通后，"虚函数调用就是 `(*obj->vptr[slot])(obj, args...)`"就不再是一句背诵，而是你亲手执行过的三行代码。**对照你的驱动经验**：字符设备的 `file_operations` 就是一张手写的 vtable，`filp->f_op->read(filp, ...)` 与上面 `slot0(&d)` 结构完全同构——C++ 只是让编译器替你维护这张表。

### 3.2 验证 vtable 为全类共享

```cpp
// share.cpp —— g++ -std=c++17 -O0 share.cpp && ./a.out
#include <cstdio>
struct A { virtual ~A() = default; };
struct B : A {};

int main() {
    A a1, a2;  B b;
    printf("a1 的 vptr = %p\n", *(void**)&a1);
    printf("a2 的 vptr = %p   <-- 与 a1 相同：同类共享一张表\n", *(void**)&a2);
    printf("b  的 vptr = %p   <-- 不同：B 有自己的表\n", *(void**)&b);
    return 0;
}
```

顺手验证 vtable 在只读段：`readelf -S a.out` 找到 `.data.rel.ro` / `.rodata` 的地址区间，会发现上面打印的 vptr 落在其中。

### 3.3 负索引：offset-to-top 与 typeinfo 指针

```cpp
// negidx.cpp —— g++ -std=c++17 -O0 negidx.cpp && ./a.out
#include <cstdio>
#include <cstdint>
#include <typeinfo>

struct Base { virtual ~Base() = default; };
struct Derived : Base {};

int main() {
    Derived d;
    void** vptr = *(void***)&d;

    // [-1]：typeinfo 指针 —— 应与 &typeid(Derived) 相同
    printf("vptr[-1]         = %p\n", vptr[-1]);
    printf("&typeid(Derived) = %p\n", (const void*)&typeid(Derived));

    // [-2]：offset-to-top —— 单继承下为 0
    printf("offset-to-top    = %ld\n", (long)(intptr_t)vptr[-2]);
    return 0;
}
```

两个地址相等——`typeid(*p)` 的实现就是读 `vptr[-1]`，一次访存而已。多继承下 `offset-to-top` 非 0，是 `dynamic_cast<void*>` 找回完整对象起点的依据（第 6 章）。

### 3.4 gdb 视角

```bash
$ g++ -std=c++17 -g -O0 peek.cpp -o peek && gdb ./peek
(gdb) b main
(gdb) run
(gdb) n ...                      # 走到 d 构造完成之后
(gdb) p d                        # 打印对象，gdb 显示 _vptr.Base 字段
(gdb) info vtbl d                # 直接打印这个对象的虚表内容（gdb 内建理解 ABI）
vtable for 'Derived' @ 0x555555557d40:
[0]: 0x55555555527a <Derived::f()>
[1]: 0x555555555248 <Base::g()>
...
(gdb) set print object on        # 之后打印基类指针时自动按动态类型显示
(gdb) x/4a *(void**)&d           # 按 8 字节地址格式转储虚表前 4 项
```

`info vtbl` 与 `set print object on` 是调试多态相关崩溃（尤其 vptr 被踩坏）的两个救命命令。

### 3.5 本章坑表

| 坑 | 现象 | 排错/对策 |
|---|---|---|
| 窥探代码开 `-O2` 后行为变化 | 打印结果异常甚至被优化掉 | 教学代码用 `-O0`；理解这是 UB，不同优化级别无义务一致 |
| vptr 被野指针写坏 | 虚调用跳到随机地址，backtrace 顶层是 `??` | gdb 里 `p *(void**)obj` 看 vptr 是否还落在 rodata；配合 watchpoint 抓写入者 |
| 在 MSVC 上照搬本节偏移 | typeinfo 位置不同（MSVC ABI 虚表布局不同） | 本文偏移仅对 Itanium ABI（GCC/Clang）有效 |

---

## 4. 多继承与虚继承的内存布局

### 4.1 多继承：多个 vptr 与指针调整【面试高频】

一个对象要能同时"装作" A 和 B 使用，就必须在自己体内嵌入完整的 A 子对象和 B 子对象——两个基类都有虚函数时，对象里就有**两个 vptr**。

```cpp
// multi.cpp —— g++ -std=c++17 -O0 multi.cpp && ./a.out
#include <cstdio>

struct A { virtual void fa() { puts("A::fa"); } long a = 0xA; };
struct B { virtual void fb() { puts("B::fb"); } long b = 0xB; };

struct C : A, B {
    void fa() override { puts("C::fa"); }
    void fb() override { printf("C::fb, this = %p\n", (void*)this); }
    long c = 0xC;
};
// C 的布局（x86-64）：
//   偏移  0: vptr_A   （主 vtable，也是 C 自己的）
//   偏移  8: a
//   偏移 16: vptr_B   （B-in-C 的次级 vtable）
//   偏移 24: b
//   偏移 32: c        → sizeof(C) = 40

int main() {
    C obj;
    printf("sizeof(C) = %zu\n", sizeof(C));                   // 40
    printf("&obj = %p\n", (void*)&obj);

    A* pa = &obj;   // 上行转换到第一个基类：地址不变
    B* pb = &obj;   // 上行转换到第二个基类：编译器静默 +16！
    printf("pa   = %p  (与 &obj 相同)\n", (void*)pa);
    printf("pb   = %p  (比 &obj 大 16)\n", (void*)pb);

    pb->fb();       // 打印出的 this 却等于 &obj —— 谁把指针调回去的？见 4.2
    return 0;
}
```

**核心认知**：`static_cast`/隐式转换在多继承下**不是无操作**，而是编译期算好的加减法。这也解释了为什么比较两个"指向同一对象"的不同基类指针，数值可以不相等；以及为什么用 `void*` 转手多态指针再转回去是危险动作。

### 4.2 thunk：被调整的 this 从哪来

`pb` 指向 B 子对象（偏移 16），但 `C::fb` 期望的 this 是 C 的起点。B-in-C 的次级 vtable 里放的不是 `C::fb` 本尊，而是一小段跳板代码 **thunk**：

```asm
non-virtual thunk to C::fb():   ; 符号名 _ZThn16_N1C2fbEv，Thn16 = this 减 16
    sub  rdi, 16                ; 把指向 B 子对象的 this 调整回 C 起点
    jmp  C::fb()                ; 尾跳到真正的实现
```

验证 thunk 真实存在：

```bash
$ g++ -std=c++17 -c multi.cpp && nm -C multi.o | grep thunk
0000000000000000 W non-virtual thunk to C::fb()
$ objdump -d --disassemble='_ZThn16_N1C2fbEv' -M intel multi.o   # 看到 sub rdi,0x10; jmp
```

所以"通过哪个基类指针调用"决定进哪张次级表，thunk 负责把 this 归一化——多态在多继承下依然只花一次间接跳转，代价是可能多一次 `sub + jmp`。

### 4.3 菱形继承的问题与虚继承

普通菱形继承（语法层面 `C++知识大全.md` 10.3 已讲）的本质问题是**布局里有两份祖父类**：

```cpp
// diamond.cpp —— g++ -std=c++17 diamond.cpp && ./a.out
#include <cstdio>

struct A  { int a; };
struct B  : virtual A { int b; };   // virtual 继承
struct C  : virtual A { int c; };
struct D  : B, C      { int d; };

int main() {
    printf("sizeof(A)=%zu B=%zu C=%zu D=%zu\n",
           sizeof(A), sizeof(B), sizeof(C), sizeof(D));  // 4 16 16 40
    D d;
    printf("&d                 = %p\n", (void*)&d);
    printf("static_cast<B*>(&d)= %p  (偏移 0)\n",  (void*)static_cast<B*>(&d));
    printf("static_cast<C*>(&d)= %p  (偏移 16)\n", (void*)static_cast<C*>(&d));
    printf("&d.a               = %p  (偏移 32：唯一一份 A，放在对象末尾)\n",
           (void*)&d.a);
    return 0;
}
```

D 的布局（x86-64，g++）：

```text
偏移  0: vptr(B-in-D)      ┐ B 子对象
偏移  8: b                 ┘
偏移 16: vptr(C-in-D)      ┐ C 子对象
偏移 24: c                 ┘
偏移 28: d                   D 自己的成员（塞进 C 后面的空隙）
偏移 32: a                   虚基类 A：唯一一份，挪到对象末尾
                             → sizeof(D) = 40
```

### 4.4 虚继承的代价：vbase offset

注意一个耐人寻味的事实：**A、B、C、D 一个虚函数都没有，B 和 C 却各有一个 vptr**（所以 `sizeof(B)==16` 而不是 8）。为什么？

- 单独的 B 对象里，A 在偏移 12；
- D 对象里的 B 子对象，A 却在偏移 32（相对 B 起点偏移 32）。

即：**从 B 到虚基类 A 的偏移不是编译期常量**，取决于 B 被嵌进了哪个最终派生类。这个偏移必须在运行期查——存放位置就是 vtable 地址点前面的负索引条目 **vbase offset**（在 offset-to-top 和 typeinfo 更前面，索引 [-3]）。每次访问 `b_ptr->a`，编译器生成的代码是：读 vptr → 读 vbase offset → this + offset 才摸到 a，**两次额外访存**。

用编译器亲口验证（输出节选，注释是我加的）：

```bash
$ g++ -std=c++17 -c -fdump-lang-class diamond.cpp && cat diamond.cpp.*.class
Vtable for D
D::_ZTV1D: 6 entries
0     32                    # vbase offset：B-in-D 到虚基类 A 的偏移
8     0                     # offset-to-top
16    (& _ZTI1D)            # typeinfo for D
24    16                    # vbase offset：C-in-D 到 A 的偏移（32-16=16）
32    -16                   # offset-to-top（C 子对象在偏移 16 处）
40    (& _ZTI1D)

Class D
   size=40 align=8
   base size=32 base align=8
D (0x...) 0
    vptridx=0u vptr=((& D::_ZTV1D) + 24)
  B (0x...) 0  ...
  C (0x...) 16 ...
  A (0x...) 32 virtual ...
```

**虚继承的完整账单**：每个虚继承路径一个 vptr、访问虚基类成员多两次访存、构造函数要额外传递/使用 VTT（构造期虚表表，见 5.1 注）、且**虚基类由最派生类直接初始化**（语义也变复杂）。所以工程共识是：接口类（纯虚、无数据）随便菱形，**带数据的虚继承能避则避**。

### 4.5 本章坑表

| 坑 | 现象 | 排错/对策 |
|---|---|---|
| 多继承下用 `reinterpret_cast` 转基类指针 | 跳过了编译器的偏移调整，成员错位、虚调用崩溃 | 上下行转换永远用 `static_cast`/`dynamic_cast`，它们才会做加减法 |
| 把 C 对象指针经 `void*` 转成 B* | 少了 +16 调整，读到的是 A 子对象 | `void*` 只能转回**原来的指针类型** |
| 菱形继承不加 virtual | 访问 `d.a` 编译报二义性；两份 A 数据不同步 | 公共基类走虚继承，或干脆重构掉菱形 |
| 虚继承类用 `memcpy`/文件直写 | vbase 机制依赖 vptr，字节级复制后行为未定义 | 多态/虚继承类型一律走构造与序列化函数 |
| delete 第二基类指针（无虚析构） | `free(): invalid pointer` 崩溃 | 见 5.3，多态基类必须虚析构 |

---

## 5. 构造、析构与虚函数的交汇

### 5.1 构造期间虚调用不多态：vptr 是分阶段写入的【面试高频】

规则：**在 Base 的构造/析构函数体内，对象的动态类型就是 Base**——此时调用虚函数，执行的是 Base 版本，不会"下探"到派生类。机制上的原因一句话：**vptr 是由每一层构造函数在进入函数体之前写入的，指向"当前这层"的 vtable**。

用打印 vptr 的方式把这个过程拍下来：

```cpp
// ctorvptr.cpp —— g++ -std=c++17 -O0 ctorvptr.cpp && ./a.out
#include <cstdio>

struct Base {
    Base() {
        printf("Base  构造中: vptr=%p, 调 hook() → ", *(void**)this);
        hook();                       // 静态绑定效果：调到 Base::hook
    }
    virtual ~Base() { printf("Base  析构中: "); hook(); }
    virtual void hook() { puts("Base::hook"); }
};

struct Derived : Base {
    Derived() {
        printf("Derived 构造中: vptr=%p, 调 hook() → ", *(void**)this);
        hook();                       // 此时 vptr 已换成 Derived 的表
    }
    ~Derived() { printf("Derived 析构中: "); hook(); }
    void hook() override { puts("Derived::hook"); }
};

int main() { Derived d; return 0; }
// 输出（地址每次不同，但两个 vptr 值必然不同）：
// Base  构造中: vptr=0x...d18, 调 hook() → Base::hook     ← 此刻表还是 Base 的
// Derived 构造中: vptr=0x...cf8, 调 hook() → Derived::hook ← Derived 构造体前被换表
// Derived 析构中: Derived::hook
// Base  析构中: Base::hook                                 ← 析构时反向降级回 Base 的表
```

构造顺序全景：`Base 构造函数首先把 vptr 写成 Base 的表 → 执行 Base 构造体 → 回到 Derived 构造函数，把 vptr 覆写成 Derived 的表 → 初始化 Derived 成员 → 执行 Derived 构造体`。析构反向逐层"降级"。这个设计是刻意的安全机制：Base 构造运行时 Derived 的成员还没初始化，如果虚调用能下探到 `Derived::hook` 去碰这些成员，就是灾难。

> 注：有虚基类时更复杂——构造期间用的是 VTT（Virtual Table Table）里的**构造专用虚表**，`nm -C` 里的 `construction vtable for B-in-D` 就是它们。知道名词和用途即可。

### 5.2 纯虚函数在构造中被间接调用：运行期崩溃

直接在构造函数里调纯虚函数，编译器能看出来并警告；**隔一层普通函数**它就看不出来了，留给你一个经典运行期崩溃：

```cpp
// purecall.cpp —— g++ -std=c++17 purecall.cpp && ./a.out
#include <cstdio>
struct AbstractBase {
    AbstractBase() { init(); }     // 看似无辜
    void init() { hook(); }        // 间接调用纯虚函数，编译器不报错
    virtual void hook() = 0;       // 纯虚：vtable 槽位里放的是 __cxa_pure_virtual
};
struct Impl : AbstractBase { void hook() override { puts("Impl::hook"); } };

int main() { Impl i; return 0; }
// 运行输出：
// pure virtual method called
// terminate called without an active exception
// Aborted (core dumped)
```

机制：纯虚函数的槽位被填成库函数 `__cxa_pure_virtual`（它只做一件事：打印上面那行并 abort）。构造期 vptr 还是 AbstractBase 的表 → 查到的就是这个哨兵函数。**排错线索**：日志里出现 `pure virtual method called`，几乎必是"构造/析构期间（直接或间接）虚调用"。

### 5.3 虚析构的必要性：从内存布局角度解释【面试高频】

"基类析构要声明为 virtual"人人会背，布局层面的解释才是面试的区分度。`delete p` 实际要做两件事：① 调对象**动态类型**的析构函数；② 把**malloc 真正返回的那个地址**交给 `operator delete`。没有虚析构时这两件事都会做错：

**错误一：派生部分没被析构（资源泄漏）**——静态绑定只调了 `Base::~Base`。

**错误二（更隐蔽，多继承下直接崩溃）：交给 free 的是对象内部指针**：

```cpp
// baddel.cpp —— g++ -std=c++17 baddel.cpp && ./a.out
#include <cstdio>
struct X { long x; };
struct Y { long y; };            // 注意：没有虚析构
struct Z : X, Y { long z; };

int main() {
    Y* py = new Z;               // new 返回 Z 的起点；转成 Y* 时静默 +8
    printf("malloc 返回的是 %p 附近，而将交给 free 的是 %p\n",
           (void*)(((char*)py) - 8), (void*)py);
    delete py;                   // UB：free 收到内部指针
    return 0;
}
// glibc 典型输出：free(): invalid pointer  /  Aborted (core dumped)
```

**虚析构如何同时解决两个问题**：第 2.2 节说过 vtable 里析构占两个槽位——`D1`（complete destructor，只析构）和 `D0`（deleting destructor，析构 + 释放）。`delete p` 编译成"通过 vtable 调 D0 槽位"。由于查的是**动态类型**的表，进入的是最派生类的 D0；如果 p 指向的是次级基类子对象，表里放的还是会先把 this 调整回对象顶部的 thunk。于是：正确的析构链 + 正确的释放地址，一次间接调用全部搞定。

**什么时候可以不虚析构？** 类不作为多态基类使用（如仅做 EBO 的策略类、CRTP 基类），或者保证永远不会 `delete 基类指针`（可用 `protected: ~Base() = default;` 在编译期禁止这种 delete）。

### 5.4 本章坑表

| 坑 | 现象 | 排错/对策 |
|---|---|---|
| 构造函数里调虚函数想实现"模板方法" | 永远执行基类版本，逻辑静默错误 | 两段式初始化（构造后再调 `init()`），或工厂函数里构造完再调 |
| 日志出现 `pure virtual method called` | 进程 abort | 检查构造/析构链上有没有（间接）虚调用 |
| 基类无虚析构 + `delete base*` | ASan 报 `alloc-dealloc-mismatch` / 泄漏 / free 崩溃 | 多态基类一律 `virtual ~Base() = default;`；或 protected 非虚析构 |
| `shared_ptr<Base> p = make_shared<Derived>()` 以为也会出事 | 实际不会泄漏 | `shared_ptr` 构造时记住了删除器的真实类型（类型擦除），这是面试反向考点 |
| 析构函数里调虚函数 | 同构造期，绑定到当前层 | 需要多态清理时，让派生类析构自己负责 |

---

## 6. RTTI 与 dynamic_cast 的实现原理

### 6.1 type_info 藏在哪：就在 vtable[-1]

每个多态类，编译器生成三样 RTTI 数据（都在只读段）：`typeinfo` 对象（`_ZTI*`）、类名字符串（`_ZTS*`）、以及 vtable 里指向 typeinfo 的那个负索引槽位。3.3 节已经用代码验证过 `vptr[-1] == &typeid(Derived)`。

```cpp
// rtti.cpp —— g++ -std=c++17 rtti.cpp && ./a.out
#include <cstdio>
#include <typeinfo>

struct Base    { virtual ~Base() = default; };
struct Derived : Base {};

int main() {
    Derived d;
    Base* p = &d;

    // typeid 作用于多态类型的解引用 → 运行期查 vptr[-1]，得到动态类型
    printf("typeid(*p).name() = %s\n", typeid(*p).name());   // 7Derived
    // typeid 作用于类型名/非多态表达式 → 纯编译期，零开销
    printf("typeid(Base).name() = %s\n", typeid(Base).name());

    // dynamic_cast<void*>：读 vptr[-2] 的 offset-to-top，找回完整对象起点
    printf("dynamic_cast<void*>(p) = %p, &d = %p\n",
           dynamic_cast<void*>(p), (void*)&d);
    return 0;
}
```

`name()` 返回的是 mangled 名，`c++filt -t 7Derived` 还原为 `Derived`。**注意**：`typeid(*p)` 只有当 `*p` 是多态类型才查运行期信息；对非多态类型它在编译期就定死了——这是"为什么我 typeid 出来的是基类"一类问题的答案。

### 6.2 dynamic_cast 的算法与开销【面试高频】

下行/横向转换会调 libstdc++ 的运行期函数 `__dynamic_cast`，算法框架：

1. 读 `vptr[-2]`（offset-to-top），把源指针调整到**最派生对象**起点；
2. 读 `vptr[-1]`，拿到最派生类型的 `type_info`；
3. 在该类型的继承图（typeinfo 之间用 `__si_class_type_info`/`__vmi_class_type_info` 结构互相链接，编码了基类指针、偏移、public/virtual 属性）上做**图遍历**，判断目标类型是否为其（可访问的）基类/派生类，并算出指针调整量；
4. 成功返回调整后的指针，失败返回 `nullptr`（引用形式则抛 `std::bad_cast`）。

类型相等判定通常是 typeinfo **指针比较**（同一类型的 typeinfo 被链接器/动态链接器合并）；跨动态库且符号可见性受限时会退化为**字符串比较**（比较 `_ZTS` 名字）——这是 `dlopen` 场景下 dynamic_cast 意外失败/变慢的根源，排查思路是检查 `-fvisibility=hidden` 有没有把 typeinfo 符号也藏掉。

**开销结论**：虚调用是 O(1) 两次访存；`dynamic_cast` 是**继承图遍历 + 若干指针/字符串比较**，层次越深越贵，典型几十纳秒，比虚调用贵一个数量级以上。热路径上需要"按类型分派"时，优先考虑虚函数、`variant`+`visit` 或自带 kind 字段，而不是 dynamic_cast 链。

### 6.3 `-fno-rtti` 之后还剩什么

```bash
$ g++ -std=c++17 -fno-rtti rtti.cpp
# 编译报错：'dynamic_cast' not permitted with -fno-rtti（typeid 同理）
```

- **禁用的**：多态类型上的 `typeid` 和下行 `dynamic_cast`（编译期直接报错）；
- **保留的**：虚函数完全不受影响（vtable 照旧，只是 typeinfo 槽位置空/不再生成 `_ZTI/_ZTS` 数据）；
- **收益**：省掉每个多态类的 typeinfo 结构和类名字符串。模板重的代码里 `_ZTS` 字符串可能非常长（模板全名），累计节省的 flash 相当可观，`nm -C --size-sort a.out | grep typeinfo` 可以量化；
- **注意**：C++ 异常的 catch 匹配在实现上依赖 typeinfo，所以只要还开着异常，编译器仍会为**被 throw 的类型**生成 typeinfo。想把 RTTI 数据清零，`-fno-rtti -fno-exceptions` 要一起上（第 9 章展开）。

### 6.4 本章坑表

| 坑 | 现象 | 排错/对策 |
|---|---|---|
| 对非多态基类用 dynamic_cast 下行 | 编译错误：source type is not polymorphic | 基类至少要有一个虚函数（通常虚析构就够了） |
| `typeid(*p)` 中 p 为空指针 | 多态类型时抛 `std::bad_typeid`（不是段错误） | 先判空；这是标准规定的特殊行为 |
| dlopen 插件里 dynamic_cast 返回 nullptr | 跨 so 的 typeinfo 没合并成同一地址且名字比较被绕过 | 保证 RTTI 符号默认可见性，或统一用 `-Wl,-E` 导出 |
| 用 `type_info::name()` 做持久化/跨编译器比较 | mangled 名无标准，GCC 与 MSVC 完全不同 | 只用于日志；比较用 `==`（type_info 自身）或 `hash_code()` |
| dynamic_cast 链当 switch 用 | 性能差且违反开闭原则 | 虚函数下沉行为，或 `std::variant` + `std::visit` |

---

## 7. 成员函数指针为什么是 16 字节

### 7.1 先看实测

```cpp
// pmf.cpp —— g++ -std=c++17 pmf.cpp && ./a.out
#include <cstdio>
struct S { void nf(); virtual void vf(); int m; };

int main() {
    printf("普通函数指针     : %zu\n", sizeof(void(*)()));      // 8
    printf("成员函数指针     : %zu\n", sizeof(void (S::*)()));  // 16 ！
    printf("数据成员指针     : %zu\n", sizeof(int  S::*));      // 8（本质是偏移量）
    return 0;
}
```

### 7.2 Itanium ABI：{ptr, adj} 两个机器字

一个 `void (S::*)()` 必须能统一表示三种目标：普通成员函数、虚成员函数、以及"来自某个基类的成员函数"（this 需要偏移调整）。Itanium ABI 的表示是一个结构体：

```c
struct PMF {
    uintptr_t ptr;   // 非虚函数：函数地址（对齐的，必为偶数）
                     // 虚函数：  1 + 该函数在 vtable 中的字节偏移（必为奇数）
    ptrdiff_t adj;   // 调用前要加到 this 上的偏移（多继承转换时非 0）
};
```

调用 `(obj.*pmf)()` 时编译器生成的逻辑：

```c
this = &obj + pmf.adj;
if (pmf.ptr & 1)                        // 奇数 → 虚函数
    fn = *(*(void***)this + (pmf.ptr - 1) / 8);   // 查 vtable
else                                    // 偶数 → 直接就是函数地址
    fn = (void*)pmf.ptr;
fn(this, ...);
```

所以**成员函数指针调用天生比普通函数指针贵**：多一次分支判断，虚函数场景还要查表——这就是回调热路径上更推荐 `函数指针 + void* ctx`（C 风格）或无捕获 lambda 的原因之一。

### 7.3 拆开看内部（UB，仅教学）

```cpp
// pmfdump.cpp —— g++ -std=c++17 -O0 pmfdump.cpp && ./a.out（仅限 x86-64 Itanium ABI）
#include <cstdio>
#include <cstring>
#include <cstdint>

struct S {
    void nf() {}
    virtual void vf1() {}
    virtual void vf2() {}
};

template <typename MP>
void dump(const char* name, MP mp) {
    uint64_t w[2];
    static_assert(sizeof(mp) == 16, "Itanium ABI 下应为 16 字节");
    memcpy(w, &mp, 16);
    printf("%-8s ptr = 0x%-14lx adj = %lu   %s\n", name,
           (unsigned long)w[0], (unsigned long)w[1],
           (w[0] & 1) ? "← 奇数：1 + vtable 字节偏移" : "← 偶数：真实函数地址");
}

int main() {
    dump("&S::nf",  &S::nf);    // ptr = 某个代码段地址（偶数）
    dump("&S::vf1", &S::vf1);   // ptr = 1  （vtable 偏移 0 + 1）
    dump("&S::vf2", &S::vf2);   // ptr = 9  （vtable 偏移 8 + 1）
    return 0;
}
```

看到 `1` 和 `9` 的一瞬间，"成员函数指针如何支持多态"就通透了：**它存的根本不是地址，而是查表指令的参数**。

> 补充两点：① 数据成员指针只是 8 字节的偏移量（空值用 -1 表示，因为偏移 0 是合法的）；② MSVC ABI 完全不同——成员函数指针大小随继承结构在 8/16/24 字节间变化，这是"跨编译器不要序列化成员指针"的原因。ARM AAPCS 是 Itanium 的变体（虚标志挪到 adj 的最低位），结论类似。

---

## 8. 对象切片与 placement new

### 8.1 对象切片：vptr 从来不会被"拷贝"

```cpp
// slice.cpp —— g++ -std=c++17 slice.cpp && ./a.out
#include <cstdio>
struct Base {
    virtual const char* who() const { return "Base"; }
    long base_data = 1;
};
struct Derived : Base {
    const char* who() const override { return "Derived"; }
    long extra = 42;                    // 切片时丢失的部分
};

void byValue(Base b)      { printf("按值传参: %s\n", b.who()); }
void byRef(const Base& b) { printf("按引用  : %s\n", b.who()); }

int main() {
    Derived d;
    byValue(d);   // Base    ← 切片！
    byRef(d);     // Derived ← 多态正常

    Base b = d;   // 同样切片
    printf("sizeof(d)=%zu → sizeof(b)=%zu，extra 被切掉\n", sizeof(d), sizeof(b));
    return 0;
}
```

布局角度的解释一句话：`byValue` 的形参是一个**全新的 Base 对象**，由 `Base` 的拷贝构造函数构造——拷贝构造只搬运 Base 子对象的数据成员，而 **vptr 永远由构造函数按"我是谁"写入**（5.1 节），新对象的 vptr 自然指向 Base 的表。vptr 不参与拷贝，这是语言的自我保护：假如 vptr 被拷过来，一个只有 Base 大小的对象却查 Derived 的表，虚函数将访问不存在的 `extra`。

工程守则：**多态类型永远以指针/引用/智能指针传递**；想在编译期就杜绝切片，把基类拷贝构造声明为 `protected` 或 `= delete`。容器同理：`vector<Base>` 装派生对象必切片，要用 `vector<unique_ptr<Base>>`。

### 8.2 placement new：把"分配"与"构造"拆开

`new` = `operator new`（拿内存）+ 构造函数（在内存上造对象）。placement new 跳过第一步，在**你提供的内存**上直接构造——这是嵌入式"无堆化"的核心武器：

```cpp
// pnew.cpp —— g++ -std=c++17 pnew.cpp && ./a.out
#include <cstdio>
#include <new>       // placement new 需要

struct Uart {
    int id;
    Uart(int i) : id(i) { printf("Uart%d 构造 @ %p\n", id, (void*)this); }
    virtual ~Uart()     { printf("Uart%d 析构\n", id); }   // 有 vptr 也完全兼容
};

// 静态对象池：内存来自 .bss，整个生命周期零 malloc
alignas(Uart) static unsigned char pool[sizeof(Uart) * 4];
static int used = 0;

Uart* make_uart(int id) {
    // 在 pool 的指定位置构造对象；vptr 也在此刻由构造函数写入
    return new (pool + sizeof(Uart) * used++) Uart(id);
}

int main() {
    Uart* u0 = make_uart(0);
    Uart* u1 = make_uart(1);
    printf("pool 起点 %p，两对象间距 %zu 字节\n", (void*)pool, sizeof(Uart));
    u1->~Uart();     // 必须手动显式析构（不能 delete：这块内存不是 new 来的！）
    u0->~Uart();
    return 0;
}
```

三条铁律：① 缓冲区对齐必须用 `alignas` 保证（vptr 要求指针对齐，寄存器结构更甚）；② **只能显式调析构，绝不能 delete**（delete 会把静态内存交给 free）；③ 在同一块内存上反复构造/析构后，严格符合标准需要 `std::launder` 洗指针（GCC 实践中直接用通常没事，但要知道这个名词——面试加分点）。`std::vector`、`std::optional` 内部就是这么管理元素生存期的。

### 8.3 本章坑表

| 坑 | 现象 | 排错/对策 |
|---|---|---|
| `vector<Base>` 存派生对象 | 全部退化为 Base，虚调用不多态 | `vector<unique_ptr<Base>>`；基类删除拷贝可让此错误变成编译错误 |
| `catch (std::exception e)`（按值捕获） | 异常对象被切片，`what()` 丢失派生信息 | 永远 `catch (const std::exception& e)` |
| placement new 缓冲区没对齐 | x86 上"碰巧能跑"，ARM 上崩溃或性能劣化 | `alignas(T)`，或 `std::aligned_storage_t`（C++23 起弃用，直接 alignas） |
| 对 placement new 的对象调 delete | free 收到非堆指针，abort | 显式 `p->~T()`，内存归属由池管理 |
| 忘记析构池中对象 | RAII 资源（锁/文件描述符）泄漏 | 封装 Pool 类，用 RAII 管理"已构造"位图 |

---

## 9. 运行期多态 vs 编译期多态：嵌入式的取舍

### 9.1 CRTP 一页速览

CRTP（Curiously Recurring Template Pattern，奇异递归模板模式）：派生类把**自己**作为模板参数传给基类，基类内部 `static_cast` 到派生类调用——接口约束在编译期完成，**没有 vptr、没有查表、可完全内联**。

```cpp
// crtp.cpp —— g++ -std=c++17 -O2 crtp.cpp && ./a.out
#include <cstdio>

// ---------- 运行期多态 ----------
struct GpioV {
    virtual void toggle() = 0;
    virtual ~GpioV() = default;
};
struct LedV : GpioV {
    void toggle() override { reg ^= 1; }    // 模拟翻转寄存器
    volatile unsigned reg = 0;
};

// ---------- 编译期多态（CRTP） ----------
template <typename Impl>
struct GpioT {
    void toggle() { static_cast<Impl*>(this)->toggle_impl(); }  // 编译期绑定
    // 基类还可以提供通用逻辑，如 blink(n) 循环调用 toggle()
    void blink(int n) { while (n--) toggle(); }
};
struct LedT : GpioT<LedT> {
    void toggle_impl() { reg ^= 1; }
    volatile unsigned reg = 0;
};

int main() {
    LedV lv;  LedT lt;
    // 对象大小：虚版本背着 vptr；CRTP 版本与手写 C 结构体等大
    printf("sizeof(LedV)=%zu  sizeof(LedT)=%zu\n", sizeof(lv), sizeof(lt)); // 16 vs 4
    lt.blink(3);   // -O2 下整个 blink 内联展开，与手写三次 reg^=1 同码
    lv.toggle();
    printf("lv.reg=%u lt.reg=%u\n", lv.reg, lt.reg);
    return 0;
}
```

用 `g++ -O2 -S` 对比两者的 toggle 调用路径：CRTP 版直接是一条 `xor` 指令（完全内联），虚版本是"取 vptr → 取槽位 → 间接 call"。**代价**：CRTP 的"基类"是模板，`GpioT<LedT>` 和 `GpioT<KeyT>` 是两个无关类型——**不能放进同一个容器、不能运行期换实现**，且每个实例化都生成一份代码（代码膨胀）。

### 9.2 代价对比表【面试高频】

| 维度 | 虚函数（运行期多态） | CRTP（编译期多态） |
|---|---|---|
| 调用开销 | 2 次访存 + 间接跳转 | 0（直接调用且通常内联） |
| 可内联性 | 仅在去虚化成功时 | 天然可内联，优化链完整 |
| 每对象 RAM | +4/+8 字节 vptr | 0 |
| 每类 ROM/flash | vtable +（默认）typeinfo | 无表；但多实例化可能代码膨胀 |
| 异构集合 | `vector<Base*>` 直接支持 | 需 `variant`/类型擦除等额外机制 |
| 运行期切换实现 | 支持（换对象即可） | 不支持，类型编译期定死 |
| 接口错误发现时机 | 运行期（忘 override 编译器可查） | 编译期（缺 toggle_impl 直接报错，但报错信息较长） |
| WCET/静态分析友好度 | 间接跳转目标集合需分析 | 完全静态，最友好 |

### 9.3 嵌入式为什么有人禁用虚函数/异常/RTTI——客观分析【面试高频】

先给结论骨架：**三者被禁的理由强度完全不同**，一刀切地说"嵌入式不能用 C++ 特性"是外行话，分开论述才是面试期望的回答。

**（1）禁异常（`-fno-exceptions`）——理由最硬**

- **flash 成本**：异常需要栈展开表（ELF 里的 `.eh_frame`，ARM 上是 `.ARM.exidx`/`.ARM.extab` 段），即使一次 throw 都没有也全量存在，小型固件上常占几 KB 到几十 KB，用 `arm-none-eabi-size -A` 一看便知；
- **时间不可预测**：throw 走"查表 + 逐帧展开 + 匹配 catch"的慢路径，耗时与栈深、类型都相关，**硬实时系统无法给出 WCET 上界**——这条是致命的；
- **实现细节**：`__cxa_allocate_exception` 在某些运行时里可能触碰堆（有紧急缓冲区兜底，但行为更难论证）。
- 结论：硬实时/小 flash 场景禁异常是**技术上站得住**的主流选择，错误处理回归返回值/`expected` 风格。

**（2）禁 RTTI（`-fno-rtti`）——理由较硬**

- typeinfo 结构 + 类名字符串占 flash（模板类型的 `_ZTS` 名可以长得离谱）；
- `dynamic_cast` 的图遍历开销与"良好设计很少需要下行转换"的共识；
- 禁掉后损失很小（虚函数不受影响），所以嵌入式普遍 `-fno-rtti`。
- 注意联动：开着异常时 throw 的类型仍会生成 typeinfo，想省干净要与 `-fno-exceptions` 同用。

**（3）禁虚函数——理由最弱，更多是规范惯性**

先客观陈述虚函数的真实成本：调用开销**固定且确定**（两次访存 + 间接跳转，完全满足硬实时的可预测性要求）、vtable 是 const 数据可以放 flash、每对象 +4 字节（Cortex-M）。这个量级与它替代的方案（C 里手写函数指针表，比如你在驱动里见过的 `file_operations`）**几乎相同**——手写 ops 表同样是间接调用，同样不可内联，还没有编译器帮你查签名。

那么禁它的团队在担心什么？值得尊重的理由有：

- **热路径/ISR 内联损失**：中断服务里每纳秒都要抠，虚调用断掉内联链不可接受——但这可以"热路径禁用"而非全局禁用；
- **海量小对象的 RAM 账**：几千个 8 字节的传感器节点对象，每个背 4 字节 vptr，RAM 占用 +50%；
- **平台特例**：AVR 这类 Harvard 架构上，vtable 默认被复制到稀缺的 RAM（除非用命名地址空间处理）；
- **功能安全认证**：DO-178C/ISO 26262 流程里，间接跳转让控制流分析、WCET 论证和覆盖率测试更贵，禁掉能省认证成本；MISRA C++ 实际上**并未**一刀切禁虚函数，只是约束其使用方式。

而站不住的理由是"虚函数慢/不可预测"的笼统印象。**面试标准姿势**：先给出虚调用的真实机制与量级，再按"异常 > RTTI > 虚函数"的顺序区分禁用理由的强度，最后补一句替代方案——热路径用 CRTP 或 `if constexpr` 静态分派，封闭类型集合用 `variant`+`visit`，确需运行期分派的冷路径放心用虚函数。这展示的是工程判断力，而不是背规范。

### 9.4 本章坑表

| 坑 | 现象 | 排错/对策 |
|---|---|---|
| CRTP 基类里误写 `Impl` 的成员却没约束 | 报错信息深奥难读 | C++20 用 concept 约束 Impl；或在基类静态断言接口存在 |
| CRTP 对象按 `GpioT<Impl>*` delete | 基类非虚析构，UB | CRTP 基类析构声明为 protected 非虚 |
| `-fno-exceptions` 下用 STL 容器 | 分配失败路径变成直接 abort | 明确接受该语义，或用 etl/自定义分配器等无异常容器方案 |
| 全局禁虚函数后手写函数指针表 | 得到同样的间接调用，还失去类型检查 | 认识到两者机制同构，规范应约束"哪里能用"而非"能不能用" |
| vtable 被链到 RAM（某些链接脚本/AVR） | RAM 莫名紧张 | 检查 map 文件中 `_ZTV*` 符号所在段，调整链接脚本/使用平台方案 |

---

## 10. 工具箱：让编译器亲口说出布局

前面各章的手工窥探是为了建立直觉，日常工作请用官方工具，它们不涉及 UB 且输出权威。

### 10.1 g++：`-fdump-lang-class`

```bash
# GCC 8+ 用 -fdump-lang-class（老版本叫 -fdump-class-hierarchy）
$ g++ -std=c++17 -c -fdump-lang-class diamond.cpp
$ ls *.class
diamond.cpp.001l.class          # 具体文件名随版本略有差异
```

dump 文件里能读到（4.4 节已展示过节选）：每个类的 `size/align`、每个基类子对象的偏移、vptr 用的是哪张表的哪个 address point、完整的 vtable 条目（含 vbase offset、offset-to-top、typeinfo、thunk）。**面试或排查布局问题时，这是一锤定音的证据来源。**

### 10.2 clang：`-fdump-record-layouts` / `-fdump-vtable-layouts`

```bash
# 类布局（成员偏移、填充、总大小），只需语法分析即可输出
$ clang++ -std=c++17 -Xclang -fdump-record-layouts -fsyntax-only diamond.cpp

# 虚表布局（各槽位、thunk、address point），需要走到代码生成
$ clang++ -std=c++17 -Xclang -fdump-vtable-layouts -c diamond.cpp -o /dev/null
```

clang 的输出比 GCC 的更易读（直接画出偏移表格），两者交叉验证很方便。

### 10.3 nm / c++filt：认识几个符号前缀

```bash
$ g++ -std=c++17 -c multi.cpp && nm multi.o | c++filt | sort -k3
```

| 符号前缀 | 含义 |
|---|---|
| `_ZTV` | vtable（虚函数表本体） |
| `_ZTI` | typeinfo 结构 |
| `_ZTS` | typeinfo 的类名字符串 |
| `_ZTT` | VTT（虚继承时的"表中表"） |
| `_ZTh` / `_ZTv` | non-virtual thunk / virtual thunk |
| `_ZTC` | construction vtable（构造期专用虚表） |

链接报 `undefined reference to 'vtable for X'` 时，十有八九是**第一个非内联虚函数（key function）没有提供定义**——编译器把 vtable 的发射位置锚定在 key function 所在的翻译单元，这条冷知识能救命。

### 10.4 gdb 技巧汇总

```bash
(gdb) info vtbl obj              # 打印对象的虚表内容
(gdb) set print object on        # 按动态类型打印多态指针/引用
(gdb) p /a *(void**)&obj         # 手动看 vptr
(gdb) x/8a *(void**)&obj         # 转储虚表前 8 个槽位（a = 地址格式，自动符号化）
(gdb) p &typeid(*ptr)            # 确认动态类型的 typeinfo
```

崩溃现场判断"vptr 是否被踩"：`p *(void**)obj` 的值如果不落在任何 `_ZTV` 符号附近（`info symbol` 验证），基本可断定对象已被越界写/释放后使用破坏。

---

## 11. 面试高频问答

**Q1：虚函数表存在哪里？什么时候生成？每个对象一张吗？**
编译期生成、链接期去重合并，位于只读数据段（`.rodata`/`.data.rel.ro`），**每个类一张**（含次级表则一组）；对象里只有 vptr。所以"多态的内存代价"要分两本账：对象侧每实例一个指针，类侧一张表加 typeinfo。

**Q2：vptr 什么时候被赋值？**
由编译器在**每一层构造函数**里插入代码写入：先写成当前层的表，执行完该层构造体后由更派生层覆写。析构时逆向降级。这直接推出 Q3。

**Q3：构造函数能不能是虚函数？为什么？**
不能。虚调用依赖 vptr，vptr 又要由构造函数写入——构造前无表可查（鸡生蛋）；且构造时对象的类型是静态确定的，多态没有意义。需要"运行期决定造什么"，用工厂模式解决。

**Q4：构造/析构函数里调用虚函数会怎样？**
合法但**不多态**：绑定到当前构造层的版本（机制见 Q2）。若该层是纯虚函数且被间接调用，运行期报 `pure virtual method called` 并 abort。

**Q5：inline 和 virtual 冲突吗？static 成员函数能是虚的吗？**
不冲突：`virtual` 关乎"通过指针/引用调用时查表"，`inline` 是优化建议——通过对象直接调用、或编译器去虚化成功（`final`、可证明动态类型）时照样内联。static 成员函数不能为虚：没有 this，就拿不到 vptr。

**Q6：虚函数调用一定走虚表吗？**
不一定。三种绕开：通过对象（非指针/引用）调用；`Base::f()` 显式限定（静态绑定，常用于派生类里调基类实现）；编译器去虚化（`final` 类/函数、上下文可证明类型、PGO 投机去虚化）。

**Q7：为什么多态基类必须虚析构？说到机制层。**
`delete p` 需要两件事都按**动态类型**做对：完整析构链、以及把 malloc 返回的原始地址交给 operator delete。虚析构在 vtable 里占 D1（仅析构）/D0（析构+释放）两个槽位，`delete` 走 D0 槽位的间接调用，多继承下槽内 thunk 还负责把 this 调回对象顶部。没有虚析构则派生部分不析构，且第二基类指针 delete 时 free 收到内部指针直接崩溃。

**Q8：sizeof 连环炮——空类？加虚函数？派生类再加虚函数？多继承？**
空类 1（对象地址必须唯一）；加任意个虚函数 → 8（一个 vptr，x86-64）；单继承派生类再加虚函数仍 8（追加到同一张表，共享 vptr）；两个多态基类的多继承 → 每个基类子对象一个 vptr（本文例子 sizeof=40）；空基类被 EBO 优化为 0。

**Q9：vtable 里除了虚函数指针还有什么？**
address point 之前的负索引区：offset-to-top（`dynamic_cast<void*>` 用）、typeinfo 指针（`typeid`/`dynamic_cast` 用）、虚继承时还有 vbase offset / vcall offset；正区里虚析构占两个槽位，多继承的次级表里放 thunk。

**Q10：dynamic_cast 和虚函数调用哪个贵？为什么？**
dynamic_cast 贵得多：虚调用是 O(1) 两次访存加间接跳转；dynamic_cast 要经 offset-to-top 找到最派生对象、再在 typeinfo 编码的继承图上遍历匹配，深层次/跨 so 时还可能退化为字符串比较。

**Q11：C 语言里怎么实现多态？和 C++ 虚表有何异同？**
结构体内嵌函数指针表——Linux 内核的 `file_operations` 就是范本：`filp->f_op->read(...)` 与 `(*obj->vptr[slot])(obj,...)` 同构。区别：C 的表手工维护（可运行期换表、每对象可不同表，更灵活也更易错），C++ 的表编译器生成（类型安全、支持继承合成、构造期自动切换，但每类固定一张）。

**Q12：成员函数指针为什么 16 字节？**
Itanium ABI 用 {ptr, adj} 两个字：ptr 偶数存函数地址、奇数存"1+vtable 字节偏移"以支持虚函数；adj 存多继承下的 this 调整量。调用时先判奇偶决定直调还是查表——所以它比普通函数指针慢。MSVC 表示法不同，大小随继承结构可变。

**Q13：嵌入式项目为什么常见 `-fno-exceptions -fno-rtti`？虚函数也要禁吗？**
异常：展开表占 flash 且 throw 路径无 WCET 上界，硬实时禁用理由最硬。RTTI：typeinfo/类名字符串占 flash，dynamic_cast 需求少，禁用损失小。虚函数：开销固定可预测、vtable 可驻 flash，技术上无须全局禁；合理做法是热路径/ISR 避免（用 CRTP/静态分派），冷路径正常使用；部分行业禁用更多出于认证成本与规范惯性。（展开见 9.3。）

---

## 12. 常见坑与排错总表

| # | 症状 | 根因（对象模型视角） | 定位手段 | 修复 |
|---|---|---|---|---|
| 1 | 虚调用崩溃，backtrace 顶层地址无符号 | vptr 被越界写/UAF 踩坏 | `p *(void**)obj` + `info symbol`，看是否还指向 `_ZTV*` | ASan + watchpoint 抓写入者 |
| 2 | `pure virtual method called` abort | 构造/析构期间接调用纯虚函数 | 崩溃栈里必有某层构造/析构函数 | 两段式初始化 |
| 3 | 基类指针 delete 后内存泄漏/ASan 报 mismatch | 无虚析构，静态绑定了 `Base::~Base` | ASan `alloc-dealloc-mismatch`、valgrind | 多态基类虚析构或 protected 非虚析构 |
| 4 | 多继承下 `free(): invalid pointer` | delete 了指向次级基类子对象的指针且无虚析构 | 打印指针与 `dynamic_cast<void*>` 对比 | 虚析构（D0+thunk 自动调整） |
| 5 | 放进 `vector<Base>` 后不多态 | 对象切片：拷贝构造不搬 vptr | `sizeof` 对比、打印 `typeid(*p)` | 存指针/智能指针 |
| 6 | `typeid(*p)` 总显示基类 | 基类非多态（无虚函数），typeid 走了编译期 | 检查基类有无 virtual 成员 | 给基类加虚析构 |
| 7 | dynamic_cast 跨 so 意外返回 nullptr | typeinfo 未合并且可见性 hidden | `nm -CD` 各 so 对比 `_ZTI` 地址 | 放开 RTTI 符号可见性 |
| 8 | 链接错 `undefined reference to vtable for X` | key function（首个非内联虚函数）未定义 | 找该类第一个声明的非内联虚函数 | 补上其定义 |
| 9 | 结构体比预期大很多 | 对齐填充/虚继承引入 vptr | `pahole`、`-fdump-lang-class` | 成员重排、去虚继承 |
| 10 | 开 `-O2` 后"虚函数没被调用" | 去虚化+内联，断点断不到 | 看汇编确认 devirtualization | 属正常优化，勿按 bug 处理 |
| 11 | ARM 固件 flash 超限 | `.ARM.exidx`/typeinfo 字符串膨胀 | `size -A`、`nm --size-sort | grep -E "ZTS|ZTI"` | `-fno-exceptions -fno-rtti` |
| 12 | placement new 的对象在 ARM 上崩溃 | 缓冲区未按 `alignof(T)` 对齐 | 打印地址模对齐值 | `alignas(T)` |

---

## 13. 自测题

> 先独立作答再翻第 14 章。动手验证优于空想——每题都能用本文的窥探手法在 20 行代码内实证。

**T1.** x86-64 下，下列四个类型的 sizeof 各是多少？说明每个数字的来源。

```cpp
struct E {};
struct A { virtual ~A() = default; };
struct B : A { virtual void f(); int x; };
struct C : E { int x; };
```

**T2.** 写出 Itanium ABI 下，编译器为 `p->f()`（p 为 `Base*`，f 是第 3 个声明的虚函数）生成的伪代码，并指出其中每一次内存访问。

**T3.** 以下代码输出什么？为什么？

```cpp
struct P {
    P() { whoami(); }
    virtual void whoami() { puts("P"); }
};
struct Q : P {
    Q() { whoami(); }
    void whoami() override { puts("Q"); }
};
int main() { Q q; }
```

**T4.** `struct C : A, B {}`（A、B 均有虚函数），`C c; B* pb = &c;` 后，`(void*)pb == (void*)&c` 成立吗？`pb->某虚函数()` 内部拿到的 this 又是多少？解释机制。

**T5.** 为什么虚继承会让一个**没有任何虚函数**的类也长出 vptr？vbase offset 存在哪里、什么时候被读？

**T6.** 从 vtable 槽位的角度解释：为什么 `delete basePtr`（有虚析构）在多继承下也能把正确的地址交给 `operator delete`？

**T7.** `dynamic_cast<Derived*>(basePtr)` 与虚函数调用相比，运行期各做了哪些事？哪个更贵？

**T8.** 解释 `sizeof(void (S::*)()) == 16` 中两个 8 字节各存什么；若该成员函数指针指向虚函数 `vf2`（vtable 第 2 槽），第一个字的值是多少？

**T9.** 嵌入式面试官问："项目要求 `-fno-exceptions -fno-rtti`，但允许虚函数，这个配置自洽吗？"给出你的分析。

**T10.** `void f(Shape s)` 与 `void f(const Shape& s)` 在多态行为上的区别是什么？从 vptr 的角度解释根因。

**T11.**（动手题）不看第 3 章代码，写一个程序：定义含两个虚函数的类，打印其对象的 vptr、两个槽位的函数地址，并通过槽位手动调用第二个虚函数。标注哪些行是 UB。

**T12.** 链接时报 `undefined reference to 'vtable for Foo'`，但你确认所有调用的函数都有定义。最可能缺的是什么？为什么编译器这样设计？

---

## 14. 自测题参考答案

**A1.** `sizeof(E)=1`：空类需保证不同对象地址不同。`sizeof(A)=8`：一个 vptr。`sizeof(B)=16`：继承 A 的 vptr（8）+ `int x`（4）+ 尾部填充 4（总大小须为对齐值 8 的倍数）；新增虚函数追加进同一张表，不加 vptr。`sizeof(C)=4`：EBO 把空基类 E 优化为 0 字节，只剩 int。

**A2.** 伪代码：

```c
vptr = *(void***)p;        // 访存 1：读对象头部 8 字节
fn   = vptr[2];            // 访存 2：第 3 个虚函数 → 槽位下标 2（字节偏移 16）
fn(p, ...);                // 间接调用，p 作为 this 经 rdi 传入
```

两次访存相互依赖（第二次的地址来自第一次的结果），再加一次间接跳转。

**A3.** 输出 `P` 然后 `Q`。构造 Q 时先跑 P 的构造函数：此刻 vptr 已被写为 **P 的表**，`whoami()` 查表得 `P::whoami`；进入 Q 构造体前 vptr 被覆写为 Q 的表，再调 `whoami()` 得 `Q::whoami`。构造期虚调用绑定到"当前构造层"。

**A4.** 不成立：B 是第二基类，上行转换时编译器给指针加上 B 子对象的偏移（本文布局中 +16），所以 `pb` 数值更大。但 `pb->fb()` 若被 C 覆盖，进入的是次级 vtable 中的 **thunk**：先 `this -= 16` 调回 C 起点再跳 `C::fb`——所以函数体内打印的 this 又等于 `&c`。

**A5.** 因为"从本类子对象到虚基类子对象的偏移"取决于最终派生类的布局，**不是编译期常量**，必须运行期查询。该偏移（vbase offset）存放在本类 vtable 地址点前面的负索引区；每次通过 B 类型的指针/引用访问虚基类 A 的成员时读取。为了有地方放这张表，B 即使没有虚函数也必须携带 vptr。

**A6.** 虚析构在 vtable 中占两个槽位：D1（complete，仅析构）与 D0（deleting，析构后调 operator delete）。`delete p` 编译为通过动态类型的表调用 **D0** 槽位；若 p 指向次级基类子对象，该槽位里是先做 this 调整（利用 offset-to-top/thunk）再执行的版本，因此 operator delete 收到的总是完整对象的起始地址——恰是当初 malloc 返回的地址。

**A7.** 虚调用：读 vptr → 读槽位 → 间接跳转，O(1)。`dynamic_cast` 下行：读 offset-to-top 定位最派生对象 → 读 typeinfo 得动态类型 → 在 typeinfo 编码的继承图上遍历（`__si_class_type_info`/`__vmi_class_type_info`），比较 typeinfo（通常指针比较，跨 so 可能 strcmp）并计算指针调整量。dynamic_cast 贵一个数量级以上，且开销随继承结构增长。

**A8.** 两个字为 `{ptr, adj}`：ptr 偶数时是函数真实地址（非虚），奇数时是 `1 + vtable 字节偏移`（虚）；adj 是调用前加到 this 上的偏移（多继承转换产生）。指向第 2 槽（字节偏移 8）的虚函数时 `ptr = 1 + 8 = 9`。

**A9.** 自洽且是嵌入式主流配置。三者机制独立：异常的成本在展开表（flash）与不可预测的 throw 路径（无 WCET 上界），禁用理由最硬；RTTI 的成本在 typeinfo/名字字符串（flash）与 dynamic_cast 遍历，需求少、禁用损失小；虚函数只依赖 vtable 和 vptr，**不依赖异常或 RTTI**，`-fno-rtti` 下 vtable 照常工作（typeinfo 槽位置空）。虚调用开销固定可预测，vtable 是 const 数据可驻 flash。补充边界：`-fno-rtti` 单独使用时，若仍开异常，被 throw 的类型仍会生成 typeinfo；两开关同用才能清干净。

**A10.** 按值传参发生**对象切片**：形参是由 `Shape` 拷贝构造出的全新对象，拷贝构造只搬运 Shape 子对象的数据成员，而 **vptr 不参与拷贝**、由构造函数按"正在构造的类型"写入——新对象 vptr 指向 Shape 的表，多态消失且派生成员丢失。按引用传参不构造新对象，vptr 仍是原派生类的，多态正常。

**A11.** 要点核对（对照 3.1 节 peek.cpp）：① `void** vptr = *(void***)&obj;` 取 vptr（UB 行）；② `vptr[0]`、`vptr[1]` 是按声明顺序的槽位；③ 手动调用需把槽位强转为 `void(*)(Class*)` 并把 `&obj` 作首参传入（UB 行）；④ 编译用 `-O0`，并注明整个窥探仅对 Itanium ABI 成立。

**A12.** 缺的是 **key function 的定义**——该类第一个声明的非内联虚函数。Itanium ABI 规定 vtable（连同 typeinfo）只在 key function 所在的翻译单元发射，以避免每个包含头文件的 .o 都生成一份再靠链接器去重。key function 只声明未定义时，没有任何翻译单元发射 vtable，于是构造函数里写 vptr 的那条指令引用不到 `_ZTV` 符号。修复：给 key function 提供定义（或将其内联，让发射策略回退到"处处发射 + 弱符号合并"）。

---

> **延伸阅读**：Lippman《Inside the C++ Object Model》（本文主题的经典全书）；Itanium C++ ABI 规范（vtable/thunk/成员指针的权威定义）；`gcc -fdump-lang-class` 输出 + 本仓库 `01_C语言与CPP/C++知识大全.md` 第 10 章的语法层内容对照阅读，效果最佳。
