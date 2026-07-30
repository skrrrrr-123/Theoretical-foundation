/*
 * event_loop.c - epoll 驱动的服务主循环
 *
 * 学习要点:
 * 1. epoll       Linux 高效的 I/O 多路复用, 同时监听多个文件描述符
 * 2. timerfd     把定时器变成文件描述符, 到期后可读
 * 3. signalfd    把信号变成文件描述符, 收到信号后可读
 * 4. 事件循环     统一等待各种事件, 适合长期运行的服务
 *
 * 核心思想: 把所有事件源(定时器、信号、网络等)都转成文件描述符,
 *          用 epoll 统一监听, 哪个有数据就处理哪个
 */

#define _GNU_SOURCE      /* 启用 GNU 扩展函数 */

#include <errno.h>           /* errno, EINTR, EAGAIN */
#include <signal.h>          /* sigset_t, sigprocmask, SIGINT, SIGTERM */
#include <stdint.h>          /* uint64_t, uint32_t */
#include <stdio.h>           /* printf, fprintf */
#include <stdlib.h>          /* strtol, EXIT_SUCCESS, EXIT_FAILURE */
#include <string.h>          /* strerror */
#include <sys/epoll.h>       /* epoll_create1, epoll_ctl, epoll_wait */
#include <sys/signalfd.h>    /* signalfd, signalfd_siginfo */
#include <sys/timerfd.h>     /* timerfd_create, timerfd_settime */
#include <unistd.h>          /* read, close, getpid */

/*
 * 事件来源枚举: 用数字标记事件来自哪个文件描述符
 * epoll_wait 返回事件时, 通过 data.u32 判断是哪个来源
 */
enum event_source {
    SOURCE_TIMER = 1,        /* 定时器事件 */
    SOURCE_SIGNAL = 2,       /* 信号事件 */
};

/*
 * 把一个文件描述符加入 epoll 监听
 * epoll_fd: epoll 实例
 * fd:       要监听的文件描述符
 * source:   事件来源标记(存到 event.data.u32, 用于后续判断)
 *
 * EPOLLIN: 表示关心"可读"事件
 * 当 fd 有数据可读时, epoll_wait 会返回这个事件
 */
static int add_epoll_fd(int epoll_fd, int fd, uint32_t source)
{
    struct epoll_event event = {
        .events = EPOLLIN,       /* 监听可读事件，EPOLLIN=可读，EPOLLOUT=可写 */
        .data.u32 = source,      /* 存储事件来源标记 */
    };

    /* epoll_ctl: 向 epoll 添加/修改/删除要监听的文件描述符
     * EPOLL_CTL_ADD: 添加
     * EPOLL_CTL_MOD: 修改
     * EPOLL_CTL_DEL: 删除
     */
    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &event) == -1) {
        perror("epoll_ctl");
        return -1;
    }
    return 0;
}  //向 epoll 实例中添加一个文件描述符，监听它的可读事件，并标记来源

/*
 * 解析命令行参数: 最大 tick 次数
 * 0 表示不限制, 只等信号退出
 */
static int parse_max_ticks(const char *text)
{
    char *end = NULL;
    long value = strtol(text, &end, 10); //字符串转数字，10进制的

    if (end == text || *end != '\0' || value < 0 || value > 3600) {
        return -1;
    }
    return (int)value;
}

int main(int argc, char *argv[])
{
    int max_ticks = 5;           /* 默认 5 次 tick 后退出, 0=只等信号 */
    int exit_code = EXIT_FAILURE;
    int epoll_fd = -1;           /* epoll 实例的文件描述符 */
    int timer_fd = -1;           /* 定时器的文件描述符 */
    int signal_fd = -1;          /* 信号的文件描述符 */
    int ticks = 0;               /* 当前 tick 计数 */
    sigset_t mask;               /* 信号集: 存储要处理的信号 */

    /* 解析命令行参数 */
    if (argc > 1) {
        max_ticks = parse_max_ticks(argv[1]);
        if (max_ticks < 0) {
            fprintf(stderr, "usage: %s [max_ticks, 0 means wait for signal]\n",
                    argv[0]);
            return EXIT_FAILURE;
        }
    }   //带参数，一般带的都是数字，从字符串转数字

    /* ========== 第一步: 设置信号屏蔽 ========== */

    /* 清空信号集, 然后添加 SIGINT(Ctrl+C) 和 SIGTERM(kill 命令) */
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);

    /* sigprocmask: 屏蔽信号, 让这些信号不走默认处理函数
     * 屏蔽后, 信号不会终止程序, 而是被"拦截"
     * 后续通过 signalfd 读取这些被拦截的信号
     *
     * SIG_BLOCK: 把 mask 中的信号添加到当前屏蔽列表
     */
    if (sigprocmask(SIG_BLOCK, &mask, NULL) == -1) {
        perror("sigprocmask");
        goto cleanup;
    }

    /* ========== 第二步: 创建 signalfd ========== */

    /* signalfd: 把信号变成文件描述符
     * -1: 创建新的 signalfd
     * &mask: 关注哪些信号-
     * SFD_CLOEXEC: exec 时自动关闭
     * SFD_NONBLOCK: 非阻塞模式(读取时没有数据返回 EAGAIN)
     *
     * 创建后, 当 SIGINT/SIGTERM 到来时, signal_fd 变为可读
     * 读取 signalfd_siginfo 结构体可获取信号详情
     */
    signal_fd = signalfd(-1, &mask, SFD_CLOEXEC | SFD_NONBLOCK);
    if (signal_fd == -1) {
        perror("signalfd");
        goto cleanup;
    }

    /* ========== 第三步: 创建 timerfd ========== */

    /* timerfd_create: 把定时器变成文件描述符
     * CLOCK_MONOTONIC: 单调时钟(不受系统时间修改影响)
     * TFD_CLOEXEC: exec 时自动关闭
     * TFD_NONBLOCK: 非阻塞模式
     *
     * 创建后, 定时器到期时 timer_fd 变为可读
     * 读取 uint64_t 可获取到期次数
     */
    timer_fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    if (timer_fd == -1) {
        perror("timerfd_create");
        goto cleanup;
    }

    /* timerfd_settime: 启动定时器
     * struct itimerspec:
     *   it_value:    首次到期时间(1秒后)
     *   it_interval: 重复间隔(每1秒)
     *
     * 这里设置为: 1秒后首次触发, 之后每1秒触发一次
     */
    struct itimerspec timer = {
        .it_value = { .tv_sec = 1, .tv_nsec = 0 },      /* 首次: 1秒后 */
        .it_interval = { .tv_sec = 1, .tv_nsec = 0 },    /* 重复: 每1秒 */
    };
    if (timerfd_settime(timer_fd, 0, &timer, NULL) == -1) {
        perror("timerfd_settime");
        goto cleanup;
    }

    /* ========== 第四步: 创建 epoll ========== */

    /* epoll_create1: 创建 epoll 实例
     * EPOLL_CLOEXEC: exec 时自动关闭
     *
     * epoll 是 Linux 高效的 I/O 多路复用机制
     * 可以同时监听多个文件描述符, 哪个有事件就处理哪个
     * 比 select/poll 更高效, 适合大量连接的场景
     */
    epoll_fd = epoll_create1(EPOLL_CLOEXEC);
    if (epoll_fd == -1) {
        perror("epoll_create1");
        goto cleanup;
    }

    /* 把 timer_fd 和 signal_fd 都加入 epoll 监听 */
    if (add_epoll_fd(epoll_fd, timer_fd, SOURCE_TIMER) == -1 ||
        add_epoll_fd(epoll_fd, signal_fd, SOURCE_SIGNAL) == -1) {
        goto cleanup;
    }

    /* ========== 第五步: 事件循环 ========== */

    printf("[service] event loop started, PID=%ld\n", (long)getpid());
    printf("[service] press Ctrl+C to stop\n");

    int running = 1;
    while (running) {
        /* epoll_wait: 阻塞等待事件发生
         * epoll_fd: epoll 实例
         * events: 事件数组, 用于接收就绪的事件
         * 4: 最多接收 4 个事件
         * -1: 无限等待(超时时间, -1=永不超时)
         *
         * 返回值: 就绪的事件数量, -1=错误
         */
        struct epoll_event events[4];
        int count = epoll_wait(epoll_fd, events, 4, -1); //阻塞等待事件发生，返回就绪的事件数量，此处无限等待
        if (count == -1) {
            /* EINTR: 被信号中断, 不是真正的错误, 继续等 */
            if (errno == EINTR) {
                continue;
            }
            perror("epoll_wait");
            goto cleanup;
        }

        /* 遍历所有就绪的事件 */
        for (int i = 0; i < count; i++) {
            /* 根据 data.u32 判断事件来源 */
            if (events[i].data.u32 == SOURCE_TIMER) {
                /* 定时器事件: 读取到期次数
                 * timer_fd 可读时, 读取 uint64_t 获取到期次数
                 * 如果多次到期(比如程序忙没来得及读), 会合并为一次读取
                 */
                uint64_t expirations;
                ssize_t n = read(timer_fd, &expirations, sizeof(expirations));    //这块是内核写入的定时器文件触发返回数，每次触发都会返回1，所以这里每次触发都会返回1
                if (n != (ssize_t)sizeof(expirations)) {
                    /* EAGAIN: 非阻塞模式下没有数据, 跳过 */
                    if (n == -1 && errno == EAGAIN) {
                        continue;
                    }
                    perror("read timerfd");
                    goto cleanup;
                }

                ticks += (int)expirations;
                printf("[timer] ticks=%d, expirations=%llu\n",
                       ticks, (unsigned long long)expirations);

                /* 达到最大 tick 次数, 退出事件循环 */
                if (max_ticks > 0 && ticks >= max_ticks) {
                    running = 0;
                }
            } else if (events[i].data.u32 == SOURCE_SIGNAL) {
                /* 信号事件: 读取信号详情
                 * signalfd_siginfo 包含信号编号、发送者 PID 等信息
                 */
                struct signalfd_siginfo info;
                ssize_t n = read(signal_fd, &info, sizeof(info));
                if (n == (ssize_t)sizeof(info)) {
                    printf("[signal] received signal %u, stopping\n",
                           info.ssi_signo);
                    running = 0;    /* 收到信号, 退出事件循环 */
                }
            }
        }
    }

    printf("[service] clean shutdown\n");
    exit_code = EXIT_SUCCESS;

cleanup:
    /* 关闭所有文件描述符, 释放资源 */
    if (epoll_fd >= 0) close(epoll_fd);
    if (timer_fd >= 0) close(timer_fd);
    if (signal_fd >= 0) close(signal_fd);
    return exit_code;
}
