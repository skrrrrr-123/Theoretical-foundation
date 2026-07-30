/*
 * supervisor.c - 简单的子进程监管器
 *
 * 学习要点:
 * 1. fork          创建子进程
 * 2. execvp        在子进程中执行新程序
 * 3. waitpid       等待子进程退出
 * 4. sigaction     安装信号处理函数
 * 5. kill          发送信号给进程
 * 6. WIFEXITED     判断子进程是否正常退出
 * 7. WIFSIGNALED   判断子进程是否被信号终止
 *
 * 监管器的作用:
 * - 启动业务程序作为子进程
 * - 监控子进程的运行状态
 * - 子进程异常退出时有限次数重启
 * - 收到终止信号时转发给子进程并安全退出
 *
 * 典型应用:
 * - 嵌入式设备的守护进程(如 procd, systemd)
 * - 服务进程的自动重启
 * - 进程异常恢复
 * - 优雅停机(SIGTERM 转发)
 *
 * 工作流程:
 *   1. 解析命令行参数(最大重启次数 + 要执行的命令)
 *   2. 安装 SIGINT/SIGTERM 信号处理函数
 *   3. 循环: fork 子进程 → execvp 执行命令 → waitpid 等待退出
 *   4. 子进程正常退出且返回 0: 监管器也退出
 *   5. 子进程异常退出: 重启计数 +1, 延迟后重启
 *   6. 达到最大重启次数: 监管器退出
 *   7. 收到终止信号: 转发给子进程, 等待子进程退出
 */

#define _POSIX_C_SOURCE 200809L    /* 启用 POSIX 标准函数 */

#include <errno.h>         /* errno, EINTR */
#include <signal.h>        /* sigaction, SIGINT, SIGTERM, kill */
#include <stdio.h>         /* printf, fprintf, perror */
#include <stdlib.h>        /* strtol, EXIT_SUCCESS, EXIT_FAILURE */
#include <string.h>        /* strcmp, memset */
#include <sys/wait.h>      /* waitpid, WIFEXITED, WEXITSTATUS, WIFSIGNALED, WTERMSIG */
#include <time.h>          /* nanosleep, struct timespec */
#include <unistd.h>        /* fork, execvp, _exit */

/*
 * 全局变量: 停止请求标志
 * volatile sig_atomic_t: 信号安全的原子类型
 * 在信号处理函数中设置, 在主循环中检查
 */
static volatile sig_atomic_t stop_requested;

/*
 * 信号处理函数: 设置停止标志
 * signal_number: 收到的信号编号(未使用)
 *
 * 信号处理函数中只能:
 * - 设置 sig_atomic_t 类型的全局变量
 * - 调用信号安全的函数(如 _exit, write)
 * 不能:
 * - 调用 printf, malloc 等非信号安全函数
 */
static void stop_handler(int signal_number)
{
    (void)signal_number;    /* 避免未使用参数警告 */
    stop_requested = 1;
}

/*
 * 安装信号处理函数
 * SIGINT:  Ctrl+C 信号
 * SIGTERM: kill 命令发送的终止信号
 * 返回:    0=成功, -1=失败
 *
 * sigaction 比 signal 更可靠:
 * - 明确指定信号处理行为
 * - 避免信号处理函数被重置
 * - 可以阻塞其他信号
 */
static int install_signal_handlers(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = stop_handler;    /* 设置处理函数 */
    sigemptyset(&action.sa_mask);        /* 不阻塞其他信号 */

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
        return -1;
    }
    return 0;
}

/*
 * 重置子进程的信号处理
 * 子进程继承父进程的信号处理函数
 * 但子进程应该使用默认的信号处理
 * 所以在 fork 后、exec 前重置信号处理
 */
static void reset_child_signals(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = SIG_DFL;    /* 恢复默认处理 */
    sigemptyset(&action.sa_mask);

    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
}

/*
 * 解析重启次数参数
 * text: 要解析的字符串
 * 返回: 解析后的整数(0-100), 失败返回-1
 */
static int parse_restart_count(const char *text)
{
    char *end = NULL;
    long value = strtol(text, &end, 10);
    if (end == text || *end != '\0' || value < 0 || value > 100) {
        return -1;
    }
    return (int)value;
}

/*
 * 重启延迟函数
 * 等待 500 毫秒, 避免频繁重启
 * 如果收到停止信号, 立即返回
 */
static void restart_delay(void)
{
    struct timespec delay = { .tv_sec = 0, .tv_nsec = 500000000L };    /* 500ms */

    /* nanosleep 可能被信号打断
     * 如果收到停止信号, 不再继续等待
     */
    while (!stop_requested &&
           nanosleep(&delay, &delay) == -1 && errno == EINTR) {
    }
}

int main(int argc, char *argv[])
{
    /* 检查命令行参数格式
     * 用法: supervisor <max_restarts> -- <command> [args...]
     * 示例: supervisor 3 -- /opt/bin/my_app --config /data/app.conf
     */
    if (argc < 4 || strcmp(argv[2], "--") != 0) {
        fprintf(stderr,
                "usage: %s <max_restarts> -- <command> [args...]\n"
                "example: %s 3 -- /opt/bin/my_app --config /data/app.conf\n",
                argv[0], argv[0]);
        return EXIT_FAILURE;
    }

    /* 解析最大重启次数 */
    int max_restarts = parse_restart_count(argv[1]);
    if (max_restarts < 0) {
        fprintf(stderr, "max_restarts must be in range 0..100\n");
        return EXIT_FAILURE;
    }

    /* 安装信号处理函数
     * 监管器需要响应 SIGINT/SIGTERM
     * 以便优雅地停止子进程
     */
    if (install_signal_handlers() == -1) {
        return EXIT_FAILURE;
    }

    /* child_argv: 子进程要执行的命令和参数
     * argv[0] = "supervisor"
     * argv[1] = "3"
     * argv[2] = "--"
     * argv[3] = "/opt/bin/my_app"  ← 命令从这里开始
     * argv[4] = "--config"
     * argv[5] = "/data/app.conf"
     */
    char **child_argv = &argv[3];
    int restarts = 0;    /* 当前重启次数 */

    /* 主循环: 持续监管子进程 */
    while (!stop_requested) {
        /* fork: 创建子进程
         * 返回值:
         * -1: 失败
         *  0: 子进程
         * >0: 父进程(返回子进程 PID)
         */
        pid_t child = fork();
        if (child == -1) {
            perror("fork");
            return EXIT_FAILURE;
        }

        if (child == 0) {
            /* 子进程分支 */

            /* 重置信号处理为默认
             * 子进程不应该继承父进程的信号处理函数
             */
            reset_child_signals();

            /* execvp: 执行新程序
             * 替换当前进程的代码、数据、堆栈
             * 成功时不返回, 失败时返回 -1
             *
             * execvp 会在 PATH 环境变量中搜索命令
             * 如果找不到, 返回 -1
             */
            execvp(child_argv[0], child_argv);

            /* execvp 失败 */
            perror("execvp");
            _exit(127);    /* 127: 命令未找到 */
        }

        /* 父进程分支 */
        printf("[supervisor] started child PID=%ld, restart=%d/%d\n",
               (long)child, restarts, max_restarts);
        fflush(stdout);

        /* 等待子进程退出
         * waitpid: 阻塞等待指定子进程
         * WUNTRACED: 也报告被停止的子进程
         *
         * 返回值:
         * -1: 错误(可能是被信号打断)
         * >0: 退出的子进程 PID
         */
        int status = 0;
        while (waitpid(child, &status, 0) == -1) {
            if (errno == EINTR) {
                /* 被信号打断
                 * 如果收到停止信号, 转发给子进程
                 */
                if (stop_requested) {
                    printf("[supervisor] forwarding SIGTERM to child %ld\n",
                           (long)child);
                    kill(child, SIGTERM);    /* 发送 SIGTERM 给子进程 */
                }
                continue;
            }
            perror("waitpid");
            return EXIT_FAILURE;
        }

        /* 检查是否收到停止信号 */
        if (stop_requested) {
            printf("[supervisor] stopped by signal\n");
            return EXIT_SUCCESS;
        }

        /* 分析子进程退出状态 */
        if (WIFEXITED(status)) {
            /* 子进程正常退出(调用 exit 或 return) */
            int exit_code = WEXITSTATUS(status);
            printf("[supervisor] child exited with code %d\n", exit_code);

            if (exit_code == 0) {
                /* 正常退出(返回 0), 监管器也正常退出 */
                return EXIT_SUCCESS;
            }

            if (restarts >= max_restarts) {
                /* 达到最大重启次数, 监管器退出 */
                fprintf(stderr, "[supervisor] restart limit reached\n");
                return exit_code;
            }
        } else if (WIFSIGNALED(status)) {
            /* 子进程被信号终止(如 SIGSEGV, SIGKILL) */
            int signal_number = WTERMSIG(status);
            printf("[supervisor] child terminated by signal %d\n", signal_number);

            if (restarts >= max_restarts) {
                /* 达到最大重启次数, 监管器退出 */
                fprintf(stderr, "[supervisor] restart limit reached\n");
                return 128 + signal_number;    /* 128 + 信号号: 约定俗成的退出码 */
            }
        }

        /* 重启计数 +1, 延迟后重启 */
        restarts++;
        restart_delay();
    }

    return EXIT_SUCCESS;
}
