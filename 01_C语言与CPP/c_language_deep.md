# C 语言深入指南（嵌入式方向）

## 一、指针深入

### 1.1 指针的本质

指针就是一个变量，它存的是**内存地址**，而不是普通的值。

```c
#include <stdio.h>

int main() {
    int a = 10;
    int *p = &a;        // p 存的是 a 的地址

    printf("a 的值:       %d\n", a);        // 10
    printf("a 的地址:     %p\n", &a);       // 0x7ffd1234
    printf("p 的值:       %p\n", p);        // 0x7ffd1234（和 &a 一样）
    printf("p 指向的值:   %d\n", *p);       // 10（解引用，拿到 a 的值）
    printf("p 自己的地址: %p\n", &p);       // p 自己也有地址

    return 0;
}
```


内存模型：

```
地址        内容
0x7ffd1234  10          ← 变量 a
0x7ffd1238  0x7ffd1234  ← 变量 p（存的是 a 的地址）
```

### 1.2 指针的类型意义

指针类型决定了**解引用时读几个字节**以及**指针运算的步长**。

```c
#include <stdio.h>

int main() {
    int a = 0x12345678;
    char *pc = (char *)&a; //类型强转
    int  *pi = &a;

    printf("char* 解引用: 0x%02x\n", *pc);  // 0x78（只读1字节，小端序最低字节）
    printf("int*  解引用: 0x%08x\n", *pi);  // 0x12345678（读4字节）

    // 指针运算步长
    printf("pc + 1 = %p\n", pc + 1);   // 偏移 1 字节
    printf("pi + 1 = %p\n", pi + 1);   // 偏移 4 字节（一个 int 的大小） //根据类型偏移

    return 0;
}
```

### 1.3 指针与数组

```c
#include <stdio.h>

void print_array(int *arr, int len) {
    for (int i = 0; i < len; i++) {
        // arr[i] 等价于 *(arr + i)
        printf("arr[%d] = %d (地址: %p)\n", i, arr[i], &arr[i]);
    }
}

int main() {
    int arr[] = {10, 20, 30, 40, 50};
    int len = sizeof(arr) / sizeof(arr[0]);

    // 数组名就是首元素的地址
    printf("arr 的值:   %p\n", arr);
    printf("&arr[0]:    %p\n", &arr[0]);   // 两者相同

    print_array(arr, len);

    return 0;
}
```

### 1.4 多级指针

```c
#include <stdio.h>

int main() {
    int a = 100;
    int *p = &a;       // 一级指针，存 a 的地址
    int **pp = &p;     // 二级指针，存 p 的地址

    printf("a   = %d\n", a);       // 100
    printf("*p  = %d\n", *p);      // 100
    printf("**pp = %d\n", **pp);   // 100   最终都指向的是a

    // 通过二级指针修改 a 的值
    **pp = 200;
    printf("修改后 a = %d\n", a);  // 200

    return 0;
}
```

```
内存关系：
pp → p → a
**pp 就是 a
```

### 1.5 函数指针

```c
#include <stdio.h>

// 普通函数
int add(int a, int b) { return a + b; }
int sub(int a, int b) { return a - b; }
int mul(int a, int b) { return a * b; }

int main() {
    // 定义函数指针：指向"接收两个int，返回int"的函数
    int (*op)(int, int);

    op = add;
    printf("add: %d\n", op(3, 4));   // 7

    op = sub;
    printf("sub: %d\n", op(3, 4));   // -1

    op = mul;
    printf("mul: %d\n", op(3, 4));   // 12

    return 0;
}
```

**函数指针数组（实用场景：命令分发）：**

```c
#include <stdio.h>
#include <string.h>

void cmd_start(void) { printf("系统启动\n"); }
void cmd_stop(void)  { printf("系统停止\n"); }
void cmd_reset(void) { printf("系统重置\n"); }

typedef void (*cmd_func_t)(void);

typedef struct {
    const char *name;
    cmd_func_t  func;
} command_t;

int main() {
    command_t cmds[] = {
        {"start", cmd_start},
        {"stop",  cmd_stop},
        {"reset", cmd_reset},
    };
    int cmd_count = sizeof(cmds) / sizeof(cmds[0]);

    char input[32];
    printf("请输入命令: ");
    scanf("%s", input); //根据用户的输入来匹配相应的命令然后来执行

    for (int i = 0; i < cmd_count; i++) {
        if (strcmp(input, cmds[i].name) == 0) {
            cmds[i].func();   // 通过函数指针调用
            return 0;
        }
    }
    printf("未知命令\n");
    return 1;
}
```

### 1.6 回调函数

把函数指针作为参数传给另一个函数，让被调用者在合适的时候"回头调用"你传入的函数：

```c
#include <stdio.h>

// 回调函数类型
typedef void (*event_cb_t)(const char *event, int data);

// 模拟事件系统
void on_temperature(const char *event, int data) {
    printf("[温度回调] %s: %d°C\n", event, data);
}

void on_humidity(const char *event, int data) {
    printf("[湿度回调] %s: %d%%\n", event, data);
}

// 注册并触发事件
void trigger_event(const char *event, int data, event_cb_t callback) {     //将函数指针作为参数传给另一个函数
    printf("检测到事件: %s\n", event);
    callback(event, data);   // 调用回调函数
}

int main() {
    trigger_event("温度过高", 85, on_temperature);
    trigger_event("湿度过低", 20, on_humidity);
    return 0;
}
```

---

## 二、内存管理

### 2.1 内存区域划分

```
高地址  ┌─────────────────┐
        │     栈 (Stack)    │  ← 局部变量、函数调用帧（自动分配释放）
        │        ↓          │
        │                  │
        │        ↑          │
        │    堆 (Heap)      │  ← malloc/free 手动管理
        ├─────────────────┤
        │    BSS 段        │  ← 未初始化的全局变量（自动清零）
        ├─────────────────┤
        │    数据段 (.data) │  ← 已初始化的全局变量
        ├─────────────────┤
        │    代码段 (.text) │  ← 程序指令（只读）
低地址  └─────────────────┘
```

```c
#include <stdio.h>
#include <stdlib.h>

int global_init = 100;       // .data 段
int global_uninit;           // BSS 段（自动初始化为 0）

int main() {
    int local = 10;                    // 栈
    int *heap = malloc(sizeof(int));   // 堆
    *heap = 20;

    printf("代码段: %p\n", (void *)main);         // 函数地址在代码段
    printf("数据段: %p\n", &global_init);          // 全局变量在数据段
    printf("BSS段:  %p\n", &global_uninit);
    printf("栈:     %p\n", &local);                // 栈地址
    printf("堆:     %p\n", heap);                  // 堆地址

    free(heap);
    return 0;
}
```

### 2.2 malloc / free

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main() {
    // 1. 分配单个变量
    int *p = malloc(sizeof(int));  //申请一个int大小的空间，从堆里面
    if (p == NULL) {
        printf("内存分配失败\n");
        return 1;
    }
    *p = 42;
    printf("*p = %d\n", *p);
    free(p);             // 释放后 p 仍然指向那块内存（悬空指针）
    p = NULL;            // 好习惯：free 后置 NULL

    // 2. 分配数组
    int n = 5;
    int *arr = malloc(n * sizeof(int));
    if (arr == NULL) return 1;

    for (int i = 0; i < n; i++) {
        arr[i] = i * 10;
    }
    for (int i = 0; i < n; i++) {
        printf("arr[%d] = %d\n", i, arr[i]);
    }
    free(arr);
    arr = NULL;

    // 3. calloc：分配并清零
    int *zeros = calloc(n, sizeof(int));   // 全部初始化为 0
    for (int i = 0; i < n; i++) {
        printf("zeros[%d] = %d\n", i, zeros[i]);   // 全是 0
    }
    free(zeros);

    // 4. realloc：调整已分配内存的大小
    int *buf = malloc(3 * sizeof(int));
    buf[0] = 1; buf[1] = 2; buf[2] = 3;

    buf = realloc(buf, 5 * sizeof(int));   // 扩大到 5 个
    buf[3] = 4;
    buf[4] = 5;

    for (int i = 0; i < 5; i++) {
        printf("buf[%d] = %d\n", i, buf[i]);
    }
    free(buf);

    return 0;
}
```

### 2.3 常见内存错误

```c
// ❌ 内存泄漏：分配了不释放
void memory_leak() {
    int *p = malloc(100);
    // 函数结束，p 被销毁，但 malloc 的内存没 free
    // 100 字节永远找不回来了
}

// ✅ 正确写法
void no_leak() {
    int *p = malloc(100);
    // ... 使用 p ...
    free(p);
    p = NULL;
}

// ❌ 悬空指针：free 后继续使用
void dangling_ptr() {
    int *p = malloc(sizeof(int));
    *p = 10;
    free(p);
    printf("%d\n", *p);   // 未定义行为！内存已释放
}

// ❌ 重复释放
void double_free() {
    int *p = malloc(sizeof(int));
    free(p);
    free(p);   // 未定义行为！已释放的内存不能再次释放
}

// ❌ 数组越界
void out_of_bounds() {
    int arr[5] = {1, 2, 3, 4, 5};
    arr[10] = 100;   // 越界写入，破坏其他内存
}

// ❌ 使用未初始化的内存
void use_uninitialized() {
    int *p = malloc(sizeof(int));
    printf("%d\n", *p);   // 未定义行为，值是随机的
    // 应该先赋值 *p = 0; 再使用
}
```

### 2.4 嵌入式中的内存池

在嵌入式系统中，频繁 malloc/free 会产生内存碎片，通常用固定大小的内存池：

```c
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define BLOCK_SIZE  64       // 每个块 64 字节
#define BLOCK_COUNT 10       // 共 10 个块

// 内存池
static uint8_t pool[BLOCK_COUNT][BLOCK_SIZE];
static uint8_t used[BLOCK_COUNT] = {0};   // 0=空闲, 1=已用

void *pool_alloc(void) {
    for (int i = 0; i < BLOCK_COUNT; i++) {
        if (!used[i]) {
            used[i] = 1;
            return pool[i];
        }
    }
    return NULL;   // 池满
}

void pool_free(void *ptr) {
    for (int i = 0; i < BLOCK_COUNT; i++) {
        if (pool[i] == ptr) {
            used[i] = 0;
            return;
        }
    }
}

int main(void) {
    void *p1 = pool_alloc();
    void *p2 = pool_alloc();

    memset(p1, 0xAA, BLOCK_SIZE);
    memset(p2, 0xBB, BLOCK_SIZE);     //标准库函数，将p1以及p2后大小为BLOCK_SIZE大小的空间全部填充为相应的值

    printf("p1 = %p, p2 = %p\n", p1, p2);

    pool_free(p1);
    pool_free(p2);

    return 0;
}
```

---

## 三、结构体深入

### 3.1 结构体基础与内存对齐

```c
#include <stdio.h>

// 结构体定义
struct point {
    int x;
    int y;
};

// 使用 typedef 简化
typedef struct {
    char name[32];
    int age;
    float score;
} student_t;

int main() {
    struct point p = {10, 20};
    printf("x=%d, y=%d\n", p.x, p.y);

    student_t s = {"张三", 20, 95.5};
    printf("姓名: %s, 年龄: %d, 成绩: %.1f\n", s.name, s.age, s.score);

    // 结构体大小（内存对齐）
    printf("student_t 大小: %zu 字节\n", sizeof(student_t));

    return 0;
}
```

**内存对齐规则：** 编译器会按成员的对齐要求插入填充字节：

```c
#include <stdio.h>

struct bad {
    char a;     // 1 字节
    int b;      // 4 字节，需要对齐到 4 的倍数
    char c;     // 1 字节
};  // 实际大小：12 字节（不是 6）

struct good {
    int b;      // 4 字节
    char a;     // 1 字节
    char c;     // 1 字节
    // 2 字节填充
};  // 实际大小：8 字节

int main() {
    printf("bad:  %zu\n", sizeof(struct bad));   // 12
    printf("good: %zu\n", sizeof(struct good));  // 8
    return 0;
}
```

**嵌入式技巧：** 把大成员放前面，小成员放后面，可以节省内存。

### 3.2 结构体指针

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char name[32];
    int id;
    float voltage;
} device_t;

void print_device(const device_t *dev) {
    printf("设备: %s (ID:%d), 电压: %.2fV\n", dev->name, dev->id, dev->voltage);
}

int main() {
    // 栈上创建
    device_t sensor = {"温度传感器", 1001, 3.3};  //局部变量
    print_device(&sensor);

    // 堆上创建
    device_t *dev = malloc(sizeof(device_t));
    if (dev == NULL) return 1;

    strcpy(dev->name, "湿度传感器");
    dev->id = 1002;
    dev->voltage = 5.0;
    print_device(dev);

    free(dev);
    return 0;
}
```

`->` 是结构体指针专用的成员访问运算符：`dev->name` 等价于 `(*dev).name`。

### 3.3 结构体与函数指针（面向对象模拟）

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// 前向声明
typedef struct device device_t;

// 操作接口
typedef struct {
    void (*init)(device_t *dev);
    void (*read)(device_t *dev);
    void (*print)(const device_t *dev);
} device_ops_t;

// 设备结构体
struct device {
    char name[32];
    int id;
    float value;
    const device_ops_t *ops;   // 操作接口
};

// 温度传感器的实现
static void temp_init(device_t *dev) {
    printf("[温度传感器] 初始化 %s\n", dev->name);
    dev->value = 0.0;
}

static void temp_read(device_t *dev) {
    dev->value = 25.6;   // 模拟读取温度
}

static void temp_print(const device_t *dev) {
    printf("[%s] ID:%d 温度: %.1f°C\n", dev->name, dev->id, dev->value);
}

static const device_ops_t temp_ops = {
    .init  = temp_init,
    .read  = temp_read,
    .print = temp_print,
};

int main(void) {
    device_t sensor = {
        .name = "LM35",
        .id = 1,
        .ops = &temp_ops,
    };

    sensor.ops->init(&sensor);
    sensor.ops->read(&sensor);
    sensor.ops->print(&sensor);

    return 0;
}
```

---

## 四、位操作（嵌入式必备）

### 4.1 基本位运算

```c
#include <stdio.h>

int main() {
    unsigned char a = 0b10101010;   // 0xAA
    unsigned char b = 0b11001100;   // 0xCC

    printf("a & b  = 0x%02X\n", a & b);   // 0x88 = 10001000（与）
    printf("a | b  = 0x%02X\n", a | b);   // 0xEE = 11101110（或）
    printf("a ^ b  = 0x%02X\n", a ^ b);   // 0x66 = 01100110（异或）
    printf("~a     = 0x%02X\n", (unsigned char)~a); // 0x55 = 01010101（取反）
    printf("a << 2 = 0x%02X\n", a << 2);  // 0xA8 = 10101000（左移）
    printf("a >> 2 = 0x%02X\n", a >> 2);  // 0x2A = 00101010（右移）

    return 0;
}
```

### 4.2 寄存器操作（嵌入式核心）

```c
#include <stdio.h>
#include <stdint.h>

// 模拟一个 32 位寄存器
uint32_t GPIO_CONFIG = 0x00000000;

// 位定义
#define GPIO_MODE_BIT      0     // bit[1:0]  模式
#define GPIO_MODE_MASK     (0x3 << GPIO_MODE_BIT)
#define GPIO_SPEED_BIT     2     // bit[3:2]  速度
#define GPIO_SPEED_MASK    (0x3 << GPIO_SPEED_BIT)
#define GPIO_PULL_BIT      4     // bit[5:4]  上拉/下拉
#define GPIO_PULL_MASK     (0x3 << GPIO_PULL_BIT)
#define GPIO_OUTPUT_BIT    8     // bit[8]    输出类型
#define GPIO_OUTPUT_MASK   (0x1 << GPIO_OUTPUT_BIT)

// 设置某个字段
#define SET_FIELD(reg, mask, bit, val) \
    do { \
        (reg) &= ~(mask);              /* 清除目标位 */ \
        (reg) |= ((val) << (bit)) & (mask);  /* 写入新值 */ \
    } while(0)

// 读取某个字段
#define GET_FIELD(reg, mask, bit) \
    (((reg) & (mask)) >> (bit))

int main(void) {
    // 配置 GPIO：模式=输出(01)，速度=高速(10)，无上下拉(00)，推挽输出(0)
    SET_FIELD(GPIO_CONFIG, GPIO_MODE_MASK,   GPIO_MODE_BIT,   0x1);
    SET_FIELD(GPIO_CONFIG, GPIO_SPEED_MASK,  GPIO_SPEED_BIT,  0x2);
    SET_FIELD(GPIO_CONFIG, GPIO_PULL_MASK,   GPIO_PULL_BIT,   0x0);
    SET_FIELD(GPIO_CONFIG, GPIO_OUTPUT_MASK, GPIO_OUTPUT_BIT, 0x0);

    printf("GPIO_CONFIG = 0x%08X\n", GPIO_CONFIG);
    printf("模式: %u\n", GET_FIELD(GPIO_CONFIG, GPIO_MODE_MASK, GPIO_MODE_BIT));
    printf("速度: %u\n", GET_FIELD(GPIO_CONFIG, GPIO_SPEED_MASK, GPIO_SPEED_BIT));

    return 0;
}
```

### 4.3 常用位操作技巧

```c
#include <stdio.h>
#include <stdint.h>

int main(void) {
    uint32_t flags = 0;

    // 1. 置位（把第 3 位设为 1）
    flags |= (1 << 3);
    printf("置位后: 0x%08X\n", flags);     // 0x00000008

    // 2. 清位（把第 3 位设为 0）
    flags &= ~(1 << 3);
    printf("清位后: 0x%08X\n", flags);     // 0x00000000

    // 3. 翻转位（把第 5 位取反）
    flags ^= (1 << 5);
    printf("翻转后: 0x%08X\n", flags);     // 0x00000020

    // 4. 检查某位是否为 1
    if (flags & (1 << 5)) {
        printf("第 5 位为 1\n");
    }

    // 5. 不用临时变量交换两个数
    int x = 10, y = 20;
    x ^= y;
    y ^= x;
    x ^= y;
    printf("交换后: x=%d, y=%d\n", x, y);  // x=20, y=10

    return 0;
}
```

---

## 五、预处理器

### 5.1 宏函数

```c
#include <stdio.h>

// 普通宏
#define PI 3.14159

// 带参数的宏（注意加括号！）
#define SQUARE(x)   ((x) * (x))
#define MAX(a, b)   ((a) > (b) ? (a) : (b))
#define MIN(a, b)   ((a) < (b) ? (a) : (b))
#define ABS(x)      ((x) < 0 ? -(x) : (x))

// 多行宏（用 \ 续行）
#define PRINT_ARRAY(arr, len)           \
    do {                                \
        printf("[");                    \
        for (int i = 0; i < (len); i++) { \
            if (i > 0) printf(", ");    \
            printf("%d", (arr)[i]);     \
        }                               \
        printf("]\n");                  \
    } while(0)

// 宏拼接和字符串化
#define STR(x)  #x                  // 转字符串
#define CONCAT(a, b)  a##b          // 拼接标识符

int main(void) {
    printf("PI = %f\n", PI);
    printf("SQUARE(3+4) = %d\n", SQUARE(3+4));   // 正确：((3+4)*(3+4)) = 49

    int arr[] = {1, 2, 3, 4, 5};
    PRINT_ARRAY(arr, 5);

    printf("STR(hello) = %s\n", STR(hello));  // "hello"

    int xy = 100;
    printf("CONCAT(x,y) = %d\n", CONCAT(x, y));  // xy → 100

    return 0;
}
```

### 5.2 条件编译

```c
#include <stdio.h>

// 根据平台选择不同实现
#ifdef __linux__
    #define PLATFORM "Linux"
#elif defined(__APPLE__)
    #define PLATFORM "macOS"
#elif defined(_WIN32)
    #define PLATFORM "Windows"
#else
    #define PLATFORM "Unknown"
#endif

// 调试开关
#ifdef DEBUG
    #define DBG_PRINT(fmt, ...) \
        printf("[DEBUG %s:%d] " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__)
#else
    #define DBG_PRINT(fmt, ...)   // 空，不输出
#endif

// 头文件保护（防止重复包含）
#ifndef MY_MODULE_H
#define MY_MODULE_H

// 头文件内容...

#endif  // MY_MODULE_H

int main(void) {
    printf("平台: %s\n", PLATFORM);

    DBG_PRINT("变量 x = %d", 42);
    DBG_PRINT("进入 main 函数");

    printf("程序结束\n");
    return 0;
}
```

```bash
# 编译时定义 DEBUG 宏
gcc -DDEBUG main.c -o main
```

### 5.3 `#pragma` 与 `__attribute__`

```c
#include <stdio.h>

// 结构体紧凑排列（不填充对齐字节）
#pragma pack(1)                   														//以一个字节对其（紧凑对齐）
typedef struct {
    char a;     // 1 字节
    int b;      // 4 字节
    char c;     // 1 字节
} packed_t;     // 总共 6 字节（不是 12）
#pragma pack()                                            //恢复默认对齐，网络协议、硬件寄存器映射，要求数据紧凑排列不能有空隙，否则字段偏移会错位。

// GCC 属性
typedef struct {
    char name[32] __attribute__((aligned(4)));   // 4 字节对齐，地址必须是4的倍数
    int value;
} aligned_t;

// 标记函数为废弃
void old_func(void) __attribute__((deprecated("请使用 new_func 代替")));    

void old_func(void) {
    printf("这是旧函数\n");
}

// 标记函数不返回
void fatal(const char *msg) __attribute__((noreturn));

void fatal(const char *msg) {
    printf("致命错误: %s\n", msg);
    while(1);   // 不返回
}

int main(void) {
    printf("packed_t 大小: %zu\n", sizeof(packed_t));   // 6
    printf("aligned_t 大小: %zu\n", sizeof(aligned_t));

    // old_func();   // 编译会发出 deprecated 警告

    return 0;
}
```

---

## 六、联合体（union）与枚举（enum）

### 6.1 联合体

联合体的所有成员**共享同一块内存**，大小等于最大成员的大小：

```c
#include <stdio.h>
#include <stdint.h>
#include <string.h>

// 联合体：所有成员共享内存
typedef union {
    uint32_t raw;           // 整体访问
    struct {
        uint8_t r;          // 最低字节
        uint8_t g;
        uint8_t b;
        uint8_t a;
    } channel;              // 分通道访问
} color_t;

// 嵌入式常用：类型双关（type punning）
typedef union {
    float f;
    uint32_t u;
    uint8_t bytes[4];
} float_raw_t;

int main(void) {
    // 颜色示例
    color_t c;
    c.channel.r = 255;
    c.channel.g = 128;
    c.channel.b = 0;
    c.channel.a = 255;
    printf("RGBA: (%d, %d, %d, %d)\n", c.channel.r, c.channel.g, c.channel.b, c.channel.a);
    printf("原始值: 0x%08X\n", c.raw);

    // 浮点数的字节表示
    float_raw_t val;
    val.f = 3.14f;
    printf("float 3.14 的字节: %02X %02X %02X %02X\n",
           val.bytes[0], val.bytes[1], val.bytes[2], val.bytes[3]);
    printf("uint32 表示: 0x%08X\n", val.u);

    return 0;
}
```

### 6.2 枚举

```c
#include <stdio.h>
//枚举一般作为事件状态来看
// 系统状态机
typedef enum {
    STATE_IDLE = 0,
    STATE_RUNNING,
    STATE_PAUSED,
    STATE_ERROR,
    STATE_COUNT   // 自动统计有几个状态
} system_state_t;

// 错误码
typedef enum {
    ERR_NONE = 0,
    ERR_TIMEOUT = -1,
    ERR_OVERFLOW = -2,
    ERR_PARAM = -3,
} error_code_t;

const char *state_names[] = {
    [STATE_IDLE]    = "空闲",
    [STATE_RUNNING] = "运行中",
    [STATE_PAUSED]  = "已暂停",
    [STATE_ERROR]   = "错误",
};

int main(void) {
    system_state_t state = STATE_IDLE;

    printf("当前状态: %s (%d)\n", state_names[state], state);

    state = STATE_RUNNING;
    printf("当前状态: %s (%d)\n", state_names[state], state);

    printf("状态总数: %d\n", STATE_COUNT);

    error_code_t err = ERR_TIMEOUT;
    printf("错误码: %d\n", err);

    return 0;
}
```

---

## 七、链表（嵌入式常用数据结构）

### 7.1 单链表

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct node {
    int data;
    struct node *next;
} node_t;

// 创建节点
node_t *create_node(int data) {
    node_t *node = malloc(sizeof(node_t));
    if (node == NULL) return NULL;
    node->data = data;
    node->next = NULL;
    return node;
}//空节点，并不指向任何数

// 头插法
void push_front(node_t **head, int data) {
    node_t *node = create_node(data)  ;
    node->next = *head;
    *head = node;
}

// 尾插法
void push_back(node_t **head, int data) {
    node_t *node = create_node(data);
    if (*head == NULL) {
        *head = node;
        return;
    }
    node_t *cur = *head;
    while (cur->next != NULL) {
        cur = cur->next;
    }
    cur->next = node;
}

// 删除节点
void delete_node(node_t **head, int data) {
    node_t *cur = *head;
    node_t *prev = NULL;

    while (cur != NULL) {
        if (cur->data == data) {
            if (prev == NULL) {
                *head = cur->next;   // 删除头节点
            } else {
                prev->next = cur->next;
            }
            free(cur);
            return;
        }
        prev = cur;
        cur = cur->next;
    }
}

// 打印链表
void print_list(const node_t *head) {
    const node_t *cur = head;
    while (cur != NULL) {
        printf("%d", cur->data);
        if (cur->next) printf(" -> ");
        cur = cur->next;
    }
    printf("\n");
}

// 释放链表
void free_list(node_t **head) {
    node_t *cur = *head;
    while (cur != NULL) {
        node_t *next = cur->next;
        free(cur);
        cur = next;
    }
    *head = NULL;
}

int main(void) {
    node_t *list = NULL;

    push_back(&list, 10);
    push_back(&list, 20);
    push_back(&list, 30);
    push_front(&list, 5);

    printf("链表: ");
    print_list(list);   // 5 -> 10 -> 20 -> 30

    delete_node(&list, 20);
    printf("删除 20: ");
    print_list(list);   // 5 -> 10 -> 30

    free_list(&list);
    return 0;
}
```

### 7.2 Linux 内核链表（侵入式链表）

Linux 内核使用一种特殊的侵入式链表，把链表节点嵌入到数据结构内部：

```c
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>

// 简化版 Linux 内核链表
struct list_head {
    struct list_head *next;
    struct list_head *prev;
};

// 通过成员地址反推结构体地址
#define container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))

#define list_entry(ptr, type, member) \
    container_of(ptr, type, member)

// 初始化链表头
#define LIST_HEAD_INIT(name) { &(name), &(name) }
#define LIST_HEAD(name) struct list_head name = LIST_HEAD_INIT(name)

// 添加节点（在 head 之后插入）
static inline void list_add(struct list_head *new_node, struct list_head *head) {
    new_node->next = head->next;
    new_node->prev = head;
    head->next->prev = new_node;
    head->next = new_node;
}

// 遍历链表
#define list_for_each(pos, head) \
    for (pos = (head)->next; pos != (head); pos = pos->next)

#define list_for_each_entry(pos, head, member) \
    for (pos = list_entry((head)->next, typeof(*pos), member); \
         &pos->member != (head); \
         pos = list_entry(pos->member.next, typeof(*pos), member))

// 自定义数据结构，内嵌链表节点
typedef struct {
    int id;
    char name[32];
    float value;
    struct list_head list;   // 链表节点嵌入在结构体内部
} sensor_t;

int main(void) {
    LIST_HEAD(sensor_list);   // 链表头

    // 创建传感器
    sensor_t s1 = {1, "温度", 25.5};
    sensor_t s2 = {2, "湿度", 60.0};
    sensor_t s3 = {3, "气压", 101.3};

    list_add(&s1.list, &sensor_list);
    list_add(&s2.list, &sensor_list);
    list_add(&s3.list, &sensor_list);

    // 遍历
    sensor_t *pos;
    list_for_each_entry(pos, &sensor_list, list) {
        printf("传感器 %d: %s = %.1f\n", pos->id, pos->name, pos->value);
    }

    return 0;
}
```

---

## 八、volatile 与 const（嵌入式关键字）

### 8.1 volatile

告诉编译器：这个变量**随时可能被外部改变**，不要优化对它的读写。

```c
#include <stdio.h>
#include <stdint.h>

// 模拟硬件寄存器（必须用 volatile）
volatile uint32_t *const UART_STATUS  = (uint32_t *)0x40011000;
volatile uint32_t *const UART_DATA    = (uint32_t *)0x40011004;

// 没有 volatile 的问题：
// int flag = 0;
// 编译器可能优化成：只读一次 flag，放入寄存器，后面一直用寄存器的值
// 中断里修改了 flag 的值，主循环读不到

// 正确写法：
volatile int flag = 0;

void interrupt_handler(void) {
    flag = 1;   // 中断里设置标志
}

int main(void) {
    // 等待 UART 就绪
    while (!(*UART_STATUS & 0x01)) {
        // 没有 volatile，编译器可能优化成死循环
        // 因为它认为 UART_STATUS 不会变
    }

    // 读取数据
    uint32_t data = *UART_DATA;
    printf("收到数据: 0x%08X\n", data);

    return 0;
}
```

### 8.2 const 的多种用法

```c
#include <stdio.h>

int main(void) {
    int x = 10;

    // 1. 指向常量的指针（不能通过指针修改值，但指针本身可以改）
    const int *p1 = &x;
    // *p1 = 20;       // ❌ 编译错误
    p1 = NULL;          // ✅ 指针本身可以改

    // 2. 常量指针（指针本身不能改，但可以修改指向的值）
    int *const p2 = &x;
    *p2 = 20;           // ✅ 可以修改值
    // p2 = NULL;       // ❌ 编译错误

    // 3. 指向常量的常量指针（都不能改）
    const int *const p3 = &x;
    // *p3 = 20;        // ❌
    // p3 = NULL;       // ❌

    return 0;
}
```

**嵌入式中的典型用法：**

```c
// 只读寄存器
volatile const uint32_t *STATUS_REG = (uint32_t *)0x40000000;

// 只读配置表（放在 Flash 中）
const uint32_t config_table[] = {
    0x00000001,
    0x000000FF,
    0x00001234,
};

// 函数参数用 const 防止意外修改
void process_data(const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        printf("%02X ", data[i]);
        // data[i] = 0;   // ❌ 不能修改
    }
    printf("\n");
}
```

---

## 九、常用技巧速查

```
┌──────────────────────────────────────────────────────────────┐
│                    C 语言嵌入式速查表                          │
├────────────────┬─────────────────────────────────────────────┤
│ sizeof(type)   │ 获取类型大小（字节）                          │
│ offsetof(s,m)  │ 结构体成员偏移量                              │
│ typeof(x)      │ 获取变量类型（GCC 扩展）                      │
├────────────────┼─────────────────────────────────────────────┤
│ &              │ 取地址                                       │
│ *              │ 解引用                                       │
│ ->             │ 结构体指针访问成员                             │
│ .              │ 结构体变量访问成员                             │
├────────────────┼─────────────────────────────────────────────┤
│ |= (1 << n)    │ 置位                                        │
│ &= ~(1 << n)   │ 清位                                        │
│ ^= (1 << n)    │ 翻转位                                      │
│ & (1 << n)     │ 检查位                                      │
├────────────────┼─────────────────────────────────────────────┤
│ volatile       │ 防止编译器优化（硬件寄存器、中断共享变量）        │
│ const          │ 只读保护                                      │
│ static         │ 限制作用域 / 静态存储                          │
│ extern         │ 声明外部变量/函数                              │
├────────────────┼─────────────────────────────────────────────┤
│ malloc/free    │ 堆内存分配/释放                               │
│ calloc         │ 分配并清零                                    │
│ realloc        │ 调整大小                                      │
├────────────────┼─────────────────────────────────────────────┤
│ __FILE__       │ 当前源文件名                                  │
│ __LINE__       │ 当前行号                                      │
│ __func__       │ 当前函数名                                    │
│ __VA_ARGS__    │ 可变参数宏的参数                               │
└────────────────┴─────────────────────────────────────────────┘
```


---

# 补充：嵌入式 Linux 中更容易踩坑的 C 语言点

## 十、`realloc` 的安全写法

前文示例里直接把 `realloc` 的返回值赋回原指针，学习时可以理解概念，但实际项目中不推荐这样写。因为 `realloc` 失败会返回 `NULL`，原来的内存仍然有效；如果直接覆盖原指针，就会丢失原内存地址，造成内存泄漏。

```c
#include <stdlib.h>

int resize_buffer(int **buf, size_t new_count) {
    int *tmp = realloc(*buf, new_count * sizeof(int));
    if (tmp == NULL) {
        return -1;      // 原来的 *buf 仍然有效
    }

    *buf = tmp;
    return 0;
}
```

嵌入式 Linux 应用里，如果内存上限比较紧张，更常见的策略是提前规划固定缓冲区、内存池或环形缓冲区，而不是频繁扩容。

## 十一、严格别名、对齐与未定义行为

底层代码经常需要把字节流解析成结构体，但不能随意把 `uint8_t *` 强转成结构体指针。原因有两个：

- 对齐风险：某些 CPU 对非对齐访问会异常，或性能很差。
- 严格别名风险：编译器优化时可能假设不同类型指针不会指向同一块内存。

不推荐：

```c
typedef struct {
    unsigned short id;
    unsigned int value;
} packet_t;

void parse(unsigned char *buf) {
    packet_t *pkt = (packet_t *)buf;   // 可能未对齐，也可能违反严格别名
}
```

更稳妥：

```c
#include <string.h>

void parse(const unsigned char *buf) {
    packet_t pkt;
    memcpy(&pkt, buf, sizeof(pkt));
}//将buf内容写入pkt内，这样可以以结构体方式访问
```

如果解析网络协议、串口协议或 Flash 中的二进制数据，优先使用 `memcpy`、显式移位和大小端转换。

## 十二、大小端处理

多字节数据在不同 CPU 或协议中可能有不同字节序：

- 小端：低字节放低地址，常见于 x86、很多 ARM Linux 配置。
- 大端：高字节放低地址，网络字节序就是大端。

协议解析中不要直接依赖本机字节序：

```c
#include <stdint.h>

uint16_t read_be16(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | p[1];
}

uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) |
           ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |
           ((uint32_t)p[3]);
}
```

网络编程中可以使用 `htons`、`htonl`、`ntohs`、`ntohl`；裸协议解析中建议自己明确字段字节序。

## 十三、内存映射寄存器与 `uintptr_t`

访问硬件寄存器时，地址本质是整数，但 C 语言里指针和整数不应该随意混用。表达硬件地址时可以使用 `uintptr_t`，再转成 `volatile` 指针。

```c
#include <stdint.h>

#define GPIO_BASE_ADDR  ((uintptr_t)0x40020000u)
#define GPIO_MODER      (*(volatile uint32_t *)(GPIO_BASE_ADDR + 0x00u))
#define GPIO_ODR        (*(volatile uint32_t *)(GPIO_BASE_ADDR + 0x14u))

void gpio_set_bit(unsigned int bit) {
    GPIO_ODR |= (1u << bit);
}
```

注意：用户态 Linux 应用不能直接访问物理寄存器地址。用户态要通过驱动、`/dev/mem` 加 `mmap`，或更推荐通过内核驱动暴露的设备节点访问硬件。

## 十四、`volatile` 不是线程同步工具

`volatile` 只能告诉编译器“每次都要真的读写这个对象”，不能保证原子性，也不能解决多线程竞争。

适合使用 `volatile` 的场景：

- 硬件寄存器。
- 中断或信号处理函数与主循环共享的简单标志。
- 被 DMA 或外设异步修改的内存区域。

不适合：

- 多线程计数器。
- 复杂共享数据结构。
- 需要互斥保护的临界区。

线程同步应该用互斥锁、条件变量、信号量，或者 C11 原子类型。

```c
#include <stdatomic.h>

atomic_int ready = 0;

void set_ready(void) {
    atomic_store(&ready, 1);
}

int is_ready(void) {
    return atomic_load(&ready);
}//原子类型类似于加锁，保护共享变量
```

## 十五、环形缓冲区

串口、日志、音频、网络数据接收中经常使用环形缓冲区，避免频繁移动内存。

```c
#include <stdint.h>
#include <stddef.h>

#define RING_SIZE 128

typedef struct {
    uint8_t buf[RING_SIZE];
    size_t head;
    size_t tail;
} ring_t;

int ring_is_empty(const ring_t *r) {
    return r->head == r->tail;
}

int ring_is_full(const ring_t *r) {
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

如果环形缓冲区在中断、信号或多线程之间共享，需要额外考虑并发保护。

## 十六、状态机写法

嵌入式程序常见任务不是“一次运行结束”，而是长期循环处理状态。状态机比大量 `if else` 更清晰。

```c
#include <stdio.h>

typedef enum {
    DEV_IDLE = 0,
    DEV_INIT,
    DEV_RUNNING,
    DEV_ERROR,
} dev_state_t;

typedef struct {
    dev_state_t state;
    int retry;
} device_t;

void device_step(device_t *dev) {
    switch (dev->state) {
    case DEV_IDLE:
        dev->state = DEV_INIT;
        break;
    case DEV_INIT:
        dev->retry = 0;
        dev->state = DEV_RUNNING;
        break;
    case DEV_RUNNING:
        printf("device running\n");
        break;
    case DEV_ERROR:
        if (dev->retry++ < 3) {
            dev->state = DEV_INIT;
        }
        break;
    default:
        dev->state = DEV_ERROR;
        break;
    }
}//基本属于是结构体加枚举的类型
```

驱动、协议解析、设备管理、联网重连都适合用状态机表达。
