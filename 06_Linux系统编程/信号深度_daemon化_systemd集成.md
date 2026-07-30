# 信号处理深度、daemon 化与 systemd 集成

> **本文定位**：承接 `06_Linux系统编程/linux-text/12_supervisor/supervisor.c`（sigaction 基础、`volatile sig_atomic_t` 标志位、SIGINT/SIGTERM 优雅退出、单子进程 fork/exec/waitpid 监管循环）与 `06_Linux系统编程/linux-text/03_process/process.c`（fork/exec/wait/pipe 基础）。这两份笔记已经建立了"信号处理函数里只设标志、主循环里检查"的正确直觉，但没有回答三个更深的问题：**为什么**只能设标志（async-signal-safe 的底层机理）、标志位方案在什么场景下**会丢事件**（信号与阻塞系统调用之间的竞态窗口）、以及生产环境里进程如何**作为服务长期运行**（daemon 化、日志、systemd 托管）。本文只讲这些没讲过的部分，并直接给出修复 `12_supervisor` 已知缺陷的完整代码。

---

## 目录

1. [async-signal-safe 深入：handler 里到底能干什么](#1)
2. [SIGCHLD 异步回收：信号不排队与 waitpid 循环](#2)
3. [多线程与信号：pthread_sigmask + 专职信号线程](#3)
4. [实时信号 vs 标准信号](#4)
5. [supervisor 2.0：修复仓库版本的四个缺陷](#5)
6. [daemon 化完整实现：双 fork 的每一步为什么](#6)
7. [syslog 编程接口](#7)
8. [systemd 集成：unit 文件、journalctl 与 sd_notify](#8)
9. [应用日志设计：级别、轮转与异步化](#9)
10. [面试高频问答](#10)
11. [自测题](#11)
12. [自测题参考答案](#12)

---

<a id="1"></a>
## 1. async-signal-safe 深入：handler 里到底能干什么

### 1.1 信号处理函数运行在什么上下文里（面试高频）

先建立准确的心智模型。信号处理函数**不是**内核态代码，也不是另一个线程，它是内核"劫持"当前线程执行流的产物：

1. 内核在返回用户态的时机（系统调用返回、时钟中断返回等）检查线程的 pending 信号集；
2. 若有未阻塞的 pending 信号且注册了 handler，内核在**该线程自己的用户栈**上压入一个"信号帧"（保存被打断点的全部寄存器、信号掩码，栈顶伪造返回地址指向 `sigreturn` 蹦床）；
3. 修改用户态 PC 指向 handler，返回用户态 —— handler 开始执行；
4. handler 返回时落入蹦床，触发 `rt_sigreturn` 系统调用，内核从信号帧恢复寄存器与掩码，被打断的代码从**任意一条指令中间**继续。

关键推论：**handler 与被打断的代码在同一个线程里，共享同一份全局状态，但被打断的代码可能停在任何一条指令上**——包括某个函数持有内部锁、数据结构改到一半的时刻。这就是一切限制的根源。

### 1.2 重入锁场景推演：为什么不能 malloc / printf

**malloc 的死锁推演**（这是必死场景，面试时能画出这个时序就赢了）：

```
主流程                                    信号处理函数
──────────────────────────────────────────────────────────
p = malloc(100);
  ├─ 拿到 ptmalloc arena 互斥锁 ✔
  ├─ 正在摘链: bin 空闲链表指针
  │  改到一半（半更新状态）
  │        ←←← 此刻 SIGTERM 送达，内核在同一线程栈上压入信号帧
  │                                       q = malloc(50);
  │                                         ├─ 试图拿同一把 arena 锁
  │                                         ├─ 锁的持有者是"被打断的自己"
  │                                         │  但 pthread_mutex 默认不可重入
  │                                         └─ 永远阻塞 ✘
  │  （handler 不返回，主流程永远
  │   没机会恢复执行、释放锁）
  └─ 死锁：单线程程序把自己锁死
```

注意这个死锁**单线程程序就能触发**——不需要多线程。持锁者和等锁者是同一个线程的两段执行流，而互斥锁无法区分"同一线程的重入"。

**printf 的缓冲区破坏推演**：glibc 的 `FILE` 锁对同线程是可重入的（`flockfile` 用的是递归锁），所以 handler 里 `printf` 不一定死锁，但问题更隐蔽：

```
主流程: printf("temperature=%.2f\n", t);
  ├─ 已重入 stdout 缓冲区管理代码
  ├─ _IO_write_ptr 已前移，数据还没拷完（内部指针与计数不一致）
  │        ←←← 信号送达
  │             handler: printf("caught signal\n");
  │               └─ 基于"不一致的中间状态"继续写缓冲区
  │                  → 输出错乱 / 缓冲区越界 / 若触发 fflush+
  │                    缓冲区 realloc 则可能堆损坏崩溃
```

在 musl 等其它 libc 上，FILE 锁不可重入，handler 里 printf 就直接死锁。**结论：`printf` 属于"看运气"的未定义行为，`malloc` 属于"必死"的死锁**，两者都被 POSIX 明确列为非 async-signal-safe。

### 1.3 async-signal-safe 函数表（必背核心子集）

POSIX（`man 7 signal-safety`）规定了 handler 中可安全调用的函数白名单。核心记忆方法：**直通系统调用、不碰用户态全局锁/全局缓冲的函数才安全**。

| 类别 | 安全（可在 handler 中调用） | 不安全（禁止） |
|---|---|---|
| 输出 | `write` | `printf` / `fprintf` / `puts`（stdio 缓冲+锁） |
| 内存 | ——（栈上局部变量随便用） | `malloc` / `free` / `realloc`（arena 锁） |
| 进程 | `_exit`、`kill`、`waitpid`、`fork`(见注)、`execve` | `exit`（会跑 atexit 链、刷 stdio） |
| 信号 | `sigaction`、`sigprocmask`、`raise`、`sigqueue` | `pthread_mutex_lock` 等所有 pthread 同步原语 |
| 文件 | `open`、`close`、`read`、`dup2`、`unlink`、`fsync` | `fopen` / `fclose`（内部 malloc） |
| 时间 | `time`、`clock_gettime`、`alarm`、`nanosleep` | `localtime` / `strftime`（内部静态缓冲/锁） |
| 其它 | `send` / `recv`、`pipe`、`mkdir`、`abort` | `syslog`（内部有锁和缓冲）、`dlopen` |

> 注：`fork` 在 POSIX 2008 之前是安全的，之后因为要跑 `pthread_atfork` 回调被移出列表；handler 里如需创建进程，实践中用 `fork`+`execve` 立即替换镜像通常没事，但严格代码应避免。

**handler 的另一条铁律：保存并恢复 errno**。handler 里调用的 `write`/`waitpid` 会改写 errno，而被打断的主流程可能正准备检查 errno：

```c
static void handler(int sig)
{
    int saved_errno = errno;      /* 进门先存 */
    /* ... write / waitpid ... */
    errno = saved_errno;          /* 出门恢复 */
}
```

### 1.4 标志位方案的竞态窗口（supervisor.c 的隐藏 bug）

仓库 `supervisor.c` 采用"handler 设 `stop_requested`，`waitpid` 被 EINTR 打断后检查标志"的方案。它有一个经典竞态：

```c
while (!stop_requested) {          /* ① 检查标志: 0, 决定继续 */
        /* ←←← SIGTERM 恰好在此刻送达, handler 把标志置 1, handler 返回 */
    pid_t r = waitpid(child, &status, 0);   /* ② 进入阻塞, 信号已经消费掉了,
                                                不会再有 EINTR 把它唤醒 */
}
```

在 ① 和 ② 之间的窗口里到达的信号**只改了标志，却无法打断随后的阻塞调用**——supervisor 会一直睡到子进程自己退出，SIGTERM 转发被无限延迟。这个"检查标志→进入阻塞"的窗口无法用纯标志位方案关闭，必须让"信号到达"本身变成一个**可被 I/O 多路复用等待的事件**。两种标准解法：

### 1.5 解法一：self-pipe trick（可移植）

思路：handler 里只做一件 async-signal-safe 的事——往一根非阻塞管道写 1 字节；主循环把管道读端放进 `epoll`/`poll`，信号就变成了普通的可读事件，永不丢失（管道有内核缓冲兜底）。

```c
/* self_pipe.c —— self-pipe trick 骨架
 * 编译: gcc -Wall -Wextra -O2 self_pipe.c -o self_pipe
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <unistd.h>

static int sig_pipe[2];              /* [0]=读端(主循环), [1]=写端(handler) */

static void notify_handler(int sig)
{
    int saved = errno;
    unsigned char byte = (unsigned char)sig;   /* 顺带把信号编号带出去 */
    /* 写端是 O_NONBLOCK: 管道满(说明主循环已积压了大量通知)就丢弃,
     * 因为"有事发生"这个语义已经在管道里了, 不需要精确计数 */
    if (write(sig_pipe[1], &byte, 1) == -1 && errno != EAGAIN) {
        /* 无法处理, 忽略 —— handler 里不能做更多事 */
    }
    errno = saved;
}

int main(void)
{
    /* pipe2 一步到位设置 O_NONBLOCK|O_CLOEXEC, 避免 fcntl 之间的窗口 */
    if (pipe2(sig_pipe, O_NONBLOCK | O_CLOEXEC) == -1) {
        perror("pipe2");
        return EXIT_FAILURE;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = notify_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;        /* 其余系统调用自动重启, 靠管道事件唤醒 epoll */
    sigaction(SIGINT,  &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGCHLD, &sa, NULL);

    int ep = epoll_create1(EPOLL_CLOEXEC);
    struct epoll_event ev = { .events = EPOLLIN, .data.fd = sig_pipe[0] };
    epoll_ctl(ep, EPOLL_CTL_ADD, sig_pipe[0], &ev);
    /* ... 业务 fd 也加进同一个 epoll ... */

    for (;;) {
        struct epoll_event events[8];
        int n = epoll_wait(ep, events, 8, -1);
        if (n == -1) {
            if (errno == EINTR) continue;     /* 信号打断, 重来即可 */
            perror("epoll_wait");
            break;
        }
        for (int i = 0; i < n; i++) {
            if (events[i].data.fd == sig_pipe[0]) {
                unsigned char buf[64];
                ssize_t r;
                /* 把积压的通知一次读干净(边沿语义) */
                while ((r = read(sig_pipe[0], buf, sizeof(buf))) > 0) {
                    for (ssize_t k = 0; k < r; k++) {
                        printf("收到信号 %d, 开始优雅退出\n", buf[k]);
                    }
                }
                goto out;
            }
            /* ... 处理业务 fd ... */
        }
    }
out:
    return EXIT_SUCCESS;
}
```

### 1.6 解法二：signalfd（Linux 专属，更直接）

Linux 提供 `signalfd`：先**阻塞**信号（不让默认处理/handler 抢走），再创建一个文件描述符，信号送达时该 fd 可读，`read` 出来的是携带完整信息的 `struct signalfd_siginfo`。

```c
/* sfd_demo.c —— signalfd + epoll
 * 编译: gcc -Wall -Wextra -O2 sfd_demo.c -o sfd_demo
 */
#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <sys/signalfd.h>
#include <unistd.h>

int main(void)
{
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGCHLD);

    /* 关键: 必须先阻塞, 否则信号仍会走默认处理(比如 SIGINT 直接杀进程),
     * 根本轮不到 signalfd */
    if (sigprocmask(SIG_BLOCK, &mask, NULL) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    int sfd = signalfd(-1, &mask, SFD_NONBLOCK | SFD_CLOEXEC);
    if (sfd == -1) {
        perror("signalfd");
        return EXIT_FAILURE;
    }

    int ep = epoll_create1(EPOLL_CLOEXEC);
    struct epoll_event ev = { .events = EPOLLIN, .data.fd = sfd };
    epoll_ctl(ep, EPOLL_CTL_ADD, sfd, &ev);

    for (;;) {
        struct epoll_event events[8];
        int n = epoll_wait(ep, events, 8, -1);
        for (int i = 0; i < n; i++) {
            if (events[i].data.fd != sfd) continue;   /* 业务 fd 略 */

            struct signalfd_siginfo si;
            while (read(sfd, &si, sizeof(si)) == sizeof(si)) {
                /* 完全在普通上下文里处理信号: printf/malloc 随便用! */
                printf("信号 %u 来自 PID %u\n", si.ssi_signo, si.ssi_pid);
                if (si.ssi_signo == SIGTERM || si.ssi_signo == SIGINT)
                    return EXIT_SUCCESS;
            }
        }
    }
}
```

### 1.7 三种方案对比

| 维度 | 标志位 + EINTR | self-pipe trick | signalfd |
|---|---|---|---|
| 可移植性 | POSIX 通用 | POSIX 通用 | 仅 Linux |
| 竞态窗口 | **有**（检查→阻塞之间丢事件） | 无（管道缓冲兜底） | 无（内核 pending 队列） |
| 信号信息 | 只有编号（还得自己记） | 手动塞进管道（1 字节） | 完整 `signalfd_siginfo`（发送者 PID/UID、附带数据） |
| 与 epoll 集成 | 差（要小心 SA_RESTART） | 好 | 最好（就是个 fd） |
| handler 代码 | 需要（设标志） | 需要（write 1 字节） | **完全不需要 handler** |
| 标准信号合并问题 | 存在 | 写管道次数≈到达次数（但仍可能满） | 同类标准信号仍会合并（内核 pending 位图特性） |

> 补充：`pselect`/`ppoll`/`epoll_pwait` 是第三条路——把"解除信号阻塞"和"进入等待"做成一个原子操作，也能关闭竞态窗口。适合不想引入额外 fd 的小程序。

### 1.8 常见坑与排错表

| 坑 | 现象 | 原因与修复 |
|---|---|---|
| handler 里 `printf` 调试 | 偶发输出错乱/死锁，难复现 | stdio 锁与缓冲非 async-signal-safe；改用 `write(STDERR_FILENO, ...)` |
| handler 忘存 errno | 主流程随机报错（如 read 明明成功却见 EINTR） | handler 进出保存/恢复 errno |
| signalfd 前忘了 sigprocmask | 信号仍触发默认行为，进程直接被杀 | 必须先 `SIG_BLOCK` 再建 signalfd；fork+exec 前记得给子进程恢复掩码 |
| self-pipe 写端阻塞 | 信号风暴时 handler 卡死在 write | 管道两端都设 `O_NONBLOCK`，满了直接丢 |
| `SA_RESTART` 误用 | 设了标志但 `read`/`accept` 永不返回 | 想靠 EINTR 唤醒就别设 SA_RESTART；用 self-pipe/signalfd 后可放心设 |

---

<a id="2"></a>
## 2. SIGCHLD 异步回收：信号不排队与 waitpid 循环

### 2.1 标准信号"不排队"的本质（面试高频）

内核为每个进程/线程维护的 pending 标准信号是**位图**，不是队列。同一个信号在被递送前无论到达多少次，位图里都只有一位被置起——**N 次合并成 1 次**。

推演一个必然丢事件的场景：supervisor 管着 3 个子进程，它们几乎同时崩溃：

```
t0: 子进程 A 退出 → 内核置 SIGCHLD pending 位
t1: 子进程 B 退出 → 位已经是 1, 无事发生（"丢了"）
t2: 子进程 C 退出 → 同上
t3: 内核递送 SIGCHLD, handler 只被调用一次
```

如果 handler 里只 `waitpid` 一次，B 和 C 就成了僵尸。**所以 SIGCHLD handler 的标准写法必须循环收割，直到 waitpid 说"没有了"**：

### 2.2 标准写法

```c
/* sigchld_reap.c —— SIGCHLD 异步回收标准范式
 * 编译: gcc -Wall -Wextra -O2 sigchld_reap.c -o sigchld_reap
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void sigchld_handler(int sig)
{
    (void)sig;
    int saved_errno = errno;         /* 铁律 1: 保存 errno */
    int status;
    pid_t pid;

    /* 铁律 2: 循环收割。
     * -1        : 等任意子进程
     * WNOHANG   : 没有已退出的子进程就立刻返回 0, 绝不阻塞
     * 返回 >0   : 收割到一个, 继续循环(可能有合并的信号)
     * 返回 0    : 还有子进程活着, 但没人退出 → 收完了
     * 返回 -1 且 errno==ECHILD: 一个子进程都没有了 → 收完了
     */
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        /* handler 里不能 printf; 真实项目在这里把 (pid,status)
         * 写进无锁队列/self-pipe, 交给主循环处理 */
        char msg[] = "reaped one child\n";
        write(STDOUT_FILENO, msg, sizeof(msg) - 1);
    }
    errno = saved_errno;             /* 铁律 3: 恢复 errno */
}

int main(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    /* SA_RESTART:   避免慢速系统调用被 SIGCHLD 频繁打断
     * SA_NOCLDSTOP: 子进程被 SIGSTOP 暂停时不要来烦我, 只关心退出 */
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    if (sigaction(SIGCHLD, &sa, NULL) == -1) {
        perror("sigaction");
        return EXIT_FAILURE;
    }

    /* 制造 5 个几乎同时退出的子进程, 验证"信号合并也不漏收" */
    for (int i = 0; i < 5; i++) {
        pid_t pid = fork();
        if (pid == 0) {
            usleep(10000);           /* 10ms 后集体退出 */
            _exit(0);
        }
    }

    sleep(2);
    /* 验证: ps 里应该看不到任何 <defunct> 僵尸 */
    return EXIT_SUCCESS;
}
```

### 2.3 两个特殊姿势

**不关心退出状态，只想不留僵尸**：

```c
struct sigaction sa = { .sa_handler = SIG_IGN };
sigaction(SIGCHLD, &sa, NULL);
/* POSIX 语义: 显式把 SIGCHLD 设为 SIG_IGN 后, 子进程退出直接蒸发,
 * 不产生僵尸。代价: wait 家族会返回 ECHILD, 拿不到任何退出状态。 */
```

等价的 flag 写法是 `sa_flags |= SA_NOCLDWAIT`（配合任意 handler）。**监管器不能用这招**——它必须知道子进程怎么死的才能决定是否重启。

**与 epoll 事件循环整合**：现代写法是 `pidfd_open(pid, 0)` 拿到 pidfd 放进 epoll（子进程退出时 fd 可读，再 `waitid(P_PIDFD, ...)` 收割），彻底告别 SIGCHLD。嵌入式旧内核（<5.3）则用第 1 章的 signalfd 收 SIGCHLD。

### 2.4 常见坑与排错表

| 坑 | 现象 | 原因与修复 |
|---|---|---|
| handler 只 waitpid 一次 | 高并发退出时残留僵尸 | 标准信号合并；必须 `while(waitpid(-1,..,WNOHANG)>0)` |
| 用 `wait()` 或不带 WNOHANG | handler 卡死阻塞整个进程 | 没有可收子进程时 wait 会阻塞；必须 WNOHANG |
| handler 与主循环都在 waitpid | 其中一方收到 ECHILD/收错状态 | 收割点只能有一个；要么全在 handler，要么屏蔽后统一在主循环 |
| SIG_IGN 后又想拿退出码 | waitpid 返回 -1 ECHILD | SIG_IGN=自动蒸发，二者互斥，重新装 handler 也救不回已蒸发的 |
| 忘了 SA_NOCLDSTOP | 子进程被 Ctrl+Z/调试器暂停也触发 handler | 加 SA_NOCLDSTOP，或在 handler 里用 WUNTRACED 语义区分 |

---

<a id="3"></a>
## 3. 多线程与信号：pthread_sigmask + 专职信号线程

### 3.1 多线程下信号模型的三条规则（面试高频）

1. **disposition（处理方式）是进程级的**：任何线程调 `sigaction` 改的是全进程共用的一张表——不存在"每个线程一个 handler"。
2. **mask（阻塞掩码）是线程级的**：每个线程有自己的掩码，用 `pthread_sigmask` 改（多线程程序里 `sigprocmask` 行为未定义）。新线程**继承创建者当时的掩码**。
3. **递送目标**：`kill` 发出的进程级信号，由内核**任选一个未阻塞该信号的线程**递送（实践上常是主线程，但不保证）；`pthread_kill`/硬件异常（SIGSEGV）则定向到特定线程。

推论：多线程程序若放任 handler 存在，handler 会在**不可预测的某个线程**里跑，还会把该线程打断在任意持锁点上——第 1 章的所有噩梦乘以线程数。

### 3.2 标准架构：全体屏蔽 + 专职线程 sigwait

正确姿势只有一种：**主线程在创建任何线程之前屏蔽所有关心的信号**（这样所有后续线程都继承屏蔽），然后专门开一个信号线程用 `sigwait` **同步地**领取信号。

为什么这是对的：
- `sigwait` 是普通的阻塞函数调用，返回后处于**完全正常的线程上下文**——printf、malloc、加锁、条件变量，全部随便用，async-signal-safe 限制整个消失；
- 信号永远只在这一个确定的地方被消费，逻辑集中、时序确定；
- 其它工作线程因为屏蔽了信号，绝不会被打断在临界区里。

```c
/* mt_signal.c —— 多线程程序信号处理标准架构
 * 编译: gcc -Wall -Wextra -O2 -pthread mt_signal.c -o mt_signal
 * 测试: 运行后另开终端 kill -HUP <pid> (触发重载), kill -TERM <pid> (退出)
 */
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static sigset_t         g_sigmask;              /* 全程序统一关心的信号集 */
static atomic_int       g_running = 1;          /* 工作线程的运行开关 */
static atomic_int       g_reload  = 0;          /* 配置重载请求 */

/* 工作线程: 完全感知不到信号的存在, 只看原子变量 */
static void *worker_thread(void *arg)
{
    long id = (long)arg;
    while (atomic_load(&g_running)) {
        if (atomic_exchange(&g_reload, 0)) {
            printf("[worker %ld] 重新加载配置\n", id);
        }
        /* ... 正常业务: 采样/计算/写日志, 随便加锁 ... */
        usleep(200 * 1000);
    }
    printf("[worker %ld] 退出\n", id);
    return NULL;
}

/* 专职信号线程: 同步领取信号, 上下文完全正常 */
static void *signal_thread(void *arg)
{
    (void)arg;
    for (;;) {
        int sig = 0;
        /* sigwait: 原子地"临时解除屏蔽 + 等待 + 取走信号"
         * 返回时信号已从 pending 集中移除, 不会再递送给任何线程 */
        int err = sigwait(&g_sigmask, &sig);
        if (err != 0) continue;

        switch (sig) {
        case SIGHUP:
            printf("[sigthread] SIGHUP → 请求重载\n");   /* 这里 printf 完全合法 */
            atomic_store(&g_reload, 1);
            break;
        case SIGINT:
        case SIGTERM:
            printf("[sigthread] 信号 %d → 通知全体退出\n", sig);
            atomic_store(&g_running, 0);
            return NULL;
        default:
            break;
        }
    }
}

int main(void)
{
    /* 第 1 步: 创建任何线程之前, 主线程先屏蔽关心的信号。
     * 之后创建的所有线程都继承这份掩码 → 全进程无人"裸接"这些信号 */
    sigemptyset(&g_sigmask);
    sigaddset(&g_sigmask, SIGINT);
    sigaddset(&g_sigmask, SIGTERM);
    sigaddset(&g_sigmask, SIGHUP);
    if (pthread_sigmask(SIG_BLOCK, &g_sigmask, NULL) != 0) {
        perror("pthread_sigmask");
        return EXIT_FAILURE;
    }

    /* 第 2 步: 创建工作线程(继承屏蔽) */
    pthread_t workers[3], sigthr;
    for (long i = 0; i < 3; i++)
        pthread_create(&workers[i], NULL, worker_thread, (void *)i);

    /* 第 3 步: 创建专职信号线程 */
    pthread_create(&sigthr, NULL, signal_thread, NULL);

    pthread_join(sigthr, NULL);
    for (int i = 0; i < 3; i++)
        pthread_join(workers[i], NULL);
    printf("[main] 全部线程已退出\n");
    return EXIT_SUCCESS;
}
```

> 变体：信号线程用 `sigwaitinfo` 可以同时拿到 `siginfo_t`（发送者 PID、sigqueue 附带的数据）；用 `sigtimedwait` 可以带超时——第 5 章的 supervisor 2.0 正是用它同时解决"等信号"和"等超时"两件事。

### 3.3 硬件异常信号是例外

SIGSEGV/SIGBUS/SIGFPE/SIGILL 这类**同步信号**由出错线程自己"当场"触发，不能靠 sigwait 线程接（屏蔽它们的后果是进程直接被内核杀死或行为未定义）。它们要么放任默认处理（崩溃出 core），要么用 `sigaltstack` + handler 做崩溃现场记录（handler 里也只能 write + `_exit`）。

### 3.4 常见坑与排错表

| 坑 | 现象 | 原因与修复 |
|---|---|---|
| 先建线程后屏蔽信号 | 信号偶发递送到工作线程，handler 在持锁点执行 | 掩码是创建时继承的；必须"先屏蔽，再 pthread_create" |
| 多线程里用 sigprocmask | 平台差异性 bug | POSIX 规定多线程下未定义；一律 `pthread_sigmask` |
| sigwait 的集合没提前屏蔽 | 信号走默认处理，进程被杀 | sigwait 只消费**已屏蔽**的 pending 信号 |
| 想给某个线程装独立 handler | 覆盖了全进程的 disposition | handler 表是进程级的，做不到；用 pthread_kill+线程局部状态绕 |
| 屏蔽了 SIGSEGV | 段错误后行为诡异/死循环 | 同步异常信号不能屏蔽不能 sigwait，单独用 sigaltstack 处理 |

---

<a id="4"></a>
## 4. 实时信号 vs 标准信号

### 4.1 核心差异表（面试高频）

| 维度 | 标准信号 (1~31) | 实时信号 (SIGRTMIN~SIGRTMAX, 34~64) |
|---|---|---|
| pending 表示 | 位图，同信号**合并** | 队列，**逐个排队**（上限 `RLIMIT_SIGPENDING`） |
| 携带数据 | 无 | 可带 `union sigval`（int 或指针） |
| 递送顺序 | 未定义 | 编号小的优先；同编号按发送顺序（FIFO） |
| 发送 API | `kill` | `sigqueue`（也可 kill，但不带数据） |
| 语义 | 每个有预定义含义 | 完全留给应用自定义 |

> 用 `SIGRTMIN+n` 而不是硬编码 34：glibc 的线程实现内部占用了最前面几个实时信号，`SIGRTMIN` 是运行时展开的宏。

### 4.2 完整示例：sigqueue 发送 + sigwaitinfo 接收

接收端故意不用 handler 而用 `sigwaitinfo`——与第 3 章的建议一致，顺便演示 `siginfo_t` 的字段。

```c
/* rt_recv.c —— 实时信号接收端
 * 编译: gcc -Wall -Wextra -O2 rt_recv.c -o rt_recv
 */
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGRTMIN);          /* 自定义事件通道 0 */
    sigaddset(&mask, SIGRTMIN + 1);      /* 自定义事件通道 1 */
    sigaddset(&mask, SIGTERM);
    sigprocmask(SIG_BLOCK, &mask, NULL);

    printf("接收端 PID=%ld, 等待实时信号...\n", (long)getpid());

    for (;;) {
        siginfo_t si;
        int sig = sigwaitinfo(&mask, &si);   /* 同步取信号, 附带完整信息 */
        if (sig == -1) continue;
        if (sig == SIGTERM) break;

        /* si_value 就是发送方 sigqueue 塞进来的数据 */
        printf("信号 %d (SIGRTMIN+%d), 来自 PID %ld, 携带数据 %d\n",
               sig, sig - SIGRTMIN, (long)si.si_pid, si.si_value.sival_int);
    }
    return EXIT_SUCCESS;
}
```

```c
/* rt_send.c —— 实时信号发送端: ./rt_send <pid>
 * 编译: gcc -Wall -Wextra -O2 rt_send.c -o rt_send
 */
#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[])
{
    if (argc != 2) { fprintf(stderr, "usage: %s <pid>\n", argv[0]); return 1; }
    pid_t target = (pid_t)strtol(argv[1], NULL, 10);

    /* 连发 5 个同编号实时信号, 每个携带不同数据。
     * 标准信号这么发只会收到 1 次; 实时信号 5 次全部按序到达 */
    for (int i = 0; i < 5; i++) {
        union sigval val = { .sival_int = 1000 + i };
        if (sigqueue(target, SIGRTMIN, val) == -1) {
            perror("sigqueue");
            return EXIT_FAILURE;
        }
    }
    printf("已排队发送 5 个 SIGRTMIN\n");
    return EXIT_SUCCESS;
}
```

运行验证：接收端会**按序打印 5 条**、数据 1000~1004 —— 这就是"排队 + 带数据 + FIFO"三个特性的直接证据。把 `SIGRTMIN` 换成 `SIGUSR1` 重跑，大概率只收到 1 条。

### 4.3 什么时候真的该用实时信号

实时信号在现代 Linux 上的地位比较尴尬：进程间传数据不如 socket/管道结构化，事件通知不如 eventfd/signalfd 好集成。真实的使用场景主要是：`timer_create(SIGEV_SIGNAL)` 的定时器到期通知、`aio` 完成通知、`F_SETSIG` 文件描述符事件——即**内核主动通知用户态**的通道。面试答"知道差异、知道排队上限（`ulimit -q`）、知道为什么项目里最终没选它"，比硬吹更加分。

### 4.4 常见坑与排错表

| 坑 | 现象 | 原因与修复 |
|---|---|---|
| 硬编码信号 34 | 换 libc/平台后行为错乱 | glibc 内部占用前几个 RT 信号，永远写 `SIGRTMIN+n` |
| 狂发不控速 | `sigqueue` 返回 EAGAIN | 队列上限 `RLIMIT_SIGPENDING`（默认几千），满了就失败，需要重试或降级 |
| 用 handler 接但没 SA_SIGINFO | `si_value` 拿不到 | 想在 handler 里拿数据必须 `sa_flags|=SA_SIGINFO` 且用 `sa_sigaction` 三参数原型 |
| 以为实时信号可靠如消息队列 | 极端情况仍丢 | 队列满即丢；关键数据走 POSIX mq/socket，信号只做"敲门" |

---

<a id="5"></a>
## 5. supervisor 2.0：修复仓库版本的四个缺陷

### 5.1 缺陷清单（对照 `12_supervisor/supervisor.c`）

| # | 缺陷 | 后果 |
|---|---|---|
| 1 | "检查 `stop_requested` → 阻塞 waitpid"之间的竞态（见 1.4 节），且信号必须恰好打出 EINTR 才会转发 SIGTERM | 停止请求可能被无限延迟 |
| 2 | 转发 SIGTERM 后**无限等待**子进程退出，没有超时升级 SIGKILL | 子进程若卡死（死锁/D 状态边缘），supervisor 永远停不下来 |
| 3 | `kill(child, SIGTERM)` 只杀直接子进程；业务程序若自己又 fork 了工作进程（孙子），无人清理 | 孙子进程泄漏成孤儿，端口/设备被占住，重启失败 |
| 4 | 固定 500ms 重启延迟、重启计数永不重置 | 崩溃循环打满 CPU/日志；而稳定运行 3 天后偶发一次崩溃也在消耗"终身配额" |

### 5.2 修复设计

- **缺陷 1**：抛弃"handler+标志位"，改为 `sigprocmask` 阻塞 SIGINT/SIGTERM/SIGCHLD + 主循环 `sigtimedwait` 同步收信号。信号永远 pending 在内核队列里等我们来取，**没有任何竞态窗口**，而且完全不需要 handler。
- **缺陷 2**：优雅停止流程 = `killpg(SIGTERM)` → `sigtimedwait` 限时等 SIGCHLD → 超时则 `killpg(SIGKILL)`。SIGKILL 不可捕获不可忽略，必然终结。
- **缺陷 3**：子进程 exec 前 `setpgid(0,0)` 自立进程组，业务程序后续 fork 的所有后代默认都留在这个组里；清理时 `killpg(child_pid, sig)` 一锅端。
- **缺陷 4**：指数退避 1s→2s→4s→…→上限 30s；若子进程本次存活超过"稳定窗口"（60s），认为上一轮故障已结束，退避和重启计数**双双清零**。

### 5.3 完整代码 supervisor2.c

```c
/*
 * supervisor2.c —— 修复版子进程监管器
 *
 * 相比 12_supervisor/supervisor.c 的改进:
 *   1. sigprocmask + sigtimedwait 同步收信号, 无竞态、无 handler
 *   2. SIGTERM 宽限期(5s)超时后升级 SIGKILL
 *   3. setpgid/killpg 整组清理, 孙子进程不泄漏
 *   4. 指数退避重启 + 稳定窗口(60s)重置
 *
 * 编译: gcc -Wall -Wextra -O2 supervisor2.c -o supervisor2
 * 用法: ./supervisor2 <max_restarts> -- <command> [args...]
 * 测试卡死升级: ./supervisor2 3 -- sh -c 'trap "" TERM; sleep 1000'
 *              然后 kill 该 supervisor2, 观察 5 秒后 SIGKILL 升级
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define TERM_GRACE_SEC     5      /* SIGTERM 后的宽限秒数 */
#define BACKOFF_INIT_SEC   1      /* 退避起点 */
#define BACKOFF_MAX_SEC    30     /* 退避上限 */
#define STABLE_WINDOW_SEC  60     /* 存活超过此秒数视为"曾经稳定", 重置退避 */

static sigset_t g_mask;           /* 主循环统一等待的信号集 */

static double now_monotonic(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);      /* 不受系统时间跳变影响 */
    return (double)ts.tv_sec + ts.tv_nsec / 1e9;
}

/* 尝试收割: 若目标子进程已退出, 返回 1 并填充 *status; 否则返回 0 */
static int reap_target(pid_t target, int *status)
{
    int st;
    pid_t r;
    while ((r = waitpid(-1, &st, WNOHANG)) > 0) {   /* 循环: 信号会合并 */
        if (r == target) {
            *status = st;
            return 1;
        }
        /* 其它后代(不该有)也顺手收掉, 防僵尸 */
    }
    return 0;
}

/* 限时等待目标子进程退出。返回 0=已退出(填 status), -1=超时 */
static int wait_exit_timeout(pid_t target, int *status, int timeout_sec)
{
    double deadline = now_monotonic() + timeout_sec;
    for (;;) {
        double left = deadline - now_monotonic();
        if (left <= 0)
            return -1;                                /* 宽限期用完 */
        struct timespec ts = {
            .tv_sec  = (time_t)left,
            .tv_nsec = (long)((left - (time_t)left) * 1e9),
        };
        siginfo_t si;
        int sig = sigtimedwait(&g_mask, &si, &ts);
        if (sig == -1) {
            if (errno == EAGAIN) return -1;           /* 超时 */
            if (errno == EINTR)  continue;
            perror("sigtimedwait");
            return -1;
        }
        if (sig == SIGCHLD) {
            if (reap_target(target, status))
                return 0;                             /* 目标已退出 */
        } else {
            /* 宽限期内又收到 SIGTERM/SIGINT: 用户在催, 立即放弃等待 */
            return -1;
        }
    }
}

/* 整组优雅停止: SIGTERM → 限时等待 → SIGKILL 兜底 */
static void stop_child_group(pid_t child)
{
    int status;
    fprintf(stderr, "[supervisor] 向进程组 %ld 发送 SIGTERM\n", (long)child);
    /* killpg(pgrp, sig) == kill(-pgrp, sig): 递送给组内所有进程,
     * 包括业务程序自己 fork 出来的孙子进程 */
    killpg(child, SIGTERM);

    if (wait_exit_timeout(child, &status, TERM_GRACE_SEC) == 0) {
        fprintf(stderr, "[supervisor] 子进程组已优雅退出\n");
        return;
    }

    fprintf(stderr, "[supervisor] %d 秒宽限期已过, 升级 SIGKILL\n", TERM_GRACE_SEC);
    killpg(child, SIGKILL);
    /* SIGKILL 不可捕获, 子进程必死(除非 D 状态, 那是内核/驱动问题),
     * 这里可以放心阻塞收尸 */
    while (waitpid(child, &status, 0) == -1 && errno == EINTR)
        ;
}

/* 可被信号打断的退避睡眠: 返回 0=睡满, -1=收到停止信号 */
static int backoff_sleep(int seconds)
{
    double deadline = now_monotonic() + seconds;
    for (;;) {
        double left = deadline - now_monotonic();
        if (left <= 0) return 0;
        struct timespec ts = {
            .tv_sec  = (time_t)left,
            .tv_nsec = (long)((left - (time_t)left) * 1e9),
        };
        siginfo_t si;
        int sig = sigtimedwait(&g_mask, &si, &ts);
        if (sig == SIGTERM || sig == SIGINT) return -1;
        if (sig == -1 && errno == EAGAIN)    return 0;    /* 睡满 */
        /* SIGCHLD(不该有)或 EINTR: 忽略继续睡 */
    }
}

int main(int argc, char *argv[])
{
    if (argc < 4 || strcmp(argv[2], "--") != 0) {
        fprintf(stderr, "usage: %s <max_restarts> -- <command> [args...]\n", argv[0]);
        return EXIT_FAILURE;
    }
    int max_restarts = (int)strtol(argv[1], NULL, 10);
    char **child_argv = &argv[3];

    /* 阻塞三个信号: 之后它们只会 pending, 由 sigtimedwait 统一领取。
     * 注意保留旧掩码, fork 后要还给子进程 */
    sigset_t oldmask;
    sigemptyset(&g_mask);
    sigaddset(&g_mask, SIGINT);
    sigaddset(&g_mask, SIGTERM);
    sigaddset(&g_mask, SIGCHLD);
    if (sigprocmask(SIG_BLOCK, &g_mask, &oldmask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    int restarts = 0;
    int backoff  = BACKOFF_INIT_SEC;

    for (;;) {
        pid_t child = fork();
        if (child == -1) {
            perror("fork");
            return EXIT_FAILURE;
        }
        if (child == 0) {
            /* ---- 子进程 ---- */
            /* 1) 自立进程组: 自己当组长, 后代全部留在组内, 便于 killpg */
            setpgid(0, 0);
            /* 2) 归还信号掩码: 否则业务程序天生屏蔽 SIGTERM, 永远杀不掉 */
            sigprocmask(SIG_SETMASK, &oldmask, NULL);
            execvp(child_argv[0], child_argv);
            perror("execvp");
            _exit(127);
        }

        /* ---- 父进程 ---- */
        /* 双保险 setpgid: 消除"父进程先跑到 killpg 而子进程还没
         * 来得及 setpgid"的窗口。两边都调, 谁先成功都一样 */
        setpgid(child, child);

        double start = now_monotonic();
        printf("[supervisor] 启动子进程 PID=%ld (第 %d/%d 次重启, 退避 %ds)\n",
               (long)child, restarts, max_restarts, backoff);
        fflush(stdout);

        /* 等待: 子进程退出 或 停止信号, 二者之一 */
        int status = 0, exited = 0, stopping = 0;
        while (!exited && !stopping) {
            siginfo_t si;
            int sig = sigwaitinfo(&g_mask, &si);      /* 无超时阻塞等 */
            if (sig == -1) {
                if (errno == EINTR) continue;
                perror("sigwaitinfo");
                return EXIT_FAILURE;
            }
            if (sig == SIGCHLD)
                exited = reap_target(child, &status);
            else
                stopping = 1;                          /* SIGTERM / SIGINT */
        }

        if (stopping) {
            stop_child_group(child);
            printf("[supervisor] 已停止, 退出\n");
            return EXIT_SUCCESS;
        }

        /* --- 子进程退出, 决策是否重启 --- */
        double uptime = now_monotonic() - start;

        if (WIFEXITED(status)) {
            int code = WEXITSTATUS(status);
            printf("[supervisor] 子进程退出码 %d (存活 %.1fs)\n", code, uptime);
            if (code == 0)
                return EXIT_SUCCESS;                   /* 正常完成 */
        } else if (WIFSIGNALED(status)) {
            printf("[supervisor] 子进程被信号 %d 杀死 (存活 %.1fs)\n",
                   WTERMSIG(status), uptime);
        }

        /* 稳定窗口重置: 这次存活够久, 说明之前的故障已经过去,
         * 不应继续背着历史包袱 */
        if (uptime >= STABLE_WINDOW_SEC) {
            restarts = 0;
            backoff  = BACKOFF_INIT_SEC;
            printf("[supervisor] 存活超过 %ds, 重置重启计数与退避\n",
                   STABLE_WINDOW_SEC);
        }

        if (restarts >= max_restarts) {
            fprintf(stderr, "[supervisor] 达到最大重启次数, 放弃\n");
            return EXIT_FAILURE;
        }
        restarts++;

        printf("[supervisor] %d 秒后重启...\n", backoff);
        fflush(stdout);
        if (backoff_sleep(backoff) == -1) {
            printf("[supervisor] 退避期间收到停止信号, 退出\n");
            return EXIT_SUCCESS;
        }
        backoff = backoff * 2;                         /* 指数退避 */
        if (backoff > BACKOFF_MAX_SEC)
            backoff = BACKOFF_MAX_SEC;
    }
}
```

### 5.4 值得咀嚼的三个细节

1. **父子双方都调 `setpgid`**：`fork` 之后父子并发执行，若只有子进程调，父进程可能抢先执行到 `killpg` 时子进程还在旧组里；若只有父进程调，子进程可能已经 `execvp` 且 fork 出孙子。两边都调，先到先得（第二次调用返回 EACCES/无效果，无害），这是 shell 作业控制的经典写法。
2. **必须归还信号掩码**：`execve` 不会重置信号掩码（只重置 handler 为默认）。忘记 `sigprocmask(SIG_SETMASK, &oldmask, NULL)` 的话，业务程序天生屏蔽 SIGTERM——你的 supervisor 亲手制造了一个"杀不死"的程序。这是真实项目里极常见的 bug。
3. **退避用 CLOCK_MONOTONIC 计时**：`time()`/`CLOCK_REALTIME` 会被 NTP/手动改时间跳变，用它算 uptime 可能得出负数或巨大值，退避逻辑随之疯掉。

### 5.5 常见坑与排错表

| 坑 | 现象 | 原因与修复 |
|---|---|---|
| exec 前忘还信号掩码 | 子进程杀不死（SIGTERM 无效） | execve 保留掩码；fork 后 `SIG_SETMASK` 恢复 oldmask |
| 只 kill 直接子进程 | 重启后端口占用/设备 busy | 孙子进程还活着；`setpgid`+`killpg` 整组清理 |
| killpg 传了负数组号 | EINVAL | `killpg(pgrp,sig)` 要正的组 ID；`kill(-pgrp,sig)` 才用负数 |
| supervisor 自己在子进程组里 | 优雅停止时把自己也 TERM 了 | 子进程必须 `setpgid(0,0)` 新建组，而不是沿用父组 |
| 退避不设上限 | 一次故障后服务几小时不恢复 | 上限 30~60s，并配稳定窗口重置 |
| 用 sleep 做退避 | 停止信号要等退避睡完才生效 | 用 `sigtimedwait` 带超时等待，信号即刻打断 |

---

<a id="6"></a>
## 6. daemon 化完整实现：双 fork 的每一步为什么

### 6.1 目标与手段的对应关系（面试高频）

daemon 的定义：脱离控制终端、在后台独立于任何登录会话运行的进程。经典化身步骤每一步都对应一个明确目标：

| 步骤 | 目标 | 不做的后果 |
|---|---|---|
| ① 第一次 `fork`，父进程退出 | a) shell 认为命令已结束，返回提示符；b) 确保自己**不是进程组组长**（setsid 的前提） | 若本进程恰好是组长，`setsid` 直接返回 EPERM |
| ② `setsid` | 创建新会话并当会话首进程，**彻底脱离控制终端**——终端挂断产生的 SIGHUP 再也与我无关 | 终端关闭时收到 SIGHUP 被杀 |
| ③ 第二次 `fork`，父进程退出 | 放弃"会话首进程"身份。System V 语义下，**非会话首进程 open 一个终端设备时不会意外把它变成自己的控制终端** | 未来若误 open 了 `/dev/ttyS0` 之类，可能重新获得控制终端，前功尽弃 |
| ④ `umask(027)` | 摆脱从启动 shell 继承的未知 umask，让 daemon 自己创建的文件权限可预期 | 日志/pidfile 权限随启动环境漂移 |
| ⑤ `chdir("/")` | 不占用任何可卸载文件系统的挂载点 | daemon 的 cwd 在 U 盘上 → `umount` 永远 EBUSY |
| ⑥ 关闭并重定向 0/1/2 到 `/dev/null` | 与终端的最后联系断掉；库代码里残留的 printf 不会写进已关闭的 fd（否则 fd 0/1/2 可能被后来 open 的 socket 复用，日志喷进网络连接——真实事故） | 诡异的数据污染，极难排查 |
| ⑦ pidfile + `flock` | 单实例保护 + 让管理脚本找到 PID | 双实例竞争设备/端口 |

第二次 fork 前通常还要 `signal(SIGHUP, SIG_IGN)`：会话首进程（第一次 fork 出的那个）退出时内核会向会话发 SIGHUP，忽略掉以防误伤。

### 6.2 完整实现 daemonize.c

```c
/*
 * daemonize.c —— 完整的守护进程化 + pidfile 单实例保护
 *
 * 编译: gcc -Wall -Wextra -O2 daemonize.c -o daemonize
 * 验证:
 *   ./daemonize
 *   ps -o pid,ppid,pgid,sid,tty,comm -p $(cat /tmp/mydaemon.pid)
 *   → PPID=1(或 systemd --user), TTY=?, SID=自己的 PID 附近 → 化身成功
 *   再次 ./daemonize → "已有实例在运行" → 单实例保护生效
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE                 /* flock */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>                   /* flock */
#include <sys/stat.h>
#include <syslog.h>
#include <unistd.h>

#define PIDFILE "/tmp/mydaemon.pid"     /* 生产环境用 /run/xxx.pid */

/*
 * 创建并锁定 pidfile。
 * 返回: 持有锁的 fd(需保持打开直到进程退出), -1=已有实例或出错
 *
 * 为什么用 flock 而不是"检查文件是否存在":
 *   - 文件存在≠进程活着(上次可能崩溃没清理), 造成永远起不来
 *   - flock 是内核维护的锁, 进程死亡(包括 kill -9)锁自动释放, 天然无残留
 *   - LOCK_NB: 拿不到锁立刻失败, 而不是傻等
 */
static int acquire_pidfile(const char *path)
{
    /* 0644: 其他用户可读 PID, 只有 owner 可写 */
    int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd == -1) {
        syslog(LOG_ERR, "open %s: %s", path, strerror(errno));
        return -1;
    }
    if (flock(fd, LOCK_EX | LOCK_NB) == -1) {
        if (errno == EWOULDBLOCK)
            syslog(LOG_ERR, "已有实例在运行 (pidfile 被锁)");
        close(fd);
        return -1;
    }
    /* 拿到锁后再写入自己的 PID: 先截断旧内容(旧 PID 可能更长) */
    if (ftruncate(fd, 0) == -1) { close(fd); return -1; }
    char buf[32];
    int len = snprintf(buf, sizeof(buf), "%ld\n", (long)getpid());
    if (write(fd, buf, (size_t)len) != len) { close(fd); return -1; }
    fsync(fd);
    /* 注意: 不 close! fd 一关锁就没了。返回给调用者拿着直到进程退出 */
    return fd;
}

/*
 * 守护进程化。成功返回 0(此时已在化身后的进程中), 失败返回 -1。
 * 调用后 stdout/stderr 已不可用, 只能用 syslog。
 */
static int daemonize(void)
{
    /* ① 第一次 fork: 让 shell 返回, 且保证自己不是进程组组长 */
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid > 0) _exit(EXIT_SUCCESS);       /* 原始父进程直接走人 */

    /* ② 新会话: 当会话首进程, 与控制终端一刀两断 */
    if (setsid() == -1) return -1;

    /* 会话首进程退出会给会话发 SIGHUP, 先忽略掉保护第二个孩子 */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_IGN;
    sigaction(SIGHUP, &sa, NULL);

    /* ③ 第二次 fork: 放弃会话首进程身份 →
     *    以后无论 open 什么 tty 设备都不会再获得控制终端 */
    pid = fork();
    if (pid < 0) return -1;
    if (pid > 0) _exit(EXIT_SUCCESS);

    /* ④ 独立的 umask: 不受启动 shell 影响 */
    umask(027);

    /* ⑤ 工作目录切到 /: 不拖住任何挂载点 */
    if (chdir("/") == -1) return -1;

    /* ⑥ 重定向标准流: 先 open 后 dup2, 保证 0/1/2 永远被占位,
     *    后续 open 的业务 fd 不可能落到 0/1/2 上 */
    int fd = open("/dev/null", O_RDWR);
    if (fd == -1) return -1;
    dup2(fd, STDIN_FILENO);
    dup2(fd, STDOUT_FILENO);
    dup2(fd, STDERR_FILENO);
    if (fd > STDERR_FILENO)
        close(fd);
    return 0;
}

int main(void)
{
    openlog("mydaemon", LOG_PID, LOG_DAEMON);    /* 见第 7 章 */

    if (daemonize() == -1) {
        fprintf(stderr, "daemonize 失败\n");     /* 此刻可能还有 stderr */
        return EXIT_FAILURE;
    }

    /* ⑦ pidfile 必须在最终进程里创建(PID 才正确), 锁 fd 保持打开 */
    int pidfd = acquire_pidfile(PIDFILE);
    if (pidfd == -1) {
        return EXIT_FAILURE;
    }

    syslog(LOG_INFO, "守护进程已启动, PID=%ld", (long)getpid());

    /* 主循环: 用第 1/3 章的方式处理 SIGTERM 优雅退出, 这里简化 */
    for (int i = 0; i < 30; i++) {
        syslog(LOG_DEBUG, "心跳 %d", i);
        sleep(2);
    }

    syslog(LOG_INFO, "守护进程退出");
    unlink(PIDFILE);          /* 尽力清理; 就算没清到, flock 也已自动释放 */
    close(pidfd);
    closelog();
    return EXIT_SUCCESS;
}
```

> **重要预告**：这套流程是"没有 init 系统帮忙"时代的产物。第 8 章会解释：在 systemd 托管下你**不应该**调用 daemonize()，直接前台运行即可。但面试仍然会考双 fork 的每一步为什么——这是检验你是否理解会话/进程组/控制终端模型的试金石。

### 6.3 常见坑与排错表

| 坑 | 现象 | 原因与修复 |
|---|---|---|
| 不 fork 直接 setsid | EPERM | 进程组组长不能 setsid；先 fork 让子进程（必然非组长）来调 |
| pidfile 在 fork 前写 | 文件里是中间进程的 PID | 必须在最终进程里 `getpid()` 后写 |
| 拿到 flock 后 close 了 fd | 单实例保护失效 | flock 随 fd 关闭释放；锁 fd 要活到进程结束 |
| 用"文件存在"判断单实例 | 崩溃后永远起不来（stale pidfile） | 改用 flock：进程死锁自动释放，无残留问题 |
| 没重定向 0/1/2 | 业务 socket fd 恰为 1，库里的 printf 把日志写进网络连接 | 永远先占住 0/1/2 指向 /dev/null |
| cwd 留在启动目录 | 该目录所在盘 `umount: target is busy` | `chdir("/")` |
| daemon 里用 `daemon(3)` 库函数 | 只 fork 一次、不管 pidfile | glibc 的 daemon() 是简化版；关键服务自己写全套或交给 systemd |

---

<a id="7"></a>
## 7. syslog 编程接口

### 7.1 通路：/dev/log → syslogd 或 journald

`syslog(3)` 把格式化消息通过 UNIX 域数据报 socket `/dev/log` 发给日志守护进程（传统 rsyslog/syslog-ng，或 systemd 环境下的 journald——它监听同一个 socket，所以老代码零改动即可入 journal）。这意味着：**写日志的进程不管文件、不管轮转、不管磁盘满**，职责彻底分离。

### 7.2 API 与级别

```c
/* syslog_demo.c
 * 编译: gcc -Wall -Wextra -O2 syslog_demo.c -o syslog_demo
 * 查看: journalctl -t tempmond --no-pager   (systemd 环境)
 *       或 tail /var/log/syslog             (传统环境)
 */
#include <syslog.h>

int main(void)
{
    /* openlog(ident, option, facility)
     * ident:    每条日志的标签(通常是程序名)
     * LOG_PID:  附带进程号 —— 多实例/重启后区分必备
     * LOG_CONS: syslogd 不可达时降级写 /dev/console
     * facility: 消息类别, 决定 syslogd 的分流规则;
     *           守护进程用 LOG_DAEMON, 用户程序 LOG_USER, 本地保留 LOG_LOCAL0~7 */
    openlog("tempmond", LOG_PID | LOG_CONS, LOG_DAEMON);

    /* 8 个级别, 严重性递减(数值递增):
     * LOG_EMERG(0) ALERT CRIT ERR WARNING NOTICE INFO DEBUG(7) */
    syslog(LOG_INFO,    "服务启动, 版本 %s", "1.2.0");
    syslog(LOG_WARNING, "传感器 %d 读数抖动超阈值", 3);
    syslog(LOG_ERR,     "打开 %s 失败: %m", "/dev/ds18b20");
    /* %m 是 syslog 专属转义: 自动展开为 strerror(errno), 不用手写 */

    /* 运行时过滤: 只放行 INFO 及更严重, DEBUG 被本地丢弃(不发 socket, 零开销) */
    setlogmask(LOG_UPTO(LOG_INFO));
    syslog(LOG_DEBUG, "这条不会被发送");

    closelog();
    return 0;
}
```

三点务必记住：

1. **`syslog()` 不是 async-signal-safe**（内部有锁和缓冲），不能在 handler 里调——又回到第 1 章的铁律。
2. `openlog` 可省略（首次 syslog 自动打开），但那样 ident 默认为程序名以外的东西且没有 LOG_PID，规范代码显式打开。
3. facility+level 打包成一个 int（`facility|level`），syslogd 端的规则如 `daemon.err /var/log/daemon-err.log` 就是按这两个字段分流的。

### 7.3 常见坑与排错表

| 坑 | 现象 | 原因与修复 |
|---|---|---|
| handler 里调 syslog | 偶发死锁 | 非 async-signal-safe；handler 只 write，或用 sigwait 架构 |
| 日志风暴刷满磁盘 | /var 爆掉 | 发送端 setlogmask 过滤 + journald 自带限速（Rate limiting）兜底 |
| chroot 后 syslog 失联 | 日志消失 | chroot 内没有 /dev/log；chroot 前先 openlog（fd 已连上），或 bind mount |
| 拿 %s 打 errno | 手写 strerror 又长又容易在多线程下踩静态缓冲 | 直接用 syslog 的 `%m` |
| 认为 syslog 写了就落盘 | 断电丢最后几条 | 数据报 socket + syslogd 异步写；关键审计日志要自己 fsync 文件 |

---

<a id="8"></a>
## 8. systemd 集成：unit 文件、journalctl 与 sd_notify

### 8.1 为什么有了 systemd 就不推荐自己 daemon 化（面试高频）

第 6 章那套双 fork 的每个目标，systemd 都用更好的机制替代了：

| 双 fork 时代的目标 | systemd 的替代 |
|---|---|
| 脱离终端/会话 | 服务本来就由 PID 1 在独立会话里启动，无终端可脱离 |
| 让 shell 返回 | `systemctl start` 天生异步 |
| 单实例保护（pidfile+flock） | 同名 unit 天然单实例 |
| 重定向 stdout/stderr | `StandardOutput=journal`：**printf 直接变成结构化日志**，带时间戳、自动轮转 |
| supervisor 重启 | `Restart=`/`RestartSec=` 声明式配置 |
| 记录 PID 给管理脚本 | systemd 通过 **cgroup** 精确追踪服务的所有进程——比 pidfile 可靠得多 |

更关键的是：**自己双 fork 反而有害**。systemd 靠"启动的那个进程"追踪服务主进程（Type=simple），你在里面双 fork，主进程秒退，systemd 要么误判服务已死，要么被迫用 `Type=forking`+`PIDFile=` 这种又慢又脆的猜测模式。**正确姿势：程序老老实实前台运行，日志打到 stderr 或 syslog，信号处理做好 SIGTERM 优雅退出——剩下全交给 systemd。**（这也是为什么第 6 章的 daemonize() 应该做成 `--daemonize` 可选项，默认前台。）

### 8.2 unit 文件逐行解剖：给温度监控项目的可用示例

假设温度监控程序安装为 `/usr/local/bin/tempmond`，前台运行、日志走 stderr、SIGTERM 优雅退出。写入 `/etc/systemd/system/tempmond.service`：

```ini
[Unit]
# ---- 元信息与依赖关系 ----
Description=DS18B20 temperature monitor daemon
Documentation=file:///usr/local/share/doc/tempmond/README.md
# After: 只定"顺序"——network 就绪后才启动我(不建立依赖)
# Wants: 弱依赖——尽量把 network.target 也拉起来, 它失败我照常启动
# (强依赖用 Requires: 对方失败/停止, 我也被停; 传感器服务一般用不到)
After=network.target
Wants=network.target

# 启动风暴熔断: 60 秒内最多允许拉起 5 次, 超过则进入 failed 不再重启
# (systemd >= 230 这两项属于 [Unit]; 更老版本写在 [Service] 里)
StartLimitIntervalSec=60
StartLimitBurst=5

[Service]
# ---- 进程模型 ----
# Type=simple : ExecStart 进程本身就是主进程, 程序保持前台运行(推荐)
# Type=exec   : 同 simple, 但 execve 成功才算启动成功(能发现"二进制不存在")
# Type=forking: 程序自己双 fork, systemd 等父进程退出后靠 PIDFile= 猜主进程(遗留)
# Type=notify : 程序通过 sd_notify 发 READY=1 主动上报"真的就绪了"(最精确)
# Type=oneshot: 跑完即走的任务(配 RemainAfterExit=)
Type=simple
ExecStart=/usr/local/bin/tempmond --config /etc/tempmond.conf
# 平滑重载: systemctl reload tempmond → 发 SIGHUP (程序里要实现重读配置)
ExecReload=/bin/kill -HUP $MAINPID

# ---- 重启策略 ----
# on-failure: 非 0 退出码/被信号杀/超时 才重启; 正常退出(0)不重启
# 其它可选: no / always / on-abnormal / on-success / on-abort
Restart=on-failure
RestartSec=2
# 优雅退出窗口: systemctl stop 先发 SIGTERM, 90s(默认)不退再 SIGKILL
TimeoutStopSec=10
# 停止时先只给主进程发 SIGTERM(mixed: 主进程 SIGTERM, 稍后整个 cgroup SIGKILL 兜底)
KillMode=mixed

# ---- 日志 ----
# stdout/stderr 全部进 journal; printf 就是打日志
StandardOutput=journal
StandardError=journal
SyslogIdentifier=tempmond

# ---- 运行身份与最小权限加固 ----
User=tempmon
Group=tempmon
# 允许访问 1-wire 设备所在的组(按实际硬件调整)
SupplementaryGroups=gpio
NoNewPrivileges=true
ProtectSystem=strict          # / 只读
ProtectHome=true
ReadWritePaths=/var/lib/tempmond   # 只开放数据目录可写
PrivateTmp=true

[Install]
# systemctl enable 时挂到多用户运行级(创建符号链接实现开机自启)
WantedBy=multi-user.target
```

部署与日常操作：

```bash
sudo systemctl daemon-reload          # 让 systemd 重读 unit 文件(每次改完必做)
sudo systemctl enable --now tempmond  # 开机自启 + 立即启动
systemctl status tempmond             # 状态、cgroup 进程树、最近日志
sudo systemctl reload tempmond        # 触发 ExecReload (SIGHUP)
sudo systemctl stop tempmond          # SIGTERM → 宽限 → SIGKILL, 和第 5 章逻辑同构
```

### 8.3 journalctl 速查

```bash
journalctl -u tempmond                    # 本服务全部日志
journalctl -u tempmond -f                 # 跟随(等价 tail -f)
journalctl -u tempmond -b                 # 本次开机以来
journalctl -u tempmond --since "10 min ago"
journalctl -u tempmond -p err             # 只看 err 及更严重(级别与 syslog 一致)
journalctl -u tempmond -o json-pretty     # 看结构化字段(_PID, _SYSTEMD_UNIT...)
journalctl --disk-usage                   # journal 占了多少盘
```

程序打到 stderr 的行默认按 info 级入库；若在行首加 `<3>` 这类 sd-daemon 前缀（`<3>` = err），journald 会解析出正确级别——不链接任何库就能打分级日志。

### 8.4 sd_notify 概念与免依赖实现

`Type=notify` 解决的问题：`Type=simple` 下"进程活着"≠"服务就绪"（比如还没绑定端口、传感器还没初始化完）。程序在**真正就绪后**通过环境变量 `NOTIFY_SOCKET` 指定的 UNIX 数据报 socket 发一行 `READY=1`，systemd 才把状态置为 active，`After=` 我的其它服务才继续启动。协议就是发字符串，不必链接 libsystemd：

```c
/* 免依赖 sd_notify: 就绪后调用一次。非 systemd 环境下静默无操作 */
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static void notify_systemd(const char *state)   /* state 如 "READY=1" */
{
    const char *path = getenv("NOTIFY_SOCKET");
    if (!path || !*path) return;                 /* 不在 systemd 下, 忽略 */

    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd == -1) return;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
    if (addr.sun_path[0] == '@')                 /* 抽象命名空间: 首字节换成 \0 */
        addr.sun_path[0] = '\0';

    sendto(fd, state, strlen(state), 0,
           (struct sockaddr *)&addr, sizeof(addr));
    close(fd);
}
/* 配合 unit: Type=notify, 可再加 WatchdogSec=30,
 * 程序周期性 notify_systemd("WATCHDOG=1") —— 卡死(不喂狗)会被 systemd 重启,
 * 这是嵌入式看门狗思想在服务管理层的软件复刻 */
```

### 8.5 常见坑与排错表

| 坑 | 现象 | 原因与修复 |
|---|---|---|
| 程序内部还在 daemonize | Type=simple 下 systemd 报 "service exited"/主进程跟丢 | 前台运行；实在改不了程序就 Type=forking+PIDFile |
| 改了 unit 不 daemon-reload | 新配置不生效 | `systemctl daemon-reload` 后再 restart |
| Restart=always + 秒崩 | 触发 StartLimit 熔断进入 failed | 修根因；调 StartLimitIntervalSec/Burst；`systemctl reset-failed` 解锁 |
| After= 当成依赖 | 对方没启用时自己也不拉它 | After 只管顺序；要"拉起"加 Wants/Requires |
| stop 后孙子进程还在 | KillMode=process 只杀主进程 | 用默认 control-group（或 mixed），cgroup 整组清理——systemd 版的第 5 章 killpg |
| User= 的用户无设备权限 | open /dev/xxx EACCES | SupplementaryGroups 加对应组，或 udev 规则调权限 |
| 日志级别全是 info | journalctl -p err 看不到东西 | stderr 行加 `<N>` 前缀或改用 syslog/sd_journal |

---

<a id="9"></a>
## 9. 应用日志设计：级别、轮转与异步化

### 9.1 级别过滤：编译期 + 运行期两道闸

```c
/* minilog.h —— 单头文件日志模块(级别过滤 + 大小轮转 + SIGHUP 重开) */
#ifndef MINILOG_H
#define MINILOG_H
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef enum { LOGX_ERR, LOGX_WARN, LOGX_INFO, LOGX_DEBUG } logx_level_t;

extern logx_level_t g_logx_threshold;      /* 运行期闸: 可由 -v/配置/信号调整 */

/* 编译期闸: -DLOGX_COMPILE_LEVEL=LOGX_INFO 可让 DEBUG 语句连指令都不生成,
 * 参数表达式也不求值 —— 热路径零开销 */
#ifndef LOGX_COMPILE_LEVEL
#define LOGX_COMPILE_LEVEL LOGX_DEBUG
#endif

void logx_write(logx_level_t lv, const char *fmt, ...)
     __attribute__((format(printf, 2, 3)));   /* 让编译器检查格式串 */

#define LOGX(lv, ...)                                            \
    do {                                                         \
        if ((lv) <= LOGX_COMPILE_LEVEL && (lv) <= g_logx_threshold) \
            logx_write((lv), __VA_ARGS__);                       \
    } while (0)

#define LOG_ERR(...)   LOGX(LOGX_ERR,   __VA_ARGS__)
#define LOG_WARN(...)  LOGX(LOGX_WARN,  __VA_ARGS__)
#define LOG_INFO(...)  LOGX(LOGX_INFO,  __VA_ARGS__)
#define LOG_DEBUG(...) LOGX(LOGX_DEBUG, __VA_ARGS__)
#endif
```

### 9.2 轮转：自己实现 vs 交给 logrotate

**方案 A：写入时按大小自轮转**（单进程写日志时最简单可靠）：

```c
/* minilog.c —— 与 minilog.h 配套
 * 编译: gcc -Wall -Wextra -O2 -pthread -c minilog.c
 */
#include "minilog.h"
#include <fcntl.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/stat.h>

logx_level_t g_logx_threshold = LOGX_INFO;

static const char       *g_path     = "/var/log/tempmond.log";
static FILE             *g_fp       = NULL;
static pthread_mutex_t   g_lock     = PTHREAD_MUTEX_INITIALIZER;
static long              g_max_size = 1 * 1024 * 1024;   /* 1MB */
static int               g_keep     = 3;                 /* 保留 .1 .2 .3 */
static atomic_int        g_reopen   = 0;   /* SIGHUP → 置 1(信号安全), 下次写时重开 */

void logx_request_reopen(void) { atomic_store(&g_reopen, 1); }  /* 给 sigwait 线程调 */

/* 轮转: tempmond.log.2→.3, .1→.2, 当前→.1, 再新开文件
 * 必须在持有 g_lock 时调用 */
static void rotate_locked(void)
{
    char from[256], to[256];
    fclose(g_fp);
    g_fp = NULL;
    for (int i = g_keep - 1; i >= 1; i--) {
        snprintf(from, sizeof(from), "%s.%d", g_path, i);
        snprintf(to,   sizeof(to),   "%s.%d", g_path, i + 1);
        rename(from, to);                     /* 不存在就失败, 无所谓 */
    }
    snprintf(to, sizeof(to), "%s.1", g_path);
    rename(g_path, to);
}

static void ensure_open_locked(void)
{
    if (atomic_exchange(&g_reopen, 0) && g_fp) {   /* logrotate 移走文件后重开 */
        fclose(g_fp);
        g_fp = NULL;
    }
    if (!g_fp) {
        g_fp = fopen(g_path, "a");
        if (g_fp) setvbuf(g_fp, NULL, _IOLBF, 0);  /* 行缓冲: 每行即刻可见 */
    }
}

void logx_write(logx_level_t lv, const char *fmt, ...)
{
    static const char *tag[] = { "ERR ", "WARN", "INFO", "DBG " };

    pthread_mutex_lock(&g_lock);
    ensure_open_locked();
    if (!g_fp) { pthread_mutex_unlock(&g_lock); return; }

    /* 时间戳: localtime_r 线程安全版(localtime 用静态缓冲, 多线程会踩) */
    time_t now = time(NULL);
    struct tm tm_buf;
    char ts[32];
    strftime(ts, sizeof(ts), "%F %T", localtime_r(&now, &tm_buf));
    fprintf(g_fp, "%s [%s] (pid %ld) ", ts, tag[lv], (long)getpid());

    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_fp, fmt, ap);
    va_end(ap);
    fputc('\n', g_fp);

    /* 大小检查 → 自轮转 */
    long pos = ftell(g_fp);
    if (pos > g_max_size)
        rotate_locked();
    pthread_mutex_unlock(&g_lock);
}
```

**方案 B：交给 logrotate**——程序只需响应 SIGHUP 重开文件（上面 `logx_request_reopen` 就是为此准备的，由第 3 章的 sigwait 线程调用）。`/etc/logrotate.d/tempmond`：

```
/var/log/tempmond.log {
    daily                 # 按天轮转(和 size 100k 可组合: 先到先转)
    rotate 7              # 保留 7 份
    compress              # gzip 旧日志
    delaycompress         # 最近一份暂不压缩(方便直接查看)
    missingok             # 文件不存在不报错
    notifempty            # 空文件不轮转
    create 0640 tempmon tempmon
    postrotate
        # 通知程序重开文件描述符 —— 否则程序还攥着已改名的旧文件继续写
        /bin/kill -HUP "$(cat /run/tempmond.pid)" 2>/dev/null || true
    endscript
}
```

为什么必须通知重开：`rename` 不影响已打开的 fd（fd 指向 inode 而非路径），logrotate 把文件改名后，程序会**继续往 .1 文件里写**，新文件永远是空的。改不了程序时用 `copytruncate`（复制后截断原文件），代价是复制与截断之间的窗口内写入的日志**丢失**。

**决策**：systemd 环境 → 直接打 stderr 进 journal，轮转限额 journald 全包（`SystemMaxUse=`）；无 systemd 的嵌入式 → 单进程自轮转（方案 A）最省事；多进程共写一份日志 → logrotate + SIGHUP（方案 B），因为自轮转在多进程下有改名竞态。

### 9.3 异步日志思路

热路径上 `fprintf`+磁盘 I/O 可能抖动几十毫秒，实时性敏感的程序（采样循环、网络收包线程）应把日志改为异步：

```
业务线程                          日志线程
   │ 格式化(或只拷参数)               │
   │ push 到环形缓冲 ──────────────→ pop
   │ (无锁 SPSC 或短临界区)           │ 批量 write / fflush
   │ 立即返回, 不碰磁盘               │ 按大小轮转
```

设计取舍点：
- **满了怎么办**：丢弃最新（保护实时性，统计丢弃计数并在恢复后补一条 "dropped N messages"）vs 阻塞等待（保护完整性）。嵌入式监控类选丢弃。
- **格式化在哪边做**：生产者侧格式化实现简单；消费者侧格式化（只入队参数）更快但要处理好字符串生命周期。
- **崩溃时缓冲里的日志**：这是异步日志的固有代价。缓解：ERR 级别绕过队列同步写；或崩溃 handler 里用 `write` 直接冲刷缓冲（只能用 async-signal-safe 函数——又回到第 1 章）。

### 9.4 常见坑与排错表

| 坑 | 现象 | 原因与修复 |
|---|---|---|
| logrotate 后日志"消失" | 新文件 0 字节，旧文件还在涨 | 程序没重开 fd；postrotate 发 SIGHUP + 程序响应重开 |
| 多线程用 localtime | 偶发时间戳错乱 | 静态缓冲竞争；用 `localtime_r` |
| 全缓冲导致日志滞后 | 崩溃后最后几十条不见了 | `setvbuf(_IOLBF)` 行缓冲，ERR 级别再补 fflush |
| 日志里打敏感数据 | 安全审计不过 | 级别规范里明确禁打密钥/口令，DEBUG 也不行 |
| 自轮转+多进程写同一文件 | 轮转竞态、日志交叉损坏 | 多进程场景改 syslog/journal 或 logrotate 统一管 |
| 异步日志崩溃丢尾巴 | 最关键的临终日志没了 | ERR 同步写；崩溃 handler 用 write 冲刷 |

---

<a id="10"></a>
## 10. 面试高频问答

**Q1：为什么信号处理函数里不能调用 printf/malloc？**
答出三层：① handler 与主流程同线程但打断点任意，可能停在库函数持有内部锁、数据结构半更新的时刻；② malloc 的 arena 锁不可重入——被打断的自己持锁，handler 再进 malloc 即单线程死锁（必现）；③ printf 在 glibc 下锁可重入但缓冲区状态可能不一致，属"看运气"的未定义行为。正确做法：handler 只设 `volatile sig_atomic_t` 或 write 一字节到 self-pipe，重活留给主循环；或干脆 signalfd/sigwait 把信号变同步事件。

**Q2：`volatile sig_atomic_t` 里 volatile 和 sig_atomic_t 各挡什么？**
volatile 阻止编译器把变量缓存进寄存器/优化掉重复读取（否则主循环 `while(!flag)` 可能被优化成死循环）；`sig_atomic_t` 保证单次读写不可分割（不会读到半个值）。注意它**不**提供多线程内存序，跨线程要用 C11 atomic。

**Q3：SIGCHLD 同时死了 5 个子进程但 handler 只跑一次，怎么不漏收？**
标准信号 pending 是位图会合并，所以 handler 里必须 `while (waitpid(-1, &st, WNOHANG) > 0)` 循环收割到无可收为止；WNOHANG 保证不阻塞。

**Q4：SIGKILL/SIGSTOP 为什么不能被捕获或忽略？**
内核在 `sigaction` 入口显式拒绝这两个信号（返回 EINVAL）。设计目的：保证系统管理员对失控进程有最后手段。也因此 SIGKILL 无法优雅清理——所以规范停止流程是先 SIGTERM 给宽限期，超时再 SIGKILL 兜底。补充：不可中断睡眠（D 状态）的进程连 SIGKILL 都要等它离开内核态才死。

**Q5：多线程程序应该怎么处理信号？**
三条规则：disposition 进程级、mask 线程级、进程级信号随机挑一个未屏蔽线程递送。标准架构：主线程创建任何线程**之前** `pthread_sigmask(SIG_BLOCK)` 屏蔽关心的信号（后续线程继承），专职线程 `sigwait` 同步领取——上下文完全正常，async-signal-safe 限制消失。SIGSEGV 等同步异常例外，不能屏蔽。

**Q6：daemon 为什么要 fork 两次？一次不行吗？**
第一次 fork 保证调用 setsid 的不是进程组组长（组长 setsid 报 EPERM），setsid 后脱离控制终端但成为会话首进程；第二次 fork 放弃会话首进程身份——System V 终端语义下，会话首进程 open 终端设备会意外重新获得控制终端，非会话首进程则永远不会。一次 fork 能"跑起来"，但留下重新沾上终端的隐患。

**Q7：systemd 的 Type=simple/forking/notify 有什么区别，该选哪个？**
simple：ExecStart 进程即主进程，启动即视为就绪——程序前台跑，首选；exec 是 simple 的严格版（execve 成功才算启动）。forking：程序自己双 fork，systemd 等父进程退出后靠 PIDFile 定位主进程——为遗留 daemon 准备，新代码不用。notify：程序初始化完成后经 NOTIFY_SOCKET 发 READY=1——依赖方需要"真就绪"信号时用，配 WatchdogSec 还能做软件看门狗。

**Q8：kill -9 有什么危害？为什么优雅退出要先 SIGTERM？**
SIGKILL 跳过一切用户态清理：atexit 不跑、缓冲不刷、临时文件/共享内存/锁文件残留、数据库事务无法回滚、子进程成孤儿。SIGTERM 给程序机会：停止收新任务、刷盘、释放资源、通知对端，然后自愿退出。所以 supervisor/systemd 的标准流程都是 SIGTERM → 宽限期 → SIGKILL。

**Q9：`nohup ./a.out &` 和真正的 daemon 有什么区别？**
nohup 只忽略 SIGHUP + 重定向输出，`&` 只是 shell 后台作业：进程仍在原会话/进程组里、cwd 未变、非单实例、无人监管重启。真正的 daemon（或 systemd 服务）有独立会话、可控的 fd/cwd/umask、单实例保护和被监管的生命周期。

**Q10：signalfd 和 self-pipe 各适合什么场景？**
都解决"标志位+阻塞调用"的丢事件竞态、都把信号并入 epoll。signalfd 是 Linux 专属，代码最少、信息最全（signalfd_siginfo 带发送者 PID/数据）；self-pipe 全平台可移植（macOS/BSD 也能跑），并且不要求提前阻塞信号。Linux-only 项目选 signalfd（或更新的 pidfd 处理子进程），跨平台库选 self-pipe。

---

<a id="11"></a>
## 11. 自测题

1. 画时序说明：单线程程序在 malloc 内部被信号打断、handler 又调 malloc，为什么必然死锁？换成 printf 为什么只是"可能"出问题？
2. 指出 `12_supervisor/supervisor.c` 中 "`while (!stop_requested)` → `waitpid(child,...,0)`" 的竞态窗口在哪，并给出两种能彻底关闭该窗口的机制。
3. 写出 SIGCHLD handler 的标准收割循环（含 errno 处理），并解释为什么少了 `while` 或少了 `WNOHANG` 各会出什么事。
4. 多线程程序为什么必须"先 pthread_sigmask 再 pthread_create"？顺序反了会发生什么？
5. 连续向同一进程发 5 次 SIGUSR1 和 5 次 SIGRTMIN，接收方各可能收到几次？解释底层数据结构差异。
6. supervisor 停止子进程时为什么用 `killpg` 而不是 `kill`？子进程侧需要配合做什么？父进程为什么也要再调一次 `setpgid`？
7. daemon 化中 `setsid` 之前必须 fork 一次、之后又 fork 一次，两次分别解决什么问题？
8. 为什么 pidfile 用 flock 判断单实例比"检查文件是否存在"可靠？进程被 kill -9 后两种方案各处于什么状态？
9. systemd 下为什么推荐程序前台运行（Type=simple）而不是自己 daemonize？若程序坚持自己双 fork，unit 文件必须怎么改？
10. logrotate 轮转后程序"继续往旧文件写、新文件一直是空的"，从 fd 与 inode 的关系解释原因，并给出两种修复。
11. `Restart=always` 的服务陷入秒崩循环，systemd 用什么机制熔断？对应第 5 章 supervisor2.c 里的哪两个设计？
12. 异步日志在进程崩溃时会丢环形缓冲里未落盘的日志，给出两个缓解手段，并说明崩溃 handler 里冲刷缓冲时受什么限制。

---

<a id="12"></a>
## 12. 自测题参考答案

**1.** malloc：主流程拿到 arena 互斥锁并处于空闲链表半更新状态时被打断；handler 在同一线程里再调 malloc，试图获取同一把不可重入的锁，而锁的持有者（被打断的主流程）永远得不到机会恢复执行去解锁——单线程自死锁，必现。printf：glibc 的 FILE 锁对同线程可重入，不会死锁，但被打断时 stdout 缓冲区内部指针/计数可能处于不一致中间态，重入写缓冲导致输出错乱乃至堆损坏——取决于打断点，故是"看运气"的未定义行为（musl 等锁不可重入的实现则直接死锁）。

**2.** 窗口在"检查 `stop_requested` 为 0"与"waitpid 陷入阻塞"两条语句之间：此间到达的 SIGTERM 只置标志，handler 返回后 waitpid 照常进入阻塞，该信号已被消费，不会再产生 EINTR。关闭方案：① self-pipe trick——handler 写管道一字节，主循环 poll/epoll 同时等管道与其它事件；② 阻塞信号 + signalfd（或 sigwaitinfo/sigtimedwait）把信号变成同步领取的事件；（也可 ③ pselect/ppoll/epoll_pwait 原子地"解除屏蔽+等待"）。

**3.**
```c
static void h(int s) {
    (void)s;
    int e = errno;
    int st;
    while (waitpid(-1, &st, WNOHANG) > 0)
        ;
    errno = e;
}
```
少 while：标准信号合并，N 个子进程几乎同时退出只触发一次 handler，只收一个，其余成僵尸。少 WNOHANG：收完所有已死子进程后再循环会阻塞在 waitpid 上等活着的子进程，整个进程在 handler 里卡死。

**4.** 线程的信号掩码在 pthread_create 时从创建者**复制**，事后无法由主线程批量补改。先创建后屏蔽，则已创建的工作线程掩码全开，进程级信号可能递送给任意一个工作线程，在其持锁点/临界区执行 handler，回到 async-signal-safe 噩梦；且哪条线程中招不可预测，bug 呈偶发态。

**5.** SIGUSR1：1~5 次——pending 是位图，递送前重复到达全部合并（若每次递送后才发下一个则能收 5 次，"连续快发"典型只收 1 次）。SIGRTMIN：5 次，且按发送顺序、携带各自的 sigval 数据——实时信号 pending 是队列（上限 RLIMIT_SIGPENDING）。

**6.** 业务程序可能自己 fork 工作进程，`kill(child)` 只杀直接子进程，孙子泄漏为孤儿，占住端口/设备导致重启失败；`killpg(child)` 向整个进程组递送，一锅端。子进程需在 exec 前 `setpgid(0,0)` 自立门户当组长（同时把 supervisor 隔离在组外，避免误杀自己）。父进程再调 `setpgid(child, child)` 是消除竞态：fork 后若父进程先跑到 killpg 而子进程还没执行到 setpgid，信号会发到旧组；双方都调，先到先得，重复调用无害。

**7.** 第一次 fork：调用者可能是进程组组长（如 shell 直接启动的进程），组长 setsid 返回 EPERM；fork 出的子进程必然不是组长，可安全 setsid 建新会话、脱离控制终端。第二次 fork：setsid 后进程是会话首进程，System V 语义下会话首进程 open 终端设备会意外获得控制终端；再 fork 一次后的进程非会话首进程，永远不可能再沾上控制终端。

**8.** flock 是内核按打开文件（fd）维护的锁，进程终止（含 kill -9）时内核自动释放——不存在残留。"文件存在"方案在进程崩溃后留下 stale pidfile，下次启动误判"已有实例"而拒绝启动，需要人工清理（或校验 /proc/PID 存活，又引入 PID 复用竞态）。kill -9 后：flock 方案锁已释放、新实例可正常获得锁；存在性方案文件仍在、新实例被永久挡住。

**9.** systemd 以"ExecStart 启动的进程"为主进程并用 cgroup 追踪全部后代；程序自己双 fork 会让该进程立即退出，Type=simple 下 systemd 误判服务终止（或跟丢主进程），Restart 逻辑错乱。且 daemonize 的各目标（脱终端、单实例、重定向、监管）systemd 均已代劳，双 fork 纯属重复劳动还丢掉 journal 集成。坚持双 fork 则必须 `Type=forking` 并配 `PIDFile=`，让 systemd 等父进程退出后按 pidfile 认主进程——更慢更脆。

**10.** 打开的 fd 绑定 inode 而非路径名；logrotate 的 rename 只改目录项，程序的 fd 仍指向原 inode（现在叫 .log.1），于是写入继续进旧文件，按原名新建的文件无人写入。修复：① 程序响应 SIGHUP 重新 open 日志路径（logrotate postrotate 里 kill -HUP），② 改不了程序时 logrotate 用 copytruncate（复制后截断原文件，代价是窗口期日志丢失）。也可改为写 stderr 交给 journald 彻底绕开。

**11.** `StartLimitIntervalSec=` 时间窗内启动次数超过 `StartLimitBurst=` 则单元进入 failed 状态、停止重启（`systemctl reset-failed` 解除），另有 `RestartSec` 控制重启间隔。对应 supervisor2.c 的：指数退避（backoff 1s→2s→…→30s 上限，防崩溃循环打满 CPU）与 max_restarts 上限 + 稳定窗口重置（存活超 60s 清零计数，等价于 StartLimit 的"时间窗"语义）。

**12.** 缓解一：分级旁路——ERR 及以上级别绕过环形缓冲直接同步 write（+fsync），保证临终关键日志落盘；缓解二：在 SIGSEGV/SIGABRT handler（配 sigaltstack）里把环形缓冲残留内容用 write 直接冲到 fd 再 `_exit`。崩溃 handler 里只能使用 async-signal-safe 函数：write/fsync/_exit 可以，fprintf/malloc/加互斥锁都不行，因此环形缓冲的读取路径必须设计成无锁可遍历（例如固定数组+原子下标），否则 handler 里连安全读取都做不到。

---

*完 —— 建议动手顺序：先跑通 1.5/1.6 两个信号事件化 demo，再把 supervisor2.c 用 `sh -c 'trap "" TERM; sleep 1000'` 验证 SIGKILL 升级，最后给自己的温度监控项目写 unit 文件部署进 systemd，用 journalctl 观察完整生命周期。*
