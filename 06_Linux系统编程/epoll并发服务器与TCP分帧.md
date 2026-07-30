# epoll 并发服务器与 TCP 分帧实战

> 补充系列 · 03 系统编程进阶
> 前置笔记:`06_Linux系统编程/linux-text/05_event_loop/event_loop.c`、`06_Linux系统编程/linux-text/07_tcp_socket/tcp_socket.c`

## 本文定位

你已经写过两个可运行的程序:

- **event_loop.c**:用 epoll 统一监听 timerfd 和 signalfd,理解了"一切事件源皆文件描述符 + 一个循环收割所有事件"的思想;
- **tcp_socket.c**:单连接阻塞式 TCP 服务端/客户端,理解了 socket→bind→listen→accept→recv/send 的完整生命周期、`send_all` 循环发送、`shutdown` 半关闭。

但这两块拼图之间有一条断层:**event_loop.c 里没有网络,tcp_socket.c 里没有并发**。tcp_socket.c 的服务端 accept 一个连接、服务完就退出,recv 是阻塞的——只要把第二个客户端连上来,它就只能排队干等。真实的板端服务(接收上位机命令、多路调试终端、OTA 通道)必须做到:**一个进程、一个事件循环,同时伺候 N 个连接,还能定时踢掉死连接、优雅响应退出信号**。

本文只讲已有笔记没讲的部分:

1. 为什么 epoll 服务器里**所有 fd 都必须非阻塞**,以及 LT/ET 两种触发模式下读写循环的精确写法;
2. **每连接状态管理**:连接结构体、读写缓冲、EPOLLOUT 的正确用法(这是新手错误率最高的地方);
3. **TCP 分帧**:长度前缀协议的完整实现——粘包/半包、缓冲区累积与消费、大小端、最大帧长防护。这是仓库自测卷反复强调但一直没落地实现的内容;
4. 连接生命周期:三种"对端关闭"信号的区别、超时踢除、优雅关闭;
5. 面试深水区:epoll 内核数据结构、select/poll/epoll 对比、C10K、Reactor 演进。

全文用一个**多客户端回显 + 心跳服务器**贯穿:第 2~7 章逐块搭积木(片段代码),第 9 章给出完整可编译版本和配套测试脚本。

---

## 目录

1. [全景:从单连接阻塞到多连接事件驱动](#1-全景从单连接阻塞到多连接事件驱动)
2. [非阻塞 I/O:epoll 服务器的第一块地基](#2-非阻塞-ioepoll-服务器的第一块地基)
3. [LT 与 ET:一字之差,两套写法](#3-lt-与-et一字之差两套写法)
4. [accept 也是事件:监听 socket、惊群与 SO_REUSEPORT](#4-accept-也是事件监听-socket惊群与-so_reuseport)
5. [每连接状态管理:连接结构体与 EPOLLOUT 的正确用法](#5-每连接状态管理连接结构体与-epollout-的正确用法)
6. [TCP 分帧:长度前缀协议完整实现](#6-tcp-分帧长度前缀协议完整实现)
7. [连接生命周期:关闭检测、超时踢除与优雅关闭](#7-连接生命周期关闭检测超时踢除与优雅关闭)
8. [SIGPIPE 处理策略汇总](#8-sigpipe-处理策略汇总)
9. [完整代码:多客户端回显+心跳服务器](#9-完整代码多客户端回显心跳服务器)
10. [容量与内核原理:fd 上限、epoll 数据结构、C10K(面试高频)](#10-容量与内核原理fd-上限epoll-数据结构c10k面试高频)
11. [架构演进:单线程 Reactor 到 one loop per thread](#11-架构演进单线程-reactor-到-one-loop-per-thread)
12. [面试高频问答](#12-面试高频问答)
13. [自测题](#13-自测题)
14. [自测题参考答案](#14-自测题参考答案)

---

## 1. 全景:从单连接阻塞到多连接事件驱动

先把要建的东西一句话说清:

> **把 tcp_socket.c 的"accept 后专心服务一个客户端",改造成 event_loop.c 那样的"epoll 收割一切":监听 socket 可读=有新连接,客户端 socket 可读=有新数据,timerfd 可读=该扫描超时了,signalfd 可读=该退出了。**

结构对比:

```
tcp_socket.c(阻塞,串行):
    accept ──> recv(阻塞在这里,别的客户端进不来) ──> send ──> close ──> 退出

本文目标(事件驱动,并发):
                       ┌────────────────────────────────┐
                       │          epoll_wait            │
                       └───┬──────┬─────────┬───────┬───┘
        listen_fd 可读 ────┘      │         │       └──── signal_fd 可读
        (accept 循环收新连接)     │         └── timer_fd 可读     (优雅退出)
                                  │             (扫描踢超时连接)
                        client_fd 可读/可写
                        (读缓冲累积→拆帧→处理→写缓冲→flush)
```

这个改造要过五关,每一关都有教科书不细讲、但线上必踩的坑:

| 关卡 | 核心问题 | 对应章节 |
|------|---------|---------|
| 非阻塞化 | 阻塞 read/accept 会卡死整个事件循环 | 第 2 章 |
| 触发模式 | ET 不读干净会永久丢事件 | 第 3 章 |
| 新连接 | ET 下 accept 一次会漏连接 | 第 4 章 |
| 写方向 | EPOLLOUT 常驻注册会烧 100% CPU | 第 5 章 |
| 字节流 | TCP 没有"消息"概念,必须自己分帧 | 第 6 章 |

---

## 2. 非阻塞 I/O:epoll 服务器的第一块地基

### 2.1 为什么所有 fd 都必须 O_NONBLOCK

epoll 的角色是**通知者**,不是**保证者**。`epoll_wait` 说"fd 可读"只表示*通知产生那一刻*内核缓冲区有数据,不承诺你去读的时候数据还在、更不承诺你能读多少。三个真实场景说明为什么阻塞 fd 会毁掉事件循环:

**场景一:虚假唤醒。** 内核可能因为校验和错误丢弃已经通知过的数据包(man 手册 select 的 BUGS 一节明确写了这种可能),或者多进程共享 listen fd 时连接被兄弟进程抢走。你收到"可读"通知去调阻塞 `read`,数据却没了——整个事件循环卡死在这一个 `read` 上,其余几百个连接全部失去响应。

**场景二:ET 模式的硬性要求。** 第 3 章会讲,ET 模式要求循环读到 `EAGAIN` 才能停。阻塞 fd 读干净之后再读一次不会返回 `EAGAIN`,而是直接睡过去——循环的终止条件根本不存在。所以 **ET 必须配非阻塞 fd,这不是风格问题,是正确性问题**。

**场景三:写方向同样致命。** 对端接收慢、TCP 发送缓冲区满时,阻塞 `send` 会一直睡到缓冲区腾出空间。一个慢客户端就能拖死整个服务。

结论:**事件循环里的每一个 fd——listen fd、client fd、乃至 timerfd/signalfd——都必须非阻塞**。你在 event_loop.c 里其实已经这么做了(`TFD_NONBLOCK`/`SFD_NONBLOCK`),现在把这个纪律推广到 socket。

### 2.2 三种设置方式

```c
#include <fcntl.h>

/*
 * 方式一: fcntl 把已有 fd 改成非阻塞(通用, 任何 fd 都行)
 * 注意必须先 F_GETFL 再"或"上 O_NONBLOCK, 直接 F_SETFL O_NONBLOCK
 * 会把其他标志(如 O_APPEND)冲掉
 */
static int set_nonblock(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);      /* 取当前文件状态标志 */
    if (flags == -1) {
        return -1;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);  /* 追加非阻塞标志 */
}

/* 方式二: 创建 socket 时直接带上标志(少一次系统调用, 推荐) */
int lfd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);

/* 方式三: accept4 让新连接一出生就是非阻塞(POSIX accept 没有这个能力) */
int cfd = accept4(lfd, (struct sockaddr *)&peer, &len,
                  SOCK_NONBLOCK | SOCK_CLOEXEC);
```

> **细节**:`accept` 得到的新 fd **不继承** listen fd 的 `O_NONBLOCK` 标志(Linux 行为;BSD 系继承)。所以要么每个新 fd 手动 `set_nonblock`,要么直接用 `accept4`。跨平台代码常两者都做。

非阻塞之后,`read`/`write`/`accept`/`connect` 的返回值语义多了一种:**`-1` 且 `errno == EAGAIN`(等价 `EWOULDBLOCK`)= "现在没有数据/没有空间,别等,回事件循环去"**。它不是错误,是事件驱动编程的正常分支——这是从阻塞思维切换过来时最需要内化的一点。

### 2.3 非阻塞 connect(客户端侧)

服务器要主动连别的服务(比如板端回连上位机)时,阻塞 `connect` 在网络差的情况下会卡住几十秒(直到内核 SYN 重传超时)。非阻塞 connect 的标准三步:

```c
/*
 * 非阻塞 connect 标准流程:
 * 1. connect 立刻返回 -1 + EINPROGRESS(三次握手在后台进行)
 * 2. 把 fd 注册进 epoll 关注 EPOLLOUT, 握手完成(成功或失败)时触发可写
 * 3. 关键: 可写 != 成功! 必须用 getsockopt(SO_ERROR) 拿真正结果
 */
int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);

int r = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
if (r == 0) {
    /* 立刻成功: 连本机回环时常见 */
} else if (errno == EINPROGRESS) {
    /* 正在握手: 注册 EPOLLOUT, 回到事件循环 */
    struct epoll_event ev = { .events = EPOLLOUT, .data.fd = fd };
    epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);
} else {
    /* 立刻失败: 比如地址族错误 */
}

/* ... 事件循环里收到该 fd 的 EPOLLOUT 后: ... */
int err = 0;
socklen_t elen = sizeof(err);
if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &elen) == -1 || err != 0) {
    /* 连接失败, err 就是失败原因(如 ECONNREFUSED、ETIMEDOUT) */
    close(fd);
} else {
    /* 连接成功: 改注册 EPOLLIN, 开始正常收发 */
}
```

为什么"可写"不等于"成功"?因为 connect 失败(比如对端回 RST)时 fd 同样变为可写(往往还带 EPOLLERR)。`SO_ERROR` 是唯一权威判据,并且**读取一次后内核会把它清零**。

### 2.4 常见坑与排错表

| 坑 | 现象 | 排错/修正 |
|----|------|-----------|
| `F_SETFL` 时没先 `F_GETFL` | O_APPEND 等标志莫名丢失 | 永远 `flags | O_NONBLOCK` 回写 |
| 忘了 accept 出的 fd 不继承非阻塞 | 单个慢客户端卡死循环,strace 看到阻塞在 read | 用 `accept4(..., SOCK_NONBLOCK)` |
| 把 EAGAIN 当错误关连接 | 客户端莫名被踢,日志一堆 "Resource temporarily unavailable" | EAGAIN/EWOULDBLOCK/EINTR 单独分支 |
| 非阻塞 connect 后只看可写就认为成功 | "连上了"但一发数据就 EPIPE | 必查 `getsockopt(SO_ERROR)` |
| 忘记 SOCK_CLOEXEC | fork+exec 出的子进程泄漏持有端口,服务重启 bind 失败 | 所有 socket/accept4 都带 CLOEXEC |

---

## 3. LT 与 ET:一字之差,两套写法

### 3.1 精确语义(面试高频)

用"水位"模型可以把两种模式说得毫无歧义。把内核接收缓冲区想成水缸:

- **LT(Level-Triggered,水平触发,默认)**:**只要缸里有水,每次 `epoll_wait` 都报告**。它报告的是*状态*(state):"现在可读"。你这次只舀一瓢,下次 epoll_wait 还会喊你,数据不会被"忘掉"。
- **ET(Edge-Triggered,边缘触发,需显式 `EPOLLET`)**:**只在水位发生变化(新数据到达)的那一刻报告一次**。它报告的是*事件*(edge):"刚才来水了"。如果你只舀一瓢就走,剩下的水**不会**再触发通知——除非又来了新水。

写方向对偶:LT 下只要发送缓冲区**有空间**就持续报告可写(所以几乎永远在报告);ET 下只在发送缓冲区**从满变为不满**的那一刻报告一次。

由此推出两条铁律:

1. **ET 读必须循环到 `EAGAIN`**。假设对端一口气发来 10KB,你只读了 1KB 就返回事件循环:剩下 9KB 静静躺在内核缓冲区,epoll 不会再提醒你。如果对端在等你的回应才发下一条(请求-响应协议),双方互相等待,这个连接就**永久饿死**了——没有报错、没有断开,就是没反应,是线上最难排查的一类事故。
2. **ET 必须配非阻塞 fd**(第 2 章已证:阻塞 fd 上"读到 EAGAIN"这个终止条件不存在)。

### 3.2 两种模式的读循环对照

```c
/* ---------- LT 模式读法: 可以只读一次, 读不完下轮接着来 ---------- */
ssize_t n = recv(fd, buf, sizeof(buf), 0);
if (n > 0) {
    consume(buf, n);              /* 处理这一批, 没读完 epoll 下轮会再通知 */
} else if (n == 0) {
    close_conn(fd);               /* 对端关闭 */
} else if (errno != EINTR && errno != EAGAIN) {
    close_conn(fd);               /* 真错误 */
}

/* ---------- ET 模式读法: 必须榨干内核缓冲区 ---------- */
for (;;) {
    ssize_t n = recv(fd, buf, sizeof(buf), 0);
    if (n > 0) {
        consume(buf, n);
        continue;                 /* 还可能有, 继续读 */
    }
    if (n == 0) {                 /* 对端关闭 */
        close_conn(fd);
        break;
    }
    if (errno == EINTR)  continue;    /* 被信号打断, 重试 */
    if (errno == EAGAIN) break;       /* 读干了! ET 唯一合法的收工点 */
    close_conn(fd);                   /* 其他 errno: 真错误 */
    break;
}
```

> **ET 循环的公平性问题**:如果某个连接持续灌入海量数据,上面的 `for(;;)` 会在这一个连接上打转,饿着其他连接。生产级做法是设置单次配额(比如最多读 16 次或 256KB),没读完就把该连接挂到"待续列表",下轮事件循环继续——muduo、libevent 内部都有类似机制。本文示例为简洁不做配额,但你要知道这个坑。

### 3.3 该选哪个?

| 维度 | LT | ET |
|------|----|----|
| 编程难度 | 低,漏读不丢数据 | 高,必须读到 EAGAIN |
| 系统调用次数 | 可能多次 epoll_wait 重复报告同一事件 | 每个事件只报一次,syscall 更少 |
| EPOLLOUT 管理 | 必须"要写才注册,写完就取消",否则busy-loop | 可以常驻注册(只在边缘触发),但仍推荐按需 |
| 典型使用者 | Redis(LT)、libevent 默认 | nginx、muduo |

务实结论:**吞吐瓶颈到来之前,LT 足够好**;ET 的收益是减少 epoll_wait 的重复唤醒,代价是所有读写路径的正确性负担。本文完整示例用 ET——因为面试和阅读 nginx 源码都绕不开它,学会 ET 就自动会 LT。

### 3.4 EPOLLONESHOT:多线程共享 epoll 的安全阀

`EPOLLONESHOT` 让 fd **触发一次事件后自动"缴械"**:fd 还挂在 epoll 的红黑树上,但不再上报任何事件,直到你用 `EPOLL_CTL_MOD` 重新武装它。

它解决的问题:多个工作线程调用同一个 epoll fd 的 `epoll_wait`(或者线程 A 还在处理 fd 的上一个事件,新数据又到了),同一个连接的数据可能被两个线程同时处理,顺序错乱。ET 也挡不住这个——ET 只保证"一个事件报一次",不保证"处理完之前不报新事件"。

```c
/* 注册: 事件触发一次后 fd 自动静默 */
struct epoll_event ev = {
    .events = EPOLLIN | EPOLLET | EPOLLONESHOT,
    .data.ptr = conn,
};
epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);

/* 工作线程处理完这一批数据后, 必须重新武装, 否则该连接从此失联 */
ev.events = EPOLLIN | EPOLLET | EPOLLONESHOT;
epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &ev);
```

> 单线程事件循环(本文模型)不需要 EPOLLONESHOT;第 11 章的 one loop per thread 模型因为"一个连接固定属于一个线程"也不需要。它主要出现在"多个线程抢同一个 epoll"的老式设计里——面试常问,实际新代码里建议用架构(每线程独立 epoll)而不是 ONESHOT 去解决竞争。

### 3.5 常见坑与排错表

| 坑 | 现象 | 排错/修正 |
|----|------|-----------|
| ET 只读一次不循环 | 连接"卡住不响应",无报错;strace 显示再无该 fd 的 read | 循环读到 EAGAIN |
| ET + 阻塞 fd | 事件循环随机整体卡死 | ET 必须非阻塞 |
| 一个连接读循环不设上限 | 大流量连接饿死其他连接,延迟毛刺 | 单轮配额 + 待续列表 |
| ONESHOT 忘记重新武装 | 连接处理完第一批数据后永久失联 | 处理完必 `EPOLL_CTL_MOD` |
| 以为 ET 下事件会合并丢失而恐慌性重复注册 | 无谓的 epoll_ctl 开销 | 新数据到达必产生新边缘,读干净就不会丢 |

---

## 4. accept 也是事件:监听 socket、惊群与 SO_REUSEPORT

### 4.1 监听 socket 进 epoll

listen fd 的"可读"含义特殊:**全连接队列(accept queue)非空,即有握手完成的连接等着被 accept**。把它当成一种普通事件源注册进 epoll,事件循环就获得了接纳新连接的能力。

### 4.2 ET 下漏 accept 的坑(经典事故)

假设两个客户端**几乎同时**完成三次握手,全连接队列里瞬间有 2 个连接,epoll(ET)只产生**一次**边缘事件。如果你的处理代码只调一次 `accept`:

- 第 1 个连接被取走;
- 第 2 个连接留在队列里——**队列状态是"非空→非空",没有新的边缘**,epoll 不会再通知;
- 直到下一个新客户端连入制造新边缘,第 2 个连接才被顺带取出。如果再也没有新连接,它就永远挂在队列里,客户端侧表现为"connect 成功了但服务器不理我"(握手是内核完成的,不需要 accept 参与!)。

所以 ET 下 accept 必须循环到 `EAGAIN`,和读数据一个道理:

```c
/*
 * on_accept - ET 模式下必须把全连接队列取空
 * 就算用 LT, 这样写也能减少 epoll_wait 唤醒次数, 没有坏处
 */
static void on_accept(int listen_fd, int epoll_fd)
{
    for (;;) {
        struct sockaddr_in peer;
        socklen_t plen = sizeof(peer);

        /* accept4: 新连接直接带非阻塞 + CLOEXEC 出生 */
        int cfd = accept4(listen_fd, (struct sockaddr *)&peer, &plen,
                          SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (cfd == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;                  /* 队列取空, 正常收工 */
            }
            if (errno == EINTR) {
                continue;               /* 被信号打断, 重试 */
            }
            if (errno == EMFILE || errno == ENFILE) {
                /* fd 耗尽: 见 4.4 节的"备用 fd"技巧 */
                fprintf(stderr, "fd exhausted: %s\n", strerror(errno));
                break;
            }
            /* ECONNABORTED 等: 对端握手后立刻 RST, 忽略继续收下一个 */
            perror("accept4");
            break;
        }

        register_new_client(epoll_fd, cfd, &peer);   /* 建连接对象, 注册 EPOLLIN */
    }
}
```

### 4.3 惊群问题与 SO_REUSEPORT(面试高频)

**惊群(thundering herd)**:多个进程/线程等待同一个事件,事件到来时全部被唤醒,却只有一个能抢到活干,其余空转一圈再睡——白白浪费调度和缓存。

网络服务器语境下有两代惊群:

1. **accept 惊群**:多进程阻塞在同一个 listen fd 的 `accept` 上。Linux 2.6 内核已在等待队列上用 `WQ_FLAG_EXCLUSIVE` 修复:一个连接只唤醒一个进程。**这代问题已经历史化了**。
2. **epoll 惊群**:多个进程各自建 epoll 实例,都注册同一个 listen fd(nginx 多 worker 的场景)。新连接到来时**所有 epoll 实例都会报告可读**——因为内核不知道哪个进程会去 accept,只能全通知。这代问题的解法有三:
   - **应用层互斥锁**:nginx 早期的 `accept_mutex`,拿到锁的 worker 才注册 listen fd;
   - **EPOLLEXCLUSIVE**(内核 4.5+):注册时带此标志,内核只唤醒一个(至少一个)等待者;
   - **SO_REUSEPORT**(内核 3.9+,推荐):根本性解法,见下。

**SO_REUSEPORT** 允许多个 socket 绑定**完全相同的 IP:端口**,内核对新连接按四元组哈希,**在多个 listen socket 之间做负载均衡**:

```c
int on = 1;
setsockopt(lfd, SOL_SOCKET, SO_REUSEPORT, &on, sizeof(on));
/* 每个 worker 进程各自 socket+bind+listen 同一个端口, 互不共享 fd */
```

每个 worker 有**自己独立的 listen fd 和全连接队列**,一个连接只会出现在一个队列里——惊群从"被修复"变成了"根本不存在",还顺带获得了内核级负载均衡。nginx 1.9.1+ 的 `listen ... reuseport` 就是它。

与你在 tcp_socket.c 里用过的 `SO_REUSEADDR` 区分清楚:

| | SO_REUSEADDR | SO_REUSEPORT |
|---|---|---|
| 解决什么 | 重启时端口处于 TIME_WAIT 导致 bind 失败 | 多进程绑同一端口 + 内核负载均衡 |
| 生效条件 | 单进程即受益 | 所有绑定者都必须设置(且同一 UID) |
| 典型用途 | 几乎所有服务器的标配 | 多 worker 高性能服务器 |

### 4.4 backlog 与 EMFILE 两个细节

**listen 的 backlog**:tcp_socket.c 里写的 `listen(fd, 4)` 在并发场景太小了。backlog 限制**全连接队列**长度,且会被内核参数 `net.core.somaxconn` 截断(老内核默认 128)。队列满后新完成握手的连接会被丢弃或回 RST(取决于 `tcp_abort_on_overflow`),客户端表现为超时或 connection reset。服务器代码写 `listen(fd, SOMAXCONN)`,再按需调内核参数。

**EMFILE(进程 fd 耗尽)的优雅处理**:fd 用光时 accept 失败,但连接**还在队列里**,LT 模式下 epoll 会不停报告可读,循环空转。经典技巧——**预留一个备用 fd**:

```c
/* 启动时先占一个坑 */
int idle_fd = open("/dev/null", O_RDONLY | O_CLOEXEC);

/* accept 返回 EMFILE 时: 释放坑位 -> 接进来 -> 立刻关掉 -> 再占回坑位 */
close(idle_fd);
int cfd = accept(listen_fd, NULL, NULL);
if (cfd >= 0) close(cfd);            /* 对客户端: 连接被立即关闭, 明确失败 */
idle_fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
```

这样把"无限空转"变成"礼貌地拒绝",客户端能快速失败重试而不是傻等。

### 4.5 常见坑与排错表

| 坑 | 现象 | 排错/修正 |
|----|------|-----------|
| ET 下 accept 只调一次 | 偶发"客户端连上了但没人理",压力越大越明显 | accept 循环到 EAGAIN |
| backlog 太小 | 高并发下客户端 connect 超时/被 RST | `listen(fd, SOMAXCONN)` + 调 somaxconn;`ss -lnt` 看 Recv-Q 是否顶到 Send-Q |
| EMFILE 后不处理 | CPU 100%(LT 空转)或连接永远挂着 | 备用 fd 技巧;`ulimit -n` 调大 |
| 误以为 accept 参与握手 | 以为"没 accept 客户端就连不上" | 握手由内核完成,accept 只是从队列取结果 |
| 多进程 epoll 监听同一 listen fd 未做互斥 | 惊群,负载不均 | SO_REUSEPORT / EPOLLEXCLUSIVE |

---

## 5. 每连接状态管理:连接结构体与 EPOLLOUT 的正确用法

### 5.1 为什么必须有连接结构体

阻塞式单连接程序里,"这个连接读到哪了"隐含在调用栈里(局部变量 buffer、循环位置)。事件驱动把调用栈打碎了:每次事件只处理一小步,处理到一半的状态必须**显式保存**在堆上的结构体里,下次事件来时接着干。这是从阻塞式转到事件驱动最本质的思维转换:**调用栈状态 → 堆上状态机**。

每个连接最少需要:

```c
/*
 * struct conn - 每连接状态(本文核心数据结构)
 *
 * 为什么读写都要用户态缓冲:
 *   读缓冲 rbuf: TCP 是字节流, 一帧数据可能分多次到达(半包), 也可能
 *               多帧挤在一次到达(粘包)。没读够一帧时, 已到的字节必须
 *               攒在这里等下一波。—— 详见第 6 章
 *   写缓冲 wbuf: 非阻塞 send 可能只送出一部分(内核发送缓冲满)。剩下
 *               的字节不能丢, 攒在这里等 EPOLLOUT 再续传。
 */
struct conn {
    int             fd;
    enum conn_type  type;          /* CT_LISTEN/CT_TIMER/CT_SIGNAL/CT_CLIENT */
    int             closing;       /* 已标记关闭, 本轮事件中忽略它(见 7.4) */
    int             epollout_on;   /* 当前是否注册了 EPOLLOUT(避免重复 epoll_ctl) */

    uint8_t         rbuf[READ_BUF_SIZE];   /* 读缓冲: 累积未成帧的字节 */
    size_t          rlen;                  /* 读缓冲已用字节数 */
    uint8_t         wbuf[WRITE_BUF_SIZE];  /* 写缓冲: 未送出的字节 */
    size_t          wlen;                  /* 写缓冲已用字节数 */

    time_t          last_active;   /* 最后活跃时间, 供超时扫描(第 7 章) */
    struct conn    *prev, *next;   /* 客户端双向链表, 供超时遍历 */
};
```

结构体指针放进 `epoll_event.data.ptr`——注意 `data` 是 union,`fd`/`u32`/`ptr` 只能选一个用。event_loop.c 用的 `u32` 标记法在多连接场景不够用了(需要携带整个状态),统一升级为 `ptr`:连 listen fd、timerfd、signalfd 也各自包一个 `struct conn`(只用 `fd`/`type` 字段),事件循环里 `switch (c->type)` 分发,代码非常整齐。

> **内存布局提示**:把大数组放结构体末尾、热字段(fd/type/wlen/rlen)放开头,一个缓存行就能装下事件分发要摸的所有字段。生产代码读写缓冲通常用动态增长的 buffer 或缓冲链,本文用定长数组换取代码简洁,并在写满时断开连接(简化版背压,见 5.3)。

### 5.2 EPOLLOUT 的正确用法(反模式点名)

**反模式(错误示范,新手重灾区)**:

```c
/* 错误!!! 注册连接时就把 EPOLLOUT 挂上并且永远不摘 */
ev.events = EPOLLIN | EPOLLOUT;      /* <-- LT 模式下这是性能自杀 */
epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);
```

为什么错:LT 模式下,只要内核发送缓冲区**有空间**就报告可写——而发送缓冲区在绝大多数时间都有空间!于是 `epoll_wait` 每次都立刻带着一堆"可写"事件返回,你却无数据可写,空转一圈再进 `epoll_wait`,又立刻返回…… **CPU 直冲 100%,服务却什么也没多干**。用 `top` 看见事件循环进程满载但吞吐不涨,九成是这个问题。

**正确姿势——"按需关注"三步曲**:

1. 有数据要发时,**先直接 send**(大概率一次成功,根本不需要 epoll 参与);
2. send 没送完(返回 EAGAIN 或部分成功)→ 剩余字节进写缓冲,**这时才注册 EPOLLOUT**;
3. EPOLLOUT 触发后续传写缓冲,**缓冲清空立刻取消 EPOLLOUT**。

```c
/*
 * conn_sync_events - 让 epoll 关注列表与写缓冲状态保持一致
 * 写缓冲非空 <=> 关注 EPOLLOUT。epollout_on 记住当前状态, 避免每次
 * 都调 epoll_ctl(系统调用不便宜)。
 */
static void conn_sync_events(struct conn *c)
{
    int want = (c->wlen > 0);
    if (want == c->epollout_on) {
        return;                              /* 状态没变, 不折腾内核 */
    }
    struct epoll_event ev = {
        .events = EPOLLIN | EPOLLRDHUP | EPOLLET | (want ? EPOLLOUT : 0),
        .data.ptr = c,
    };
    if (epoll_ctl(g_epoll_fd, EPOLL_CTL_MOD, c->fd, &ev) == 0) {
        c->epollout_on = want;
    }
}

/*
 * conn_flush - 尽力把写缓冲送出去
 * 返回 0=正常(可能没写完, 剩余部分等 EPOLLOUT), -1=连接坏了该关闭
 */
static int conn_flush(struct conn *c)
{
    size_t off = 0;
    while (off < c->wlen) {
        /* MSG_NOSIGNAL: 对端已关闭时返回 EPIPE 而不是发 SIGPIPE(第 8 章) */
        ssize_t n = send(c->fd, c->wbuf + off, c->wlen - off, MSG_NOSIGNAL);
        if (n > 0) {
            off += (size_t)n;
            continue;
        }
        if (n == -1 && errno == EINTR) {
            continue;                        /* 信号打断, 重试 */
        }
        if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;                           /* 内核发送缓冲满: 停手, 等 EPOLLOUT */
        }
        return -1;                           /* EPIPE/ECONNRESET 等: 连接报废 */
    }
    /* 把没送出的字节挪到缓冲头部(简单线性缓冲; 生产可用环形缓冲免搬移) */
    if (off > 0 && off < c->wlen) {
        memmove(c->wbuf, c->wbuf + off, c->wlen - off);
    }
    c->wlen -= off;
    conn_sync_events(c);                     /* 写完->摘掉EPOLLOUT; 没写完->挂上 */
    return 0;
}
```

发送入口则是"先写缓冲、立刻 flush":

```c
/* 应用层想发数据时: 追加进写缓冲, 然后立刻尝试冲刷 */
static int conn_send(struct conn *c, const void *data, size_t len)
{
    if (WRITE_BUF_SIZE - c->wlen < len) {
        /*
         * 写缓冲满 = 对端消费太慢(或恶意不读)。本文简化策略: 断开。
         * 生产级选择: ①水位回调暂停读该连接的请求(背压) ②丢弃低优先级
         * 数据 ③动态扩容+上限。无上限扩容等于把自己 OOM 的权力交给对端!
         */
        return -1;
    }
    memcpy(c->wbuf + c->wlen, data, len);
    c->wlen += len;
    return conn_flush(c);
}
```

### 5.3 背压(back-pressure)意识

写缓冲的本质是**替消费慢的对端暂存数据**,它必须有上限。上限打满说明生产速度 > 对端消费速度,此时只有三种诚实的选择:阻断生产(停止读取该连接的新请求)、丢数据、断连接。任何"无限缓冲"方案都只是把崩溃推迟到 OOM。面试聊到"写缓冲怎么设计"时,主动说出"高低水位回调"(muduo 的 HighWaterMarkCallback)是重要加分项。

### 5.4 常见坑与排错表

| 坑 | 现象 | 排错/修正 |
|----|------|-----------|
| EPOLLOUT 常驻注册(LT) | 空载 CPU 100%,strace 看 epoll_wait 疯狂返回 | 写不完才注册,写完就取消 |
| 有数据就直接注册 EPOLLOUT 等通知再写 | 每次发送多绕一圈事件循环,延迟翻倍 | 先直接 send,失败的部分才走 EPOLLOUT |
| send 部分成功当成全成功 | 数据丢失/协议错乱,对端解析出错 | 检查返回值,剩余进写缓冲 |
| 写缓冲无上限 | 慢客户端拖到服务 OOM | 设上限+背压策略 |
| epoll_ctl MOD 无脑每次都调 | 高 QPS 下 syscall 开销明显 | 记录当前注册状态,变化才 MOD |
| 多个事件源共用 data union 混用 fd 和 ptr | 解引用垃圾指针崩溃 | 全体统一用 ptr(包壳结构体) |

---

## 6. TCP 分帧:长度前缀协议完整实现

> 本章是全文核心。"TCP 是字节流、没有消息边界"这句话你的自测卷已经背过多次,现在把它变成能跑的代码。

### 6.1 粘包与半包:根本原因

TCP 对应用层承诺的是**有序可靠的字节流**,仅此而已。你调三次 `send` 发三条消息,内核可能合并成一个报文段发出(Nagle 算法、发送缓冲攒批);对端一次 `recv` 可能收到 1.5 条消息(**粘包**),也可能只收到半条(**半包**——MSS 分段、接收缓冲恰好只到了一部分)。

```
发送方三次 send:      [AAAA]  [BBBB]  [CCCC]
到达接收方的可能形态:  [AAAABB] [BBC] [CCC]      <- recv 的切割点完全随机
```

所以**"一次 recv = 一条消息"在任何时刻都是错的假设**,哪怕局域网测试时它碰巧总是对的——这正是这类 bug 上线才爆发的原因。应用层必须自带"从字节流恢复消息边界"的规则,即**分帧(framing)**。三种主流方案:

| 方案 | 例子 | 优缺点 |
|------|------|--------|
| 定长帧 | 早期行情协议 | 最简单;浪费带宽,不灵活 |
| 分隔符 | HTTP 头(\r\n)、Redis 协议 | 文本友好;载荷里出现分隔符要转义,扫描成本 O(n) |
| **长度前缀** | 几乎所有二进制 RPC(gRPC 帧、Thrift) | 定位 O(1),载荷任意二进制;需处理字节序——**本文实现这种** |

### 6.2 协议定义

```
帧格式(网络字节序 = 大端):

  +--------------------+--------+---------------------+
  | body_len (4B, BE)  | type   | payload             |
  |  = 1 + payload长度 | (1B)   | (body_len - 1 字节) |
  +--------------------+--------+---------------------+

  type: 0x01 = ECHO 请求(服务器原样回 ECHO)
        0x02 = PING 心跳 (服务器回 PONG, payload 为空)
        0x03 = PONG 心跳应答

约束: 1 <= body_len <= 1 + 16384 (16KB 载荷上限)
```

两个设计决定的理由:

- **为什么大端(网络字节序)**:和 IP/TCP 头保持一致的行业惯例;更重要的是**显式规定字节序**,让 x86(小端)主机和某些大端嵌入式平台互通。发送端 `htonl`,接收端 `ntohl`,两端各自做主机序转换,永不裸传内存。
- **为什么必须限制最大帧长**:长度字段来自网络,是**攻击面**。恶意方发一个 `body_len = 0xFFFFFFFF` 的头,不设防的服务器会:①按长度 malloc → 内存耗尽;②或者傻等 4GB 数据到齐 → 缓冲区被单连接占满。**任何来自网络的长度/数量字段,使用前必须验证上下界**——这是网络编程的安全铁律,同样适用于你以后读驱动 ioctl 用户指针参数的场景。

### 6.3 接收侧:累积-判断-消费循环

核心思想:**recv 只管往读缓冲尾部追加字节;解析器只管从缓冲头部"能凑齐几帧就吃掉几帧";两者通过 `rlen` 解耦**。半包=攒着不动,粘包=循环多吃几口,天然都处理了。

```c
/*
 * consume_frames - 从读缓冲头部尽可能多地解析完整帧
 * 返回 0=正常(可能剩余半帧留在缓冲), -1=协议违规该断开
 *
 * 处理三种局面:
 *   半包(不足4字节头 / 头齐了体不齐): break 留待下次 recv 后再试
 *   粘包(缓冲里挤着多帧):             for 循环一口气吃完
 *   恶意长度:                          直接判死刑断连接
 */
static int consume_frames(struct conn *c)
{
    size_t off = 0;                          /* 本轮已消费到的位置 */

    for (;;) {
        /* 第一步: 帧头都不够 -> 半包, 等下一波数据 */
        if (c->rlen - off < FRAME_HEADER_LEN) {
            break;
        }

        /* 第二步: 取长度。注意两点:
         *  1) memcpy 而不是 *(uint32_t *)指针强转 —— 缓冲区任意偏移处
         *     不保证 4 字节对齐, 强转在 ARM 等平台可能总线错误, 且违反
         *     严格别名规则; memcpy 会被编译器优化成一条加载指令, 零开销。
         *  2) ntohl 把大端转成主机序。 */
        uint32_t body_len;
        memcpy(&body_len, c->rbuf + off, sizeof(body_len));
        body_len = ntohl(body_len);

        /* 第三步: 长度防护 —— 网络来的数字先审后用 */
        if (body_len < 1 || body_len > MAX_FRAME_BODY) {
            fprintf(stderr, "[fd=%d] bad frame length %u, closing\n",
                    c->fd, body_len);
            return -1;
        }

        /* 第四步: 帧体不齐 -> 半包, 等下一波 */
        if (c->rlen - off < FRAME_HEADER_LEN + body_len) {
            break;
        }

        /* 第五步: 完整一帧, 交给业务层 */
        if (handle_frame(c, c->rbuf + off + FRAME_HEADER_LEN, body_len) == -1) {
            return -1;
        }
        off += FRAME_HEADER_LEN + body_len;  /* 前进到下一帧, 继续循环(粘包) */
    }

    /* 把没吃完的残余(最多一个半帧)挪回缓冲头部 */
    if (off > 0) {
        memmove(c->rbuf, c->rbuf + off, c->rlen - off);
        c->rlen -= off;
    }
    return 0;
}
```

> **性能小注**:先用局部 `off` 扫完所有完整帧、最后只做一次 `memmove`,比"每吃一帧搬一次"少大量内存拷贝。更进一步可用环形缓冲或 readv 分散读彻底消除搬移,原理不变。

### 6.4 发送侧:组帧入队

```c
/*
 * queue_frame - 组一帧追加进写缓冲, 然后交给 conn_flush 尽力发送
 * 组帧就是接收的逆操作: 主机序长度 htonl 成大端, 头+类型+载荷依次排好
 */
static int queue_frame(struct conn *c, uint8_t type,
                       const uint8_t *payload, uint32_t payload_len)
{
    uint32_t body_len = 1 + payload_len;               /* 类型字节 + 载荷 */
    size_t   total    = FRAME_HEADER_LEN + body_len;

    if (WRITE_BUF_SIZE - c->wlen < total) {
        fprintf(stderr, "[fd=%d] write buffer full, closing\n", c->fd);
        return -1;                                     /* 简化版背压: 断开 */
    }

    uint32_t be_len = htonl(body_len);                 /* 主机序 -> 大端 */
    memcpy(c->wbuf + c->wlen, &be_len, sizeof(be_len));
    c->wlen += sizeof(be_len);
    c->wbuf[c->wlen++] = type;
    if (payload_len > 0) {
        memcpy(c->wbuf + c->wlen, payload, payload_len);
        c->wlen += payload_len;
    }
    return 0;
}

/*
 * handle_frame - 业务层: 拿到一帧完整消息该干什么
 * body[0] 是类型, 之后是载荷。回显服务器的业务就这么点。
 */
static int handle_frame(struct conn *c, const uint8_t *body, uint32_t body_len)
{
    uint8_t        type        = body[0];
    const uint8_t *payload     = body + 1;
    uint32_t       payload_len = body_len - 1;

    switch (type) {
    case MSG_ECHO:
        return queue_frame(c, MSG_ECHO, payload, payload_len);
    case MSG_PING:
        return queue_frame(c, MSG_PONG, NULL, 0);
    default:
        fprintf(stderr, "[fd=%d] unknown msg type %u\n", c->fd, type);
        return -1;                       /* 未知类型视为协议违规 */
    }
}
```

### 6.5 与 ET 读循环的合体

```c
/*
 * conn_on_readable - 客户端可读事件的完整处理链
 * ET 读循环(榨干内核缓冲) -> 拆帧消费 -> 顺手冲刷应答
 */
static int conn_on_readable(struct conn *c)
{
    for (;;) {
        if (c->rlen == READ_BUF_SIZE) {
            /* 读缓冲满还拼不出一帧? 由于协议限制单帧 <= 16KB+5 而缓冲 64KB,
             * 正常对端到不了这里 —— 到了就是协议违规, 断开 */
            if (consume_frames(c) == -1 || c->rlen == READ_BUF_SIZE) {
                return -1;
            }
        }
        ssize_t n = recv(c->fd, c->rbuf + c->rlen, READ_BUF_SIZE - c->rlen, 0);
        if (n > 0) {
            c->rlen += (size_t)n;
            c->last_active = time(NULL);         /* 有数据 = 活着, 刷新时间戳 */
            continue;
        }
        if (n == 0) {
            return -1;                           /* 对端发 FIN: 读到 EOF */
        }
        if (errno == EINTR)  continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) break;   /* ET 收工点 */
        return -1;                               /* 真错误 */
    }
    if (consume_frames(c) == -1) {
        return -1;
    }
    return conn_flush(c);   /* 应答直接尝试发出, 发不完的部分自动挂 EPOLLOUT */
}
```

### 6.6 常见坑与排错表

| 坑 | 现象 | 排错/修正 |
|----|------|-----------|
| 假设一次 recv 收到整帧 | 局域网测试全对,上线偶发解析错乱 | 累积缓冲 + 状态机消费,永不假设边界 |
| 长度字段不做上限检查 | 一个恶意包打挂服务(OOM/缓冲占满) | `body_len` 上下界硬校验 |
| 忘记 ntohl/htonl | 同架构测试正常,跨平台(或对 Java 端)长度错得离谱 | 线上跨端联调先抓包看头 4 字节 |
| `*(uint32_t *)(buf+off)` 强转取长度 | x86 上没事,ARM 上偶发 SIGBUS | memcpy 到局部变量再转 |
| 每帧消费后立即 memmove | 大流量下 CPU 花在 memcpy 上 | 攒 off 一次搬移 / 环形缓冲 |
| 半包时误把残余字节丢弃 | 后续所有帧全部错位解析 | 半包必须留在缓冲,只消费完整帧 |
| 用 `recv(fd, &len, 4)` + `recv(fd, body, len)` 两段读 | 半包时第二个 recv 读到下一帧的头,协议错乱 | 统一进缓冲再解析,不做"定向读取" |

---

## 7. 连接生命周期:关闭检测、超时踢除与优雅关闭

### 7.1 对端关闭的三种信号(面试高频)

| 信号 | 需要注册吗 | 触发条件 | 含义与正确处理 |
|------|-----------|---------|----------------|
| `read()/recv() 返回 0` | —(读出来的) | 对端发来 FIN 且缓冲数据已读完 | 对端**关闭了写方向**(可能只是 shutdown(WR) 半关闭!)。协议允许的话你还可以继续发;回显服务器直接进入关闭流程 |
| `EPOLLRDHUP` | **要显式注册** | 对端 close 或 shutdown(WR) | 和"读到 0"信息等价,但**不用等读到 0 就能感知**。价值:ET 模式下省一次注定返回 0 的 read;以及写缓冲还堵着时也能及时得知对端已不想收 |
| `EPOLLHUP` | 不用,自动上报 | 双向都断(如收到 RST 后、或本端 shutdown RDWR) | 连接已死。注意此时接收缓冲**可能还有未读数据**,严谨做法是读干净再关 |
| `EPOLLERR` | 不用,自动上报 | fd 出错(RST、ICMP 差错等) | 用 `getsockopt(SO_ERROR)` 取具体错误码记日志,然后关闭 |

处理顺序建议:先看 `EPOLLERR/EPOLLHUP`(直接判死),再处理 `EPOLLIN | EPOLLRDHUP`(把数据读完、把 FIN 读出来),最后 `EPOLLOUT`。**收到 RDHUP 不要跳过读**——对端可能"发完一批数据后 shutdown(WR) 等你的应答"(正是 tcp_socket.c 客户端的行为),跳过读会丢掉最后一批数据。

### 7.2 超时踢除:timerfd 扫描

死连接(客户端断电、网线拔了、NAT 表项过期)不会产生任何事件——TCP 是"沉默的死亡",没有心跳的话双方都发数据前谁也发现不了。所以长连接服务必备两件套:

1. **应用层心跳**:客户端定期发 PING,服务器回 PONG(比 TCP keepalive 好:粒度可控、能穿透应用层故障——进程 hang 住时内核还会替它回 keepalive ACK,应用层心跳就骗不了);
2. **服务端超时扫描**:每个连接记 `last_active`,timerfd 定期(本文 5 秒)扫一遍,超过阈值(本文 30 秒)的踢掉。

```c
/*
 * on_timer - timerfd 到期: 扫描所有客户端, 踢掉超时者
 * 连接挂在双向链表上, O(n) 扫描。连接数上万时可换时间轮/最小堆,
 * 把"到期检查"从 O(n) 降到 O(1)/O(log n) —— 面试可提。
 */
static void on_timer(struct conn *timer)
{
    uint64_t exp;
    /* 非阻塞 timerfd: 把到期计数读干(值是几不重要, 反正都要全量扫) */
    while (read(timer->fd, &exp, sizeof(exp)) == (ssize_t)sizeof(exp)) {
    }

    time_t now = time(NULL);
    struct conn *c = g_clients;
    while (c != NULL) {
        struct conn *next = c->next;   /* 先存 next: conn_kill 会拆链表 */
        if (now - c->last_active > IDLE_TIMEOUT_SEC) {
            printf("[server] fd=%d idle %lds, kicked\n",
                   c->fd, (long)(now - c->last_active));
            conn_kill(c);
        }
        c = next;
    }
}
```

### 7.3 优雅关闭与 SO_LINGER

**close 与 shutdown 的本质区别**:`close` 减少 fd 引用计数,减到 0 才触发连接关闭流程;`shutdown` **不管引用计数**,直接对连接本身动手,还能只关一个方向(这也是 fork 场景下 close 不生效、必须 shutdown 的原因)。

**优雅关闭四步**(想确保对端收全数据时):

```
1. 本端发完所有数据
2. shutdown(fd, SHUT_WR)          -> 发 FIN, 告诉对端"我说完了"
3. 继续 read 直到返回 0            -> 等对端也说完(收到它的 FIN)
4. close(fd)                       -> 释放 fd
```

**SO_LINGER 三种形态**(面试常问):

| 配置 | close 行为 |
|------|-----------|
| 不设置(默认) | close 立即返回;内核后台尽力把发送缓冲发完,再正常四次挥手,主动方进 TIME_WAIT |
| `l_onoff=1, l_linger=0` | **丢弃发送缓冲,直接发 RST**,不进 TIME_WAIT。用途:压测工具快速回收端口、踢恶意连接。代价:对端收到 "connection reset",未达数据永久丢失 |
| `l_onoff=1, l_linger=N` | close **阻塞**直到数据发完+FIN 被确认,或 N 秒超时。注意:非阻塞 fd 上 close 不会阻塞而是返回 EWOULDBLOCK——**和事件循环八字不合,别用** |

事件循环里的务实策略:想优雅就走"shutdown→读到 0→close"状态机;想立刻踢人就直接 close(默认行为已经会尽力送完缓冲);`l_linger=0` 的 RST 大招只对确认恶意的连接用。

### 7.4 同一轮事件里的"僵尸指针"问题(重要且隐蔽)

`epoll_wait` 一次返回一批事件。如果处理事件 A 时(比如 timer 扫描)把连接 B 关了、`free` 了它的 conn,而 B 的事件恰好也在本批数组里排在后面——接下来就会解引用已释放的指针,典型的 **use-after-free**,而且只在"B 恰好同轮有事件"时才崩,极难复现。

标准解法:**延迟销毁(deferred close)**。"杀死"连接时只做三件事:从 epoll 摘除、从业务链表摘除、挂到"死亡名单";真正的 `close+free` 放到**本轮事件全部处理完之后**。事件循环里对每个事件先查 `closing` 标志,已判死的直接跳过。完整代码见第 9 章的 `conn_kill`/`reap_dead`。

### 7.5 常见坑与排错表

| 坑 | 现象 | 排错/修正 |
|----|------|-----------|
| 把 read==0 当错误打 ERROR 日志 | 日志被正常断开刷屏 | 读到 0 是正常挥手,INFO 级 |
| 收到 EPOLLRDHUP 直接关连接不读 | 对端半关闭前最后一批数据丢失 | 先读干净再关 |
| 没有超时机制 | 死连接堆积,fd 缓慢泄漏,几天后 EMFILE | timerfd 扫描 + 应用层心跳 |
| 只依赖 TCP keepalive | 默认 2 小时才探测;应用 hang 检测不出 | 应用层心跳为主,keepalive 兜底 |
| 事件批内 close+free 其他连接 | 偶发段错误,valgrind 报 use-after-free | 延迟销毁模式 |
| 非阻塞 fd + SO_LINGER 阻塞挡数据 | close 返回 EWOULDBLOCK,数据没送完 | 用 shutdown 状态机替代 |

---

## 8. SIGPIPE 处理策略汇总

**问题根源**:对端关闭(或崩溃回 RST)后,你**第一次** write 返回成功(数据进了发送缓冲,随后被 RST 打回),**第二次** write 时内核发现连接已收到 RST——默认行为不是返回错误,而是向进程发 `SIGPIPE`,而 `SIGPIPE` 的默认处置是**终止进程**。一个客户端异常断开就能弄死整个服务器,必须处理。

四种策略与适用场景:

```c
/* 策略一: 全局忽略(多数服务器的标配, 一行解决) */
signal(SIGPIPE, SIG_IGN);
/* 之后 write 对已断连接返回 -1 + errno=EPIPE, 走正常错误处理关连接 */

/* 策略二: 逐次抑制 —— 只对 socket send 有效, write 用不了 */
send(fd, buf, len, MSG_NOSIGNAL);

/* 策略三: 屏蔽 + signalfd(本文事件循环方案, 与 event_loop.c 一脉相承)
 * SIGPIPE 被屏蔽后不会递送, write 同样返回 EPIPE;
 * 若想观察它, 加进 signalfd 的 mask 即可变成可读事件 */
sigset_t mask;
sigemptyset(&mask);
sigaddset(&mask, SIGPIPE);
sigprocmask(SIG_BLOCK, &mask, NULL);

/* 策略四(库代码): 不能动进程全局信号处置(那是宿主程序的地盘),
 * 只能用 MSG_NOSIGNAL, 或 pthread_sigmask 临时屏蔽再恢复 */
```

注意点:

- `signal(SIGPIPE, SIG_IGN)` 是**进程级**设置,一次生效、全线程共享(信号处置是进程属性,信号屏蔽字才是线程属性);
- 本文完整代码采用 **策略一 + 策略二双保险**:全局 SIG_IGN 兜底,send 处再带 MSG_NOSIGNAL——防止未来有人在别处加了裸 write;
- 被 RST 的连接在 epoll 里通常表现为 `EPOLLERR | EPOLLHUP | EPOLLIN`,读之返回 -1 + `ECONNRESET`。也就是说事件循环大概率在你 write 之前就发现连接死了,SIGPIPE 是漏网之鱼的最后一道防线。

---

## 9. 完整代码:多客户端回显+心跳服务器

前面所有零件的总装。功能清单:

- epoll ET 模式,全 fd 非阻塞;accept 循环、读循环、写循环全部到 EAGAIN;
- 长度前缀分帧:`[4B 大端 body_len][1B type][payload]`,ECHO 回显、PING→PONG;
- 每连接读/写缓冲,EPOLLOUT 按需注册;
- timerfd 每 5 秒扫描,30 秒无活动踢除;signalfd 优雅退出;
- 延迟销毁防僵尸指针;SIGPIPE 双保险。

### 9.1 服务器 `echo_heartbeat_server.c`

```c
/*
 * echo_heartbeat_server.c - epoll(ET) 多客户端回显 + 心跳服务器
 *
 * 帧协议: [4B 大端 body_len][1B type][payload]
 *         type: 1=ECHO(原样回显) 2=PING(回 PONG) 3=PONG
 * 编译:   gcc -Wall -Wextra -O2 -g -o echo_heartbeat_server echo_heartbeat_server.c
 * 运行:   ./echo_heartbeat_server [port]     (默认 18888)
 */
#define _GNU_SOURCE

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

#define DEFAULT_PORT       18888
#define MAX_EVENTS         64                  /* 单轮 epoll_wait 最多收割数 */
#define READ_BUF_SIZE      (64 * 1024)
#define WRITE_BUF_SIZE     (64 * 1024)
#define FRAME_HEADER_LEN   4
#define MAX_FRAME_BODY     (16 * 1024 + 1)     /* 1B 类型 + 16KB 载荷上限 */
#define IDLE_TIMEOUT_SEC   30                  /* 超过此秒数无数据则踢除 */
#define SCAN_INTERVAL_SEC  5                   /* 超时扫描周期 */

enum conn_type { CT_LISTEN, CT_TIMER, CT_SIGNAL, CT_CLIENT };
enum msg_type  { MSG_ECHO = 1, MSG_PING = 2, MSG_PONG = 3 };

/* 每连接状态: 热字段在前, 大缓冲在后(缓存友好) */
struct conn {
    int             fd;
    enum conn_type  type;
    int             closing;        /* 已判死, 本轮剩余事件跳过它 */
    int             epollout_on;    /* 当前是否注册着 EPOLLOUT */
    size_t          rlen;           /* 读缓冲已用字节 */
    size_t          wlen;           /* 写缓冲已用字节 */
    time_t          last_active;    /* 最后收到数据的时间 */
    struct conn    *prev, *next;    /* 客户端链表 / 死亡名单复用 next */
    uint8_t         rbuf[READ_BUF_SIZE];
    uint8_t         wbuf[WRITE_BUF_SIZE];
};

static struct conn *g_clients  = NULL;   /* 存活客户端双向链表 */
static struct conn *g_dead     = NULL;   /* 本轮死亡名单(单链) */
static int          g_epoll_fd = -1;
static int          g_running  = 1;

/* ---------------- 连接对象管理 ---------------- */

static struct conn *conn_new(int fd, enum conn_type type)
{
    struct conn *c = calloc(1, sizeof(*c));
    if (c == NULL) {
        return NULL;
    }
    c->fd = fd;
    c->type = type;
    c->last_active = time(NULL);
    if (type == CT_CLIENT) {                 /* 客户端挂进链表, 供超时扫描 */
        c->next = g_clients;
        if (g_clients != NULL) {
            g_clients->prev = c;
        }
        g_clients = c;
    }
    return c;
}

/*
 * conn_kill - 标记死亡: 摘出 epoll + 摘出链表 + 挂死亡名单
 * 不立刻 close/free! 本轮事件数组里可能还有指向它的指针(见 7.4)。
 */
static void conn_kill(struct conn *c)
{
    if (c->closing) {
        return;                              /* 防止重复判死 */
    }
    c->closing = 1;
    if (c->type == CT_CLIENT) {
        if (c->prev != NULL) c->prev->next = c->next;
        else                 g_clients     = c->next;
        if (c->next != NULL) c->next->prev = c->prev;
    }
    epoll_ctl(g_epoll_fd, EPOLL_CTL_DEL, c->fd, NULL);
    c->next = g_dead;                        /* 已出链表, next 可复用 */
    g_dead = c;
}

/* reap_dead - 每轮事件处理完后真正释放死亡名单 */
static void reap_dead(void)
{
    while (g_dead != NULL) {
        struct conn *c = g_dead;
        g_dead = c->next;
        close(c->fd);
        free(c);
    }
}

static int epoll_add(struct conn *c, uint32_t events)
{
    struct epoll_event ev = { .events = events, .data.ptr = c };
    return epoll_ctl(g_epoll_fd, EPOLL_CTL_ADD, c->fd, &ev);
}

/* 写缓冲非空 <=> 关注 EPOLLOUT; 状态无变化不打扰内核 */
static void conn_sync_events(struct conn *c)
{
    int want = (c->wlen > 0);
    if (want == c->epollout_on) {
        return;
    }
    struct epoll_event ev = {
        .events = EPOLLIN | EPOLLRDHUP | EPOLLET | (want ? EPOLLOUT : 0),
        .data.ptr = c,
    };
    if (epoll_ctl(g_epoll_fd, EPOLL_CTL_MOD, c->fd, &ev) == 0) {
        c->epollout_on = want;
    }
}

/* ---------------- 发送路径 ---------------- */

/* 组帧入写缓冲(htonl 转大端); 缓冲装不下 = 背压超限, 判死 */
static int queue_frame(struct conn *c, uint8_t type,
                       const uint8_t *payload, uint32_t payload_len)
{
    uint32_t body_len = 1 + payload_len;
    size_t   total    = FRAME_HEADER_LEN + body_len;

    if (WRITE_BUF_SIZE - c->wlen < total) {
        fprintf(stderr, "[fd=%d] write buffer full, closing\n", c->fd);
        return -1;
    }
    uint32_t be_len = htonl(body_len);
    memcpy(c->wbuf + c->wlen, &be_len, sizeof(be_len));
    c->wlen += sizeof(be_len);
    c->wbuf[c->wlen++] = (uint8_t)type;
    if (payload_len > 0) {
        memcpy(c->wbuf + c->wlen, payload, payload_len);
        c->wlen += payload_len;
    }
    return 0;
}

/* 尽力冲刷写缓冲; EAGAIN 停手等 EPOLLOUT; 真错误返回 -1 */
static int conn_flush(struct conn *c)
{
    size_t off = 0;
    while (off < c->wlen) {
        ssize_t n = send(c->fd, c->wbuf + off, c->wlen - off, MSG_NOSIGNAL);
        if (n > 0) {
            off += (size_t)n;
            continue;
        }
        if (n == -1 && errno == EINTR) {
            continue;
        }
        if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;                           /* 内核发送缓冲满 */
        }
        return -1;                           /* EPIPE / ECONNRESET 等 */
    }
    if (off > 0 && off < c->wlen) {
        memmove(c->wbuf, c->wbuf + off, c->wlen - off);
    }
    c->wlen -= off;
    conn_sync_events(c);                     /* 按需挂/摘 EPOLLOUT */
    return 0;
}

/* ---------------- 接收路径: 分帧 ---------------- */

static int handle_frame(struct conn *c, const uint8_t *body, uint32_t body_len)
{
    uint8_t        type        = body[0];
    const uint8_t *payload     = body + 1;
    uint32_t       payload_len = body_len - 1;

    switch (type) {
    case MSG_ECHO:
        return queue_frame(c, MSG_ECHO, payload, payload_len);
    case MSG_PING:
        return queue_frame(c, MSG_PONG, NULL, 0);
    default:
        fprintf(stderr, "[fd=%d] unknown msg type %u\n", c->fd, type);
        return -1;
    }
}

/* 从读缓冲头部尽量多地消费完整帧; 半包留下, 粘包吃光, 坏长度判死 */
static int consume_frames(struct conn *c)
{
    size_t off = 0;

    for (;;) {
        if (c->rlen - off < FRAME_HEADER_LEN) {
            break;                           /* 头不齐: 半包 */
        }
        uint32_t body_len;
        memcpy(&body_len, c->rbuf + off, sizeof(body_len));  /* 对齐安全 */
        body_len = ntohl(body_len);                          /* 大端->主机序 */

        if (body_len < 1 || body_len > MAX_FRAME_BODY) {
            fprintf(stderr, "[fd=%d] bad frame length %u\n", c->fd, body_len);
            return -1;                       /* 长度防护 */
        }
        if (c->rlen - off < FRAME_HEADER_LEN + body_len) {
            break;                           /* 体不齐: 半包 */
        }
        if (handle_frame(c, c->rbuf + off + FRAME_HEADER_LEN, body_len) == -1) {
            return -1;
        }
        off += FRAME_HEADER_LEN + body_len;  /* 继续吃下一帧(粘包) */
    }
    if (off > 0) {
        memmove(c->rbuf, c->rbuf + off, c->rlen - off);
        c->rlen -= off;
    }
    return 0;
}

/* ET 读循环 -> 拆帧 -> 顺手冲刷应答 */
static int conn_on_readable(struct conn *c)
{
    for (;;) {
        if (c->rlen == READ_BUF_SIZE) {
            if (consume_frames(c) == -1 || c->rlen == READ_BUF_SIZE) {
                return -1;                   /* 缓冲满且消费不动: 协议违规 */
            }
        }
        ssize_t n = recv(c->fd, c->rbuf + c->rlen, READ_BUF_SIZE - c->rlen, 0);
        if (n > 0) {
            c->rlen += (size_t)n;
            c->last_active = time(NULL);
            continue;
        }
        if (n == 0) {
            return -1;                       /* 对端 FIN */
        }
        if (errno == EINTR) {
            continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;                           /* ET 唯一合法收工点 */
        }
        return -1;
    }
    if (consume_frames(c) == -1) {
        return -1;
    }
    return conn_flush(c);
}

/* ---------------- 三个特殊事件源 ---------------- */

static void on_accept(struct conn *listener)
{
    for (;;) {                               /* ET: 必须掏空全连接队列 */
        struct sockaddr_in peer;
        socklen_t plen = sizeof(peer);
        int cfd = accept4(listener->fd, (struct sockaddr *)&peer, &plen,
                          SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (cfd == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            if (errno == EINTR) continue;
            perror("accept4");               /* EMFILE 等: 记日志, 见 4.4 */
            break;
        }
        struct conn *c = conn_new(cfd, CT_CLIENT);
        if (c == NULL) {
            close(cfd);
            continue;
        }
        if (epoll_add(c, EPOLLIN | EPOLLRDHUP | EPOLLET) == -1) {
            perror("epoll_add client");
            conn_kill(c);
            continue;
        }
        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
        printf("[server] + client fd=%d %s:%u\n", cfd, ip, ntohs(peer.sin_port));
    }
}

static void on_timer(struct conn *timer)
{
    uint64_t exp;
    while (read(timer->fd, &exp, sizeof(exp)) == (ssize_t)sizeof(exp)) {
    }                                        /* 读干到期计数 */

    time_t now = time(NULL);
    struct conn *c = g_clients;
    while (c != NULL) {
        struct conn *next = c->next;         /* conn_kill 会拆链, 先存 next */
        if (now - c->last_active > IDLE_TIMEOUT_SEC) {
            printf("[server] - fd=%d idle %lds, kicked\n",
                   c->fd, (long)(now - c->last_active));
            conn_kill(c);
        }
        c = next;
    }
}

static void on_signal(struct conn *sig)
{
    struct signalfd_siginfo info;
    if (read(sig->fd, &info, sizeof(info)) == (ssize_t)sizeof(info)) {
        printf("[server] signal %u, shutting down\n", info.ssi_signo);
    }
    g_running = 0;
}

/* ---------------- 主流程 ---------------- */

int main(int argc, char *argv[])
{
    int port = DEFAULT_PORT;
    if (argc > 1) {
        char *end = NULL;
        long v = strtol(argv[1], &end, 10);
        if (end == argv[1] || *end != '\0' || v < 1 || v > 65535) {
            fprintf(stderr, "usage: %s [port]\n", argv[0]);
            return EXIT_FAILURE;
        }
        port = (int)v;
    }

    /* SIGPIPE 双保险之一: 全局忽略(send 处还带 MSG_NOSIGNAL) */
    signal(SIGPIPE, SIG_IGN);

    /* SIGINT/SIGTERM 走 signalfd, 与 event_loop.c 同款 */
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &mask, NULL) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }
    int sfd = signalfd(-1, &mask, SFD_NONBLOCK | SFD_CLOEXEC);

    int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    struct itimerspec its = {
        .it_value    = { .tv_sec = SCAN_INTERVAL_SEC, .tv_nsec = 0 },
        .it_interval = { .tv_sec = SCAN_INTERVAL_SEC, .tv_nsec = 0 },
    };
    timerfd_settime(tfd, 0, &its, NULL);

    /* 监听 socket: 出生即非阻塞 */
    int lfd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (lfd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }
    int reuse = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons((uint16_t)port),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        return EXIT_FAILURE;
    }
    if (listen(lfd, SOMAXCONN) == -1) {      /* 别再写 4 了 */
        perror("listen");
        return EXIT_FAILURE;
    }

    g_epoll_fd = epoll_create1(EPOLL_CLOEXEC);
    if (g_epoll_fd == -1 || sfd == -1 || tfd == -1) {
        perror("epoll_create1/signalfd/timerfd");
        return EXIT_FAILURE;
    }

    /* 三个内部事件源也统一包成 conn, data.ptr 全场一致 */
    struct conn *lc = conn_new(lfd, CT_LISTEN);
    struct conn *tc = conn_new(tfd, CT_TIMER);
    struct conn *sc = conn_new(sfd, CT_SIGNAL);
    if (lc == NULL || tc == NULL || sc == NULL ||
        epoll_add(lc, EPOLLIN | EPOLLET) == -1 ||   /* listen 也走 ET+循环 */
        epoll_add(tc, EPOLLIN) == -1 ||             /* timer/signal 用 LT 即可 */
        epoll_add(sc, EPOLLIN) == -1) {
        fprintf(stderr, "setup failed\n");
        return EXIT_FAILURE;
    }

    printf("[server] listening on 0.0.0.0:%d (ET, idle timeout %ds)\n",
           port, IDLE_TIMEOUT_SEC);

    while (g_running) {
        struct epoll_event events[MAX_EVENTS];
        int n = epoll_wait(g_epoll_fd, events, MAX_EVENTS, -1);
        if (n == -1) {
            if (errno == EINTR) continue;
            perror("epoll_wait");
            break;
        }
        for (int i = 0; i < n; i++) {
            struct conn *c = events[i].data.ptr;
            uint32_t ev = events[i].events;

            if (c->closing) {
                continue;                    /* 本轮早些时候已判死, 跳过 */
            }
            switch (c->type) {
            case CT_LISTEN:
                on_accept(c);
                break;
            case CT_TIMER:
                on_timer(c);
                break;
            case CT_SIGNAL:
                on_signal(c);
                break;
            case CT_CLIENT: {
                int dead = 0;
                if (ev & (EPOLLERR | EPOLLHUP)) {
                    dead = 1;                /* RST 等: 直接判死 */
                }
                if (!dead && (ev & (EPOLLIN | EPOLLRDHUP))) {
                    dead = (conn_on_readable(c) == -1);
                }
                if (!dead && (ev & EPOLLOUT)) {
                    dead = (conn_flush(c) == -1);
                }
                if (dead) {
                    printf("[server] - client fd=%d closed\n", c->fd);
                    conn_kill(c);
                }
                break;
            }
            }
        }
        reap_dead();                         /* 本轮事件全处理完才真正释放 */
    }

    /* 优雅退出: 统一走 kill+reap */
    while (g_clients != NULL) {
        conn_kill(g_clients);
    }
    conn_kill(lc);
    conn_kill(tc);
    conn_kill(sc);
    reap_dead();
    close(g_epoll_fd);
    printf("[server] clean shutdown\n");
    return EXIT_SUCCESS;
}
```

### 9.2 Makefile

```makefile
CC      ?= gcc
CFLAGS  ?= -Wall -Wextra -O2 -g

echo_heartbeat_server: echo_heartbeat_server.c
	$(CC) $(CFLAGS) -o $@ $<

# 交叉编译到 ARM 板子: make CC=aarch64-linux-gnu-gcc
# (timerfd/signalfd/epoll/accept4 全是 Linux 系统调用, 无第三方依赖)

clean:
	rm -f echo_heartbeat_server

.PHONY: clean
```

### 9.3 测试脚本 `test_client.py`(验证粘包/半包/心跳)

```python
#!/usr/bin/env python3
# 帧协议测试客户端: 故意制造粘包和半包, 验证服务器分帧正确
import socket, struct, time

HOST, PORT = "127.0.0.1", 18888

def frame(mtype, payload=b""):
    body = bytes([mtype]) + payload
    return struct.pack(">I", len(body)) + body      # >I = 4字节大端

def recv_frame(s):
    def recv_exact(n):
        data = b""
        while len(data) < n:
            chunk = s.recv(n - len(data))
            if not chunk:
                raise ConnectionError("server closed")
            data += chunk
        return data
    (body_len,) = struct.unpack(">I", recv_exact(4))
    body = recv_exact(body_len)
    return body[0], body[1:]

s = socket.create_connection((HOST, PORT))

# 测试1: 粘包 —— 两帧一次性发出, 服务器应分别回两帧
s.sendall(frame(1, b"hello") + frame(2))
print("echo :", recv_frame(s))    # (1, b'hello')
print("pong :", recv_frame(s))    # (3, b'')

# 测试2: 半包 —— 一帧劈成三段慢慢发, 服务器应耐心攒齐再回
f = frame(1, b"slow-frame")
s.sendall(f[:2]);  time.sleep(0.3)     # 只发一半帧头
s.sendall(f[2:7]); time.sleep(0.3)     # 头齐了, 体只到一半
s.sendall(f[7:])
print("slow :", recv_frame(s))    # (1, b'slow-frame')

# 测试3: 恶意长度 —— 服务器应立刻断开而不是等 4GB 数据
evil = socket.create_connection((HOST, PORT))
evil.sendall(struct.pack(">I", 0xFFFFFFFF) + b"x")
time.sleep(0.2)
print("evil :", "server closed" if evil.recv(16) == b"" else "still alive?!")

s.close()
```

### 9.4 运行验证

```bash
$ make && ./echo_heartbeat_server &
[server] listening on 0.0.0.0:18888 (ET, idle timeout 30s)

$ python3 test_client.py
echo : (1, b'hello')
pong : (3, b'')
slow : (1, b'slow-frame')
evil : server closed

# 开着一个连接不发数据, 35 秒后服务器日志:
[server] - fd=7 idle 31s, kicked

# Ctrl+C:
[server] signal 2, shutting down
[server] clean shutdown
```

留给你的两个扩展练习:①让服务器对空闲 15 秒的连接**主动发 PING**,收不到 PONG 才踢(双向心跳);②把 `wbuf` 换成动态增长的缓冲并实现高低水位回调。

---

## 10. 容量与内核原理:fd 上限、epoll 数据结构、C10K(面试高频)

### 10.1 一条连接要闯过几道 fd/队列关卡

| 关卡 | 查看/修改 | 说明 |
|------|-----------|------|
| 进程 fd 软限制 | `ulimit -n` / `setrlimit(RLIMIT_NOFILE)` | 默认常为 1024,**epoll 服务器第一个要调的参数**;超了 accept 报 EMFILE |
| 进程 fd 硬限制 | `ulimit -Hn`,`/etc/security/limits.conf`,systemd `LimitNOFILE=` | 软限制的天花板 |
| 单进程内核上限 | `/proc/sys/fs/nr_open` | 默认约 105 万 |
| 系统级总量 | `/proc/sys/fs/file-max` | 全系统打开文件总数;超了报 ENFILE |
| 半连接队列 | `net.ipv4.tcp_max_syn_backlog` | 收到 SYN、未完成握手的连接;SYN flood 打的就是它 |
| 全连接队列 | `min(listen 的 backlog, net.core.somaxconn)` | 握手完成等 accept 的连接;溢出看 `netstat -s \| grep -i "listen"`,实时看 `ss -lnt` 的 Recv-Q |

> 常见误区:"端口 65535 个,所以服务器最多 6 万连接"。**错**。连接由四元组(源IP,源端口,目的IP,目的端口)唯一标识,服务器固定用一个监听端口,理论连接数 = 客户端IP数 × 各自端口数,单机百万连接(C1000K)早有工程实践,真正的瓶颈是 fd 数、内存(每连接内核缓冲+应用缓冲)和处理能力。

### 10.2 epoll 内核实现:红黑树 + 就绪链表(面试必背)

三个系统调用背后各干了什么:

```
epoll_create1
   └─ 创建 struct eventpoll {
          rbr;      /* 红黑树根: 挂着所有被监视的 fd(每个是一个 epitem) */
          rdllist;  /* 就绪链表: 已有事件发生、等着被收割的 epitem */
          wq;       /* 等待队列: 睡在 epoll_wait 里的进程 */
      }

epoll_ctl(ADD, fd)
   ├─ 分配 epitem, 插入红黑树       —— O(log n), 顺带天然去重(重复 ADD 报 EEXIST)
   └─ 关键动作: 在目标 fd 的等待队列上注册回调函数 ep_poll_callback

数据到达(网卡中断 -> 软中断把数据放进 socket 接收缓冲)
   └─ 内核唤醒该 socket 等待队列 -> 执行 ep_poll_callback
        └─ 把对应 epitem 挂上 rdllist, 并唤醒 epoll_wait 里的进程

epoll_wait
   └─ 只看 rdllist: 空则睡; 非空则把就绪事件拷给用户, O(就绪数)
      (LT 模式的实现: 拷贝后若 fd 仍就绪, 把 epitem 重新放回 rdllist ——
       这就是"只要有数据每次都报告"的由来; ET 则不放回, 等下一次回调)
```

为什么这个设计吊打 select/poll:

1. **注册与等待分离**:select/poll 每次调用都要把整个 fd 集合从用户态拷进内核、返回时再拷出来;epoll 的 fd 集合常驻内核红黑树,epoll_wait 不传集合。监视 10 万 fd 时这是每次数百 KB 拷贝的差距。
2. **事件发现方式**:select/poll 被唤醒后,内核要**线性轮询全部 fd** 问"你就绪了吗"(O(n));epoll 靠**回调推送**,就绪的 fd 自己走上来排队,epoll_wait 只收割队列(O(活跃数))。10 万连接里只有 100 个活跃时,是 100000:100 的工作量差距。
3. **返回后定位**:select 返回后用户还得遍历所有 fd 调 FD_ISSET;epoll 直接返回就绪数组。

推论(面试加分点):**如果所有连接都高度活跃,epoll 对 poll 的优势会缩小**(就绪数≈总数,大家都是 O(n)),epoll 的本质优势在"海量连接、稀疏活跃"这个互联网服务器的典型工况。

### 10.3 C10K 概述

1999 年 Dan Kegel 提出 C10K:单机同时服务 1 万连接为什么难?当年的主流模型是**每连接一个进程/线程**(Apache prefork):1 万连接 = 1 万线程,每线程默认 8MB 栈的虚存开销、上下文切换和调度器的 O(n) 扫描把 CPU 全烧在管理成本上。

解法正是本文的全套技术栈:**非阻塞 I/O + 就绪通知(epoll)+ 单线程事件循环**,把"1 万个执行流"压缩成"1 个执行流 + 1 万份堆上状态"。nginx、Redis、Node.js、libevent 全是这条路线。后续的 C1000K/C10M 继续往下打:绕过内核协议栈(DPDK)、多队列网卡 + SO_REUSEPORT 多核扩展、io_uring 减少系统调用——方向都是"减少每连接的固定开销、让活跃连接的处理成本逼近硬件极限"。

---

## 11. 架构演进:单线程 Reactor 到 one loop per thread

### 11.1 我们已经写出的:单线程 Reactor

第 9 章的服务器就是教科书意义的 **Reactor 模式**:

```
                 ┌────────────────────────────────────┐
                 │           Reactor(事件循环)         │
                 │   epoll_wait -> 按 conn->type 分发   │
                 └──┬──────────┬──────────┬─────────┬──┘
                    │          │          │         │
              acceptor     conn 读写   timer 扫描  signal 退出
              (收新连接)   (拆帧/回显)
```

- 优点:无锁、无上下文切换、逻辑全部串行——不会有任何数据竞争;Redis 用它单线程扛 10 万 QPS。
- 两个天花板:①**吃不满多核**;②任何一个回调里的慢操作(大计算、阻塞磁盘 I/O、误用阻塞系统调用)会**冻结所有连接**——事件循环里的头号纪律是"回调必须快进快出"。

### 11.2 演进方向:one loop per thread(主从 Reactor)

muduo/netty 的经典架构:**主 Reactor 只管 accept,新连接按轮询派发给 N 个从 Reactor(每线程一个独立 epoll + 事件循环),连接终身归属那个线程**。

```
              +--------------------------+
              |  main thread (主 Reactor) |
              |  epoll: 只挂 listen_fd    |
              |  on_accept: 轮询派发 ─────┼──────┐
              +--------------------------+      │ 把 conn_fd 塞进目标线程的
                                                │ 任务队列 + eventfd 唤醒它
         ┌───────────────────┬──────────────────┴┐
         v                   v                   v
+------------------+ +------------------+ +------------------+
| IO thread 1      | | IO thread 2      | | IO thread 3      |
| 独立 epoll 循环   | | 独立 epoll 循环   | | 独立 epoll 循环   |
| eventfd(唤醒)    | | eventfd(唤醒)    | | eventfd(唤醒)    |
| conn 1,4,7...    | | conn 2,5,8...    | | conn 3,6,9...    |
+------------------+ +------------------+ +------------------+
     每个连接的所有读写/定时/关闭都只在自己的归属线程里发生 => 连接状态无锁
```

这个架构的精髓是一条规则:**一个连接的所有操作都在它归属的 loop 线程里执行**。其他线程想给某连接发数据?不许直接碰它的 `wbuf`,而是把"发送任务"投进目标线程的任务队列,再唤醒它,由它自己在自己的循环里执行。于是:

- 连接状态(缓冲、拆帧进度)完全无锁——单线程 Reactor 的简单性被完整保留;
- N 个循环吃满 N 个核——多核扩展性问题解决;
- 需要跨线程通信的只有"任务队列 + 唤醒机制"这一个点,把并发复杂度压缩到最小截面。

若业务本身有重计算,再在后面挂一个**工作线程池**(计算完把"应答任务"投回连接归属的 loop),就是完整的"主 Reactor + 从 Reactor + Worker Pool"三级架构。

### 11.3 eventfd:跨线程唤醒事件循环

从 Reactor 睡在 `epoll_wait` 里,别的线程往它的任务队列塞了任务,怎么叫醒它?答案是给每个循环配一个 **eventfd**——内核提供的 8 字节计数器 fd:

```c
#include <sys/eventfd.h>

/* 每个 IO 线程初始化时: 创建并注册进自己的 epoll */
int wakeup_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
/* epoll_ctl(my_epfd, EPOLL_CTL_ADD, wakeup_fd, EPOLLIN...) */

/* 其他线程投递任务后, 写 8 字节把它叫醒(计数器累加) */
static void wakeup_loop(int wakeup_fd)
{
    uint64_t one = 1;
    write(wakeup_fd, &one, sizeof(one));     /* 目标线程的 epoll_wait 立刻返回 */
}

/* 被唤醒的线程: 读掉计数(清零), 然后去任务队列取活干 */
static void on_wakeup(int wakeup_fd)
{
    uint64_t cnt;
    read(wakeup_fd, &cnt, sizeof(cnt));      /* cnt = 累计被唤醒次数, 值不重要 */
    run_pending_tasks();                     /* 加锁取走队列任务, 逐个执行 */
}
```

为什么用 eventfd 而不是老式的 self-pipe(自管道)?

| | pipe | eventfd |
|---|---|---|
| 占用 fd | 2 个(读端+写端) | 1 个 |
| 内核开销 | 完整管道缓冲区 | 仅一个 uint64 计数器 |
| 多次通知 | 缓冲区堆积多个字节,要循环读干 | 计数器自动合并,读一次清零 |
| 语义 | 字节流 | 计数/信号量(EFD_SEMAPHORE 模式) |

muduo 的 `EventLoop::wakeup()`、Rust tokio 的早期实现都是这个模式。eventfd 加上第 3 章的 EPOLLONESHOT、本章的任务队列,就是你读懂任何现代网络库线程模型所需的全部原语。

---

## 12. 面试高频问答

### Q1:select、poll、epoll 的区别?(必考,背熟这张表)

| 维度 | select | poll | epoll |
|------|--------|------|-------|
| fd 数量上限 | FD_SETSIZE(通常 1024,编译期定死) | 无硬限制(受内存/RLIMIT) | 无硬限制 |
| fd 集合传递 | 每次调用全量拷贝 3 个 bitmap 进出内核 | 每次全量拷贝 pollfd 数组 | epoll_ctl 注册一次,常驻内核红黑树 |
| 内核发现就绪 | 线性扫描全部 fd,O(n) | O(n) | fd 就绪时回调自动入就绪链表,wait 收割 O(活跃数) |
| 返回后定位就绪 fd | 遍历全部 fd 做 FD_ISSET | 遍历数组查 revents | 直接返回就绪事件数组 |
| 触发模式 | 仅 LT | 仅 LT | LT + ET |
| 时间精度 | timeval(微秒) | 毫秒 | 毫秒(epoll_pwait2 纳秒) |
| 可移植性 | 全平台 | 除古董外全平台 | Linux 专有(BSD 对应 kqueue,Windows 对应 IOCP) |
| 适用场景 | fd 极少 + 要求可移植 | fd 中等 | 海量连接、稀疏活跃 |

追问预案:"epoll 一定比 select 快吗?"——不。fd 很少(几个)或全部高度活跃时,select/poll 更简单甚至更快(省了 epoll_ctl 系统调用和回调开销);epoll 赢在"万级连接、百级活跃"的典型服务器工况。

### Q2:为什么 ET 必须搭配非阻塞 I/O?
两条:①ET 只在状态变化时通知一次,不读干净剩余数据将永远无人提醒,所以必须循环读;②循环的退出条件是 EAGAIN,而阻塞 fd 读空后会睡死在 read 里,不会返回 EAGAIN——终止条件不存在,事件循环被单个 fd 绑架。

### Q3:epoll_wait 返回可读,recv 却返回 EAGAIN,可能吗?
可能。①LT 多进程共享 epoll,数据被兄弟进程先读走;②内核在通知后因校验和错误丢弃了数据;③ET 模式同一 fd 的事件被合并后你已在上轮读干。这正是"所有 fd 必须非阻塞"的又一证据:把 EAGAIN 当正常分支,程序才健壮。

### Q4:EPOLLLT 模式下 EPOLLOUT 为什么不能常驻注册?
LT 报告的是状态:发送缓冲区绝大部分时间有空间,于是 epoll_wait 永远立刻返回"可写",事件循环空转,CPU 100%。正确做法:写不完才注册,写完立即取消(见第 5 章三步曲)。

### Q5:accept 发生在三次握手的哪个阶段?
握手完全由内核完成,与 accept 无关。第三次 ACK 到达后连接进入全连接队列;accept 只是从队列里"领取"一个已建好的连接。所以 backlog 满时客户端看起来连接成功了(握手完成)、服务器却永远不理它——排查这类问题用 `ss -lnt` 看监听口的 Recv-Q。

### Q6:什么是惊群?现在还存在吗?
多个等待者被同一事件全部唤醒但只有一个能干活。阻塞 accept 惊群内核 2.6 已用互斥唤醒解决;**epoll 多实例监听同一 listen fd 的惊群仍存在**,解法:SO_REUSEPORT(每进程独立 listen socket + 内核哈希分流,推荐)或 EPOLLEXCLUSIVE(4.5+)。

### Q7:TCP 粘包是 TCP 的 bug 吗?
不是,"粘包"这个词本身就有误导性。TCP 从协议设计上就是**无消息边界的字节流**,"把字节流切回消息"本来就是应用层的职责(分帧)。三种主流分帧:定长、分隔符、长度前缀(见第 6 章),面试答题时能写出长度前缀的"累积-判断-消费"循环即满分。

### Q8:epoll 用了 mmap 共享内存来避免拷贝,对吗?
**错,这是流传极广的谣言**。epoll 没有用 mmap;epoll_wait 返回时仍需把就绪的 `epoll_event` 数组从内核拷到用户空间。它省掉的是"每次调用全量传入 fd 集合"的拷贝和"内核线性扫描"的开销(靠红黑树常驻+回调入队),不是省掉了返回结果的拷贝。面试说出这一点直接建立技术信誉。

---

## 13. 自测题

> 先合上文档作答,参考答案统一在第 14 章。

**T1.** ET 模式下为什么必须把 fd 设为非阻塞并循环读到 EAGAIN?请给出两个独立的原因。

**T2.** 同事把每个新连接注册为 `EPOLLIN | EPOLLOUT`(LT 模式)且从不修改,服务空载时 CPU 却接近 100%。解释原因,并说出正确的 EPOLLOUT 管理三步曲。

**T3.** `recv` 返回 0、`EPOLLRDHUP`、`EPOLLHUP` 三者分别在什么情况下出现?收到 `EPOLLRDHUP` 后能不能直接关闭连接?

**T4.** 有人这样读长度前缀帧:先 `recv(fd, &len, 4, 0)` 读头,再 `recv(fd, body, len, 0)` 读体。指出这段代码在非阻塞事件循环里的两个致命问题,并说明正确结构。

**T5.** 长度前缀协议里,为什么长度字段要经过 `ntohl`?为什么必须检查最大帧长?各举一个不做会出事的具体场景。

**T6.** ET 模式下,两个客户端在一次 epoll_wait 间隔内先后完成握手,而你的代码只调用了一次 accept。描述第二个客户端的完整遭遇(内核视角 + 客户端视角),并给出正确写法的伪代码。

**T7.** SO_REUSEADDR 和 SO_REUSEPORT 分别解决什么问题?nginx 多 worker 用后者能顺带解决什么经典问题?

**T8.** 从数据结构和拷贝两个角度,解释 epoll 在"10 万连接、100 活跃"场景下比 poll 快的原因;再说出一个 epoll 并不占优的场景。

**T9.** 非阻塞 send 返回 5(而你要发 100 字节)之后,完整的正确处理流程是什么?写缓冲涨到上限又该怎么办(说出至少两种策略)?

**T10.** close 和 shutdown 的本质区别是什么?`SO_LINGER{l_onoff=1, l_linger=0}` 配置下 close 会发生什么,什么场景会故意用它?

**T11.** 一次 epoll_wait 返回了 8 个事件。处理第 2 个事件(timerfd 超时扫描)时踢掉并 free 了连接 X,而 X 的可读事件正好是第 6 个。会发生什么?写出防御这个问题的通用模式名称和要点。

**T12.** one loop per thread 架构中,线程 A 想给归属线程 B 的连接发数据,为什么不能直接操作该连接的写缓冲?正确流程是什么?eventfd 在其中扮演什么角色、相比 pipe 有什么优势?

---

## 14. 自测题参考答案

**A1.** 原因一(事件层面):ET 只在新数据到达的"边缘"通知一次,若不循环读干,残留数据不会再触发通知,连接可能永久饿死——所以必须循环读,而循环的唯一合法终止条件是 EAGAIN。原因二(阻塞层面):阻塞 fd 在读空后再次 read 会睡眠而不是返回 EAGAIN,终止条件不存在,整个事件循环被这一个 fd 卡死。两条分别独立成立,合起来构成"ET ⇒ 非阻塞 + 读到 EAGAIN"的硬性要求。

**A2.** LT 报告的是状态:内核发送缓冲区几乎总有空间,所以每次 epoll_wait 都立刻带着"可写"返回,循环空转烧 CPU。三步曲:①要发数据先直接 send;②没发完的部分存写缓冲,此时才注册 EPOLLOUT;③EPOLLOUT 触发后续传,写缓冲一旦清空立刻取消 EPOLLOUT。

**A3.** `recv==0`:对端发了 FIN 且缓冲区数据已读完,表示对端关闭了写方向(可能只是半关闭,还在等你回数据)。`EPOLLRDHUP`:同样表示对端 close/shutdown(WR),但作为事件标志提前告知,不必读到 0 才发现,需要显式注册。`EPOLLHUP`:双向都断了(如 RST 之后),无需注册自动上报。收到 RDHUP 不应直接关:接收缓冲可能还有对端关闭前发出的最后一批数据,应先读干净(读到 0 或 EAGAIN)、处理完,再走关闭流程。

**A4.** 问题一(半包):第一个 recv 可能只读到 4 字节中的 2 字节就 EAGAIN,你没法"停在半个头"的状态回到事件循环——除非为"头读了几字节"额外做状态机;第二个 recv 同理可能读到半个 body。问题二(粘包/越界):若一次到达多帧,`recv(fd, body, len)` 的定向读取会把下一帧的头当成本帧尾部读走(或者你按 len 精确读,则头尾状态机更复杂易错)。正确结构:recv 只管把字节追加进每连接读缓冲;独立的解析循环从缓冲头部检查"头齐没有→长度合法吗→体齐没有",凑齐一帧消费一帧,凑不齐原样留在缓冲等下批数据(第 6.3 节 `consume_frames`)。

**A5.** ntohl:协议规定长度用网络字节序(大端)传输,x86 主机是小端,不转换的话 `5` 会被解释成 `0x05000000`(约 8388 万),接收端要么等海量数据要么判协议违规;跨平台(如 C 服务端对 Java 客户端,Java 默认大端)必错。最大帧长检查:长度字段来自网络、不可信,攻击者发 `0xFFFFFFFF` 的头,不检查的服务器会按它分配内存(OOM)或傻等 4GB 数据(缓冲被占死),一个报文完成拒绝服务。

**A6.** 内核视角:两个连接的握手都由内核完成并放进全连接队列;一次边缘事件产生,你 accept 走第一个;队列从"2"变"1",状态保持非空,没有新边缘,epoll 不再通知;第二个连接滞留队列,直到未来某个新连接制造新边缘才被顺带取出(可能永远等不到)。客户端视角:connect 成功返回(握手不需要 accept 参与),随后发请求石沉大海,直到超时。正确写法:`for(;;){ cfd=accept4(...); if(cfd==-1){ if(errno==EAGAIN) break; if(errno==EINTR) continue; ...break;} 注册cfd; }`——循环取空队列。

**A7.** SO_REUSEADDR:允许 bind 处于 TIME_WAIT 的地址,解决服务器重启时 "Address already in use"。SO_REUSEPORT:允许多个 socket(同 UID、都设置该选项)绑定完全相同的 IP:端口,内核按四元组哈希把新连接分流到各 listen socket。nginx 多 worker 使用后,每个 worker 有独立的 listen fd 和队列,一个连接只出现在一个队列——epoll 惊群问题从根上消失,还获得内核级负载均衡(比 accept_mutex 更均匀、无锁开销)。

**A8.** 数据结构角度:poll 每次唤醒后内核线性询问全部 10 万个 fd(O(n)),epoll 的就绪发现靠 fd 上注册的回调把 epitem 推进就绪链表,epoll_wait 只收割链表,工作量 O(100)。拷贝角度:poll 每次调用要把 10 万项 pollfd 数组拷入又拷出内核,epoll 的监视集合经 epoll_ctl 注册后常驻内核红黑树,wait 时只拷 100 个就绪事件出来。epoll 不占优的场景:fd 很少(个位数)或所有连接都持续活跃(就绪数≈总数)时,poll 更简单且省去 epoll_ctl 调用与回调维护开销;另外需要跨平台时 epoll 是 Linux 专有。

**A9.** 流程:①剩余 95 字节追加进该连接写缓冲;②向 epoll 注册 EPOLLOUT(EPOLL_CTL_MOD);③收到 EPOLLOUT 后继续 send 写缓冲,每次从缓冲头部续传;④写缓冲清空后立刻取消 EPOLLOUT;期间任何 send 返回 EPIPE/ECONNRESET 则关闭连接。缓冲到上限的策略:a)背压——暂停读取该连接的新请求(甚至暂停消费上游),等缓冲降到低水位再恢复(高低水位回调);b)断开连接(判定对端消费能力不足或恶意);c)有损服务——丢弃可丢的数据(如监控采样)。唯一错误答案是无限扩容,那等于让对端决定你何时 OOM。

**A10.** close 递减 fd 引用计数,减到 0 才启动连接关闭;shutdown 无视引用计数直接作用于连接本身,且可以只关一个方向(SHUT_WR 发 FIN 但还能读)——这也是 fork 后父子进程各持 fd 时,close 一次不会真正关闭连接、而 shutdown 立刻生效的原因。`l_linger=0` 的 close:丢弃发送缓冲中未发数据,直接发 RST,不走四次挥手、不进 TIME_WAIT;对端 recv 得到 ECONNRESET。故意使用的场景:压测客户端快速回收本地端口避免 TIME_WAIT 堆积;服务器强制踢除恶意/僵尸连接,不给它优雅收尾的机会。

**A11.** 第 6 个事件的 `data.ptr` 仍指向已 free 的连接 X 的内存——use-after-free:轻则读到垃圾数据、逻辑错乱,重则段错误,且只在"X 恰好同轮有事件"时发生,极难复现。防御模式:**延迟销毁(deferred close)**。要点:①"杀死"只做标记 closing、EPOLL_CTL_DEL、从业务链表摘除、挂入死亡名单;②事件循环处理每个事件前先查 `closing`,已判死则跳过;③本轮所有事件处理完毕后统一 close+free 死亡名单(第 9 章 `conn_kill`/`reap_dead`)。

**A12.** 因为该连接的写缓冲、拆帧状态等只被线程 B 无锁地读写——这是 one loop per thread 换取"连接级无锁"的前提;线程 A 直接碰就引入数据竞争,要么加锁(破坏模型收益)要么出未定义行为。正确流程:线程 A 把"给连接 X 发数据"封装成任务投入线程 B 的任务队列(队列本身加锁或无锁),然后向 B 的 eventfd write 8 字节;B 的 epoll_wait 因 eventfd 可读被唤醒,read 清掉计数,从队列取出任务在自己循环里执行真正的 queue_frame/flush。eventfd 的角色是"跨线程唤醒器"。相比 pipe:只占 1 个 fd(pipe 要 2 个),内核开销仅一个 64 位计数器(pipe 有完整缓冲区),多次唤醒自动合并成一次计数累加(pipe 会堆积字节需要循环读干)。

---

## 附:与已有笔记的衔接图

```
event_loop.c            tcp_socket.c                本文
(epoll+timerfd/signalfd) (阻塞单连接TCP)
      │                      │
      │  epoll事件循环骨架    │  socket/bind/listen/accept
      │  信号->fd 思想        │  send_all / shutdown 半关闭
      └──────────┬───────────┘
                 v
   非阻塞化(第2章) + ET语义(第3章) + accept循环(第4章)
                 v
   连接状态机 + EPOLLOUT纪律(第5章)
                 v
   长度前缀分帧(第6章) <- 仓库自测卷欠账在此还清
                 v
   生命周期/超时/优雅关闭(第7章) + SIGPIPE(第8章)
                 v
   完整回显+心跳服务器(第9章)
                 v
   内核原理/C10K(第10章) -> 多线程演进(第11章) -> 面试(第12章)
```

下一步建议:把第 9 章代码交叉编译丢到板子上,用 PC 跑 `test_client.py` 打真实网络流量;然后做扩展练习①(服务器主动 PING),你会被迫处理"定时器与每连接状态的联动",那是通往完整网络库的最后一块基石。
