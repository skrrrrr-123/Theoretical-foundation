# C/C++ 指针完全指南

## 目录

1. [什么是指针](#1-什么是指针)
2. [指针的声明与初始化](#2-指针的声明与初始化)
3. [取地址与解引用](#3-取地址与解引用)
4. [指针与数组](#4-指针与数组)
5. [指针与函数](#5-指针与函数)
6. [动态内存分配](#6-动态内存分配)
7. [指针与字符串](#7-指针与字符串)
8. [多级指针（指针的指针）](#8-多级指针指针的指针)
9. [函数指针](#9-函数指针)
10. [结构体指针](#10-结构体指针)
11. [const 与指针](#11-const-与指针)
12. [常见错误与陷阱](#12-常见错误与陷阱)
13. [C++ 智能指针](#13-c-智能指针)

---

## 1. 什么是指针

指针是一个**变量**，它存储的不是普通数据，而是另一个变量的**内存地址**。

```
普通变量:  num = 42        → 存储值
指针变量:  ptr = 0x7ffc... → 存储地址
```

**类比**：把内存想象成一排储物柜，每个柜子有编号（地址）。指针就是一张纸条，上面写着"去第几号柜子找东西"。

---

## 2. 指针的声明与初始化

```c
// 声明语法: 类型 *指针名;
int *p;         // p 是一个指向 int 的指针
double *dp;     // dp 是一个指向 double 的指针
char *cp;       // cp 是一个指向 char 的指针

// 初始化
int num = 10;
int *p = &num;  // p 指向 num 的地址

// 也可以先声明后赋值
int *p2;
p2 = &num;

// C++ 中可以用 nullptr 初始化（推荐）
int *p3 = nullptr;
```

**注意**：`int* p` 和 `int *p` 和 `int * p` 三种写法完全等价，只是风格不同。

```c
// 容易出错的声明
int* p1, p2;    // p1 是指针, p2 只是普通 int!
int *p3, *p4;   // p3 和 p4 都是指针（正确写法）
```

---

## 3. 取地址与解引用

两个核心运算符：

| 运算符 | 名称 | 作用 |
|--------|------|------|
| `&`    | 取地址 | 获取变量的内存地址 |
| `*`    | 解引用 | 通过地址访问该地址存储的值 |

```c
#include <stdio.h>

int main() {
    int num = 42;
    int *ptr = &num;

    printf("num 的值:     %d\n", num);        // 42
    printf("num 的地址:   %p\n", (void*)&num); // 0x7ffd...
    printf("ptr 存储的值: %p\n", (void*)ptr);  // 同上（地址）
    printf("*ptr 的值:    %d\n", *ptr);        // 42（解引用）

    // 通过指针修改原变量
    *ptr = 100;
    printf("修改后 num:   %d\n", num);        // 100

    return 0;
}
```

**内存模型**：

```
地址        变量名     值
0x1000      num        42
0x2000      ptr        0x1000  ← ptr 存的是 num 的地址

*ptr → 去 0x1000 找 → 得到 42
```

---

## 4. 指针与数组

数组名本质上就是指向第一个元素的**常量指针**。

```c
#include <stdio.h>

int main() {
    int arr[] = {10, 20, 30, 40, 50};
    int *ptr = arr;  // 等价于 int *ptr = &arr[0];

    // 以下三种访问方式完全等价
    printf("arr[2] = %d\n", arr[2]);     // 30
    printf("*(arr+2) = %d\n", *(arr+2)); // 30
    printf("ptr[2] = %d\n", ptr[2]);     // 30
    printf("*(ptr+2) = %d\n", *(ptr+2)); // 30

    // 指针算术
    printf("\n遍历数组:\n");
    for (int i = 0; i < 5; i++) {
        printf("ptr+%d: 地址=%p, 值=%d\n", i, (void*)(ptr + i), *(ptr + i));
    }

    // 指针自增
    printf("\n指针自增遍历:\n");
    int *p = arr;
    for (int i = 0; i < 5; i++) {
        printf("%d ", *p);
        p++;  // 指针移动一个 int 的大小（通常4字节）
    }
    // 输出: 10 20 30 40 50

    return 0;
}
```

### 指针算术运算

```c
int arr[] = {10, 20, 30, 40, 50};
int *p = arr;

p + 1   // 指向 arr[1]（地址 + 4 字节，因为 int 是 4 字节）
p + 3   // 指向 arr[3]

p++     // p 向后移动一个元素
p--     // p 向前移动一个元素

// 两个指针相减 = 相差的元素个数
int *start = &arr[0];
int *end = &arr[4];
printf("相差 %ld 个元素\n", end - start);  // 4
```

### 数组指针 vs 指针数组

```c
// 数组指针：指向一个数组的指针
int arr[5] = {1, 2, 3, 4, 5};
int (*arrPtr)[5] = &arr;  // arrPtr 指向一个含5个int的数组

// 指针数组：一个数组，里面存的都是指针
int a = 1, b = 2, c = 3;
int *ptrArr[3] = {&a, &b, &c};  // 3个int指针组成的数组

for (int i = 0; i < 3; i++) {
    printf("%d ", *ptrArr[i]);  // 1 2 3
}
```

---

## 5. 指针与函数

### 5.1 指针作为函数参数（引用传递）

```c
#include <stdio.h>

// 值传递：不会修改原变量
void swap_wrong(int a, int b) {
    int temp = a;
    a = b;
    b = temp;
    // 只修改了局部副本，原变量不变
}

// 指针传递：可以修改原变量
void swap_right(int *a, int *b) {
    int temp = *a;
    *a = *b;
    *b = temp;
}

int main() {
    int x = 10, y = 20;

    swap_wrong(x, y);
    printf("值传递后: x=%d, y=%d\n", x, y);  // x=10, y=20（没变）

    swap_right(&x, &y);
    printf("指针传递后: x=%d, y=%d\n", x, y);  // x=20, y=10（交换了）

    return 0;
}
```

### 5.2 指针作为函数返回值

```c
#include <stdio.h>
#include <stdlib.h>

// 返回两个数中的较大值的地址（危险！返回局部变量地址）
int* bad_max(int a, int b) {
    int result = (a > b) ? a : b;
    return &result;  // 局部变量在函数结束后销毁！
}

// 正确做法：返回动态分配的内存
int* good_max(int a, int b) {
    int *result = malloc(sizeof(int));
    *result = (a > b) ? a : b;
    return result;  // 调用者负责 free
}

int main() {
    int *max = good_max(10, 20);
    printf("较大值: %d\n", *max);  // 20
    free(max);  // 记得释放
    return 0;
}
```

### 5.3 数组作为函数参数

```c
// 数组参数实际上是指针
void print_array(int *arr, int size) {
    for (int i = 0; i < size; i++) {
        printf("%d ", arr[i]);  // arr[i] 等价于 *(arr+i)
    }
    printf("\n");
}

// 也可以写成数组形式（编译器视为等价）
void print_array2(int arr[], int size) {
    for (int i = 0; i < size; i++) {
        printf("%d ", arr[i]);
    }
    printf("\n");
}
```

---

## 6. 动态内存分配

### 6.1 C 语言：malloc / calloc / realloc / free

```c
#include <stdio.h>
#include <stdlib.h>

int main() {
    // malloc: 分配未初始化的内存
    int *arr1 = (int*)malloc(5 * sizeof(int));
    // arr1 中的值是未定义的垃圾值

    // calloc: 分配并初始化为 0
    int *arr2 = (int*)calloc(5, sizeof(int));
    // arr2 中所有值都是 0

    // 使用动态数组
    for (int i = 0; i < 5; i++) {
        arr2[i] = i * 10;
    }

    // realloc: 调整已分配内存的大小
    arr2 = (int*)realloc(arr2, 10 * sizeof(int));
    // 现在 arr2 可以存 10 个 int
    for (int i = 5; i < 10; i++) {
        arr2[i] = i * 10;
    }

    // 打印
    for (int i = 0; i < 10; i++) {
        printf("%d ", arr2[i]);
    }
    printf("\n");

    // free: 释放内存
    free(arr1);
    free(arr2);

    // 释放后将指针置为 NULL，防止野指针
    arr1 = NULL;
    arr2 = NULL;

    return 0;
}
```

### 6.2 C++：new / delete

```cpp
#include <iostream>
using namespace std;

int main() {
    // 分配单个变量
    int *p = new int(42);  // 分配并初始化为 42
    cout << *p << endl;    // 42
    delete p;

    // 分配数组
    int *arr = new int[5]{10, 20, 30, 40, 50};
    for (int i = 0; i < 5; i++) {
        cout << arr[i] << " ";
    }
    cout << endl;
    delete[] arr;  // 注意：数组用 delete[]

    return 0;
}
```

### 内存分配失败处理

```c
int *ptr = malloc(1000000 * sizeof(int));
if (ptr == NULL) {
    printf("内存分配失败！\n");
    return 1;
}
```

---

## 7. 指针与字符串

```c
#include <stdio.h>
#include <string.h>

int main() {
    // 字符数组（可修改）
    char str1[] = "Hello";
    str1[0] = 'h';  // OK

    // 字符串指针（指向常量区，不可修改）
    const char *str2 = "Hello";
    // str2[0] = 'h';  // 运行时错误！

    // 字符数组 vs 字符指针的区别
    printf("str1 地址: %p\n", (void*)str1);  // 栈上
    printf("str2 地址: %p\n", (void*)str2);  // 常量区

    // 指针遍历字符串
    const char *p = "World";
    while (*p != '\0') {
        printf("%c", *p);
        p++;
    }
    printf("\n");  // World

    return 0;
}
```

### 字符串数组

```c
// 指针数组存储多个字符串
const char *fruits[] = {
    "Apple",
    "Banana",
    "Cherry",
    "Date"
};

int count = sizeof(fruits) / sizeof(fruits[0]);
for (int i = 0; i < count; i++) {
    printf("%s\n", fruits[i]);
}
```

---

## 8. 多级指针（指针的指针）

```c
#include <stdio.h>

int main() {
    int num = 42;
    int *ptr = &num;      // 一级指针
    int **pptr = &ptr;    // 二级指针（指向指针的指针）
    int ***ppptr = &pptr; // 三级指针

    printf("num 的值:      %d\n", num);       // 42
    printf("*ptr 的值:     %d\n", *ptr);      // 42
    printf("**pptr 的值:   %d\n", **pptr);    // 42
    printf("***ppptr 的值: %d\n", ***ppptr);  // 42

    // 通过二级指针修改值
    **pptr = 100;
    printf("修改后 num:    %d\n", num);  // 100

    return 0;
}
```

**内存模型**：

```
ppptr → pptr → ptr → num
 0x3000  0x2000  0x1000  0x0500
          ↓       ↓       ↓
         0x1000  0x0500    42

***ppptr = *(*(*ppptr)) = *(*(0x2000)) = *(0x0500) = 42
```

### 二级指针的实际应用：修改指针本身

```c
#include <stdio.h>
#include <stdlib.h>

// 如果只是 int *p，函数内修改 p 不影响外面
void allocate_wrong(int *p) {
    p = (int*)malloc(sizeof(int));  // 只修改了局部副本
    *p = 42;
}

// 用二级指针才能修改指针本身
void allocate_right(int **p) {
    *p = (int*)malloc(sizeof(int));
    **p = 42;
}

int main() {
    int *p = NULL;

    allocate_wrong(p);
    printf("wrong: %p\n", (void*)p);  // 仍然为 NULL

    allocate_right(&p);
    printf("right: %d\n", *p);  // 42
    free(p);

    return 0;
}
```

---

## 9. 函数指针

函数也有地址，可以用指针存储和调用。

```c
#include <stdio.h>

int add(int a, int b) { return a + b; }
int sub(int a, int b) { return a - b; }
int mul(int a, int b) { return a * b; }

int main() {
    // 声明函数指针: 返回类型 (*指针名)(参数类型)
    int (*operation)(int, int);

    operation = add;
    printf("add: %d\n", operation(3, 4));  // 7

    operation = sub;
    printf("sub: %d\n", operation(3, 4));  // -1

    operation = mul;
    printf("mul: %d\n", operation(3, 4));  // 12

    return 0;
}
```

### 函数指针数组

```c
#include <stdio.h>

int add(int a, int b) { return a + b; }
int sub(int a, int b) { return a - b; }
int mul(int a, int b) { return a * b; }

int main() {
    // 函数指针数组
    int (*ops[])(int, int) = {add, sub, mul};
    const char *names[] = {"add", "sub", "mul"};

    for (int i = 0; i < 3; i++) {
        printf("%s(5, 3) = %d\n", names[i], ops[i](5, 3));
    }
    // add(5, 3) = 8
    // sub(5, 3) = 2
    // mul(5, 3) = 15

    return 0;
}
```

### 回调函数

```c
#include <stdio.h>

// 回调函数类型
typedef int (*CompareFunc)(int, int);

int ascending(int a, int b)  { return a - b; }
int descending(int a, int b) { return b - a; }

void bubble_sort(int arr[], int size, CompareFunc cmp) {
    for (int i = 0; i < size - 1; i++) {
        for (int j = 0; j < size - 1 - i; j++) {
            if (cmp(arr[j], arr[j + 1]) > 0) {
                int temp = arr[j];
                arr[j] = arr[j + 1];
                arr[j + 1] = temp;
            }
        }
    }
}

void print_arr(int arr[], int size) {
    for (int i = 0; i < size; i++) printf("%d ", arr[i]);
    printf("\n");
}

int main() {
    int arr[] = {5, 2, 8, 1, 9, 3};
    int size = 6;

    bubble_sort(arr, size, ascending);
    printf("升序: "); print_arr(arr, size);  // 1 2 3 5 8 9

    bubble_sort(arr, size, descending);
    printf("降序: "); print_arr(arr, size);  // 9 8 5 3 2 1

    return 0;
}
```

---

## 10. 结构体指针

```c
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef struct {
    char name[50];
    int age;
    float score;
} Student;

int main() {
    Student s1 = {"Alice", 20, 95.5};
    Student *ptr = &s1;

    // 访问成员的两种方式
    // 方式1: (*ptr).成员
    printf("姓名: %s\n", (*ptr).name);

    // 方式2: ptr->成员（推荐，更常用）
    printf("姓名: %s\n", ptr->name);
    printf("年龄: %d\n", ptr->age);
    printf("分数: %.1f\n", ptr->score);

    // 通过指针修改
    ptr->age = 21;
    ptr->score = 98.0;

    // 动态分配结构体
    Student *s2 = (Student*)malloc(sizeof(Student));
    strcpy(s2->name, "Bob"); //不能直接赋值
    s2->age = 22;
    s2->score = 88.5;

    printf("\n%s, %d岁, %.1f分\n", s2->name, s2->age, s2->score);
    free(s2);

    return 0;
}
```

### 结构体中的指针

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *name;  // 指针成员
    int age;
} Person;

int main() {
    Person p;

    // 需要为 name 分配内存
    p.name = (char*)malloc(50 * sizeof(char));
    strcpy(p.name, "Charlie");
    p.age = 25;

    printf("%s, %d岁\n", p.name, p.age);

    free(p.name);  // 记得释放
    return 0;
}
```

### 链表（结构体指针的经典应用）

```c
#include <stdio.h>
#include <stdlib.h>

typedef struct Node {
    int data;
    struct Node *next;  // 指向下一个节点
} Node;

// 创建新节点
Node* create_node(int data) {
    Node *new_node = (Node*)malloc(sizeof(Node));
    new_node->data = data;
    new_node->next = NULL;
    return new_node;
}

// 在链表末尾添加节点
void append(Node **head, int data) {
    Node *new_node = create_node(data);
    if (*head == NULL) {
        *head = new_node;
        return;
    }
    Node *current = *head;
    while (current->next != NULL) {
        current = current->next;//一步步往后面找，到达最后一个位置，指向新添加的这个数据，即末尾插入
    }
    current->next = new_node;
}

// 打印链表
void print_list(Node *head) {
    Node *current = head;
    while (current != NULL) {
        printf("%d -> ", current->data);
        current = current->next;
    }
    printf("NULL\n");
}

// 释放链表
void free_list(Node *head) {
    Node *current = head;
    while (current != NULL) {
        Node *temp = current;
        current = current->next;
        free(temp);
    }
}

int main() {
    Node *list = NULL;

    append(&list, 10);
    append(&list, 20);
    append(&list, 30);
    append(&list, 40);

    print_list(list);  // 10 -> 20 -> 30 -> 40 -> NULL

    free_list(list);
    return 0;
}
```

---

## 11. const 与指针

```c
int num = 42;
int other = 100;

// 1. 指向常量的指针（不能通过指针修改值，但指针本身可以改）
const int *p1 = &num;
// *p1 = 10;    // 编译错误！不能修改值
p1 = &other;    // OK，可以改指向

// 2. 常量指针（指针本身不能改，但可以修改值）
int *const p2 = &num;
*p2 = 10;       // OK，可以修改值
// p2 = &other; // 编译错误！不能改指向

// 3. 指向常量的常量指针（都不能改）
const int *const p3 = &num;
// *p3 = 10;    // 编译错误！
// p3 = &other; // 编译错误！
```

**记忆技巧**：`const` 修饰的是它**左边**的东西。如果左边没有东西，就修饰右边。

```
const int *p   → const 修饰 int → *p 是常量 → 不能改值
int *const p   → const 修饰 p   → p 是常量 → 不能改指向
const int *const p → 两个 const → 都不能改
```

### C++ 中的引用 vs 指针

```cpp
#include <iostream>
using namespace std;

void by_pointer(int *p) {
    *p = 100;
}

void by_reference(int &r) {
    r = 200;
}

int main() {
    int num = 42;

    by_pointer(&num);
    cout << num << endl;  // 100

    by_reference(num);
    cout << num << endl;  // 200

    // 引用是别名，必须初始化，不能为 null，不能重新绑定
    int &ref = num;
    ref = 300;
    cout << num << endl;  // 300

    return 0;
}
```

---

## 12. 常见错误与陷阱

### 12.1 野指针（悬挂指针）

```c
int *p = (int*)malloc(sizeof(int));
free(p);
// p 现在是野指针！它仍然指向已释放的内存
*p = 42;  // 未定义行为！

// 正确做法：释放后置 NULL
free(p);
p = NULL;
// 之后再访问 *p 会立即崩溃（段错误），而不是悄悄出错
```

### 12.2 内存泄漏

```c
void leak() {
    int *p = (int*)malloc(100 * sizeof(int));
    // 忘记 free(p) 就返回了！
    // 这 400 字节再也无法访问，直到程序结束
}

void no_leak() {
    int *p = (int*)malloc(100 * sizeof(int));
    // ... 使用 p ...
    free(p);  // 释放内存
}
```

### 12.3 数组越界

```c
int arr[5] = {1, 2, 3, 4, 5};
int *p = arr;

// 越界访问——未定义行为！
printf("%d\n", p[10]);  // 可能读到垃圾值，可能崩溃
```

### 12.4 返回局部变量地址

```c
int* bad_function() {
    int local = 42;
    return &local;  // 危险！local 在函数返回后就销毁了，局部变量会销毁，所以要使用动态分配的内存，调用者来销毁
}

int main() {
    int *p = bad_function();
    printf("%d\n", *p);  // 未定义行为！可能是 42，可能是垃圾值
    return 0;
}
```

### 12.5 指针类型不匹配

```c
int num = 0x12345678;
char *cp = (char*)&num;

// 在小端机器上：
printf("%02x\n", (unsigned char)cp[0]);  // 78（最低字节）
printf("%02x\n", (unsigned char)cp[1]);  // 56
printf("%02x\n", (unsigned char)cp[2]);  // 34
printf("%02x\n", (unsigned char)cp[3]);  // 12（最高字节）
```

---

## 13. C++ 智能指针

C++11 引入了智能指针，自动管理内存，避免内存泄漏。

### 13.1 unique_ptr（独占所有权）

```cpp
#include <iostream>
#include <memory>
using namespace std;

int main() {
    // 创建
    unique_ptr<int> p1 = make_unique<int>(42);
    cout << *p1 << endl;  // 42

    // 不能复制，只能移动
    // unique_ptr<int> p2 = p1;  // 编译错误！
    unique_ptr<int> p2 = move(p1);  // OK，p1 变为 nullptr

    cout << (p1 == nullptr ? "p1 为空" : "p1 非空") << endl;  // p1 为空
    cout << *p2 << endl;  // 42

    // 自动释放内存（不需要手动 delete）
    return 0;
}//一句话，只能移动不能复制，移动后原对象所有权转移给现对象
```

### 13.2 shared_ptr（共享所有权）

```cpp
#include <iostream>
#include <memory>
using namespace std;

int main() {
    shared_ptr<int> p1 = make_shared<int>(42);
    cout << "引用计数: " << p1.use_count() << endl;  // 1

    {
        shared_ptr<int> p2 = p1;  // 共享所有权
        cout << "引用计数: " << p1.use_count() << endl;  // 2

        shared_ptr<int> p3 = p1;
        cout << "引用计数: " << p1.use_count() << endl;  // 3
    }
    // p2 和 p3 离开作用域，引用计数减少

    cout << "引用计数: " << p1.use_count() << endl;  // 1
    cout << *p1 << endl;  // 42

    // 当最后一个 shared_ptr 销毁时，自动释放内存
    return 0;
}
```

### 13.3 weak_ptr（弱引用，不增加引用计数）

```cpp
#include <iostream>
#include <memory>
using namespace std;

struct B;

struct A {
    shared_ptr<B> b_ptr;
    ~A() { cout << "A 销毁" << endl; }
};

struct B {
    weak_ptr<A> a_ptr;  // 用 weak_ptr 打破循环引用
    ~B() { cout << "B 销毁" << endl; }
};

int main() {
    auto a = make_shared<A>();
    auto b = make_shared<B>();

    a->b_ptr = b;
    b->a_ptr = a;

    // 如果 B 中也用 shared_ptr<A>，就会循环引用，内存泄漏
    // 用 weak_ptr 可以打破循环

    cout << "引用计数 a: " << a.use_count() << endl;  // 1
    cout << "引用计数 b: " << b.use_count() << endl;  // 2（a->b_ptr + b）

    return 0;
    // 输出: A 销毁, B 销毁（都能正常销毁）
}
```

---

## 总结表

| 概念 | 语法 | 用途 |
|------|------|------|
| 声明指针 | `int *p;` | 声明一个指向 int 的指针 |
| 取地址 | `p = &num;` | 获取 num 的地址 |
| 解引用 | `*p` | 访问指针指向的值 |
| 数组指针 | `int (*p)[N]` | 指向数组的指针 |
| 指针数组 | `int *arr[N]` | 存放指针的数组 |
| 函数指针 | `int (*f)(int, int)` | 指向函数的指针 |
| 二级指针 | `int **pp` | 指向指针的指针 |
| 常量指针 | `int *const p` | 指针本身不可变 |
| 指向常量 | `const int *p` | 不能通过指针改值 |
| 唯一指针 | `unique_ptr<T>` | C++ 独占所有权 |
| 共享指针 | `shared_ptr<T>` | C++ 共享所有权 |
| 弱引用 | `weak_ptr<T>` | C++ 不增加引用计数 |

---

## 练习题

1. 写一个函数，用指针交换两个整数。
2. 写一个函数，用指针反转一个数组。
3. 实现一个简单的动态数组（类似 C++ 的 vector）。
4. 用函数指针实现一个简单的计算器。
5. 用链表实现一个栈（push / pop）。
