/*
 * process.c - 进程控制示例
 *
 * 学习要点:
 * 1. fork()  创建子进程
 * 2. exec()  执行外部程序
 * 3. wait()  等待子进程结束
 * 4. getpid()/getppid()  获取进程ID
 * 5. 管道 pipe()  进程间通信
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>   /* wait, waitpid */
#include <errno.h>

/* 演示fork: 创建子进程 */
static void fork_demo(void)
{
    pid_t pid;

    printf("[INFO] fork前: 我是进程 PID=%d, 父进程 PPID=%d\n",
           getpid(), getppid());

    /* fork() 会把当前进程复制一份
     * 父进程中: 返回子进程的PID（正数）
     * 子进程中: 返回0
     * 失败: 返回-1
     */
    /* fork 前刷新 stdio，避免父子进程重复输出缓冲区中的内容。 */
    fflush(NULL);
    pid = fork();

    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        /* 子进程走这里 */
        printf("[子进程] PID=%d, 父进程 PPID=%d\n", getpid(), getppid());
        printf("[子进程] 我是fork出来的, 做点事情就退出\n");
        exit(0);  /* 子进程退出 */
    } else {
        /* 父进程走这里 */
        printf("[父进程] 我创建了子进程 PID=%d\n", pid);

        /* wait() 等待子进程结束
         * 不等待的话, 子进程会变成"僵尸进程"
         * 返回值: 结束的子进程PID
         */
        int status;
        pid_t child = wait(&status);
        printf("[父进程] 子进程 %d 已结束, 退出状态: %d\n",
               child, WEXITSTATUS(status));
    }
}

/* 演示exec: 用子进程执行外部命令 */
static void exec_demo(void)
{
    fflush(NULL);
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        /* 子进程 */
        printf("[子进程] 准备执行 ls -l /tmp\n");

        /* execlp() 执行外部程序
         * "ls"      → 程序名, 会在PATH中查找
         * "ls"      → argv[0], 程序名本身
         * "-l"      → argv[1]
         * "/tmp"    → argv[2]
         * NULL      → 参数列表结束标志
         *
         * 执行成功: 当前进程被替换, 不会返回
         * 执行失败: 返回-1
         */
        execlp("ls", "ls", "-l", "/tmp", NULL);

        /* 只有exec失败才会走到这里 */
        perror("execlp");
        exit(1);
    } else {
        /* 父进程等待 */
        int status;
        wait(&status);
        printf("[父进程] ls命令执行完毕\n");
    }
}

/* 演示管道: 父子进程间通信 */
static void pipe_demo(void)
{
    int pipefd[2];  /* pipefd[0]=读端, pipefd[1]=写端 */

    /* 创建管道 */
    if (pipe(pipefd) < 0) {
        perror("pipe");
        return;
    }

    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        /* 子进程: 写数据到管道 */
        close(pipefd[0]);  /* 关闭读端, 子进程只写 */

        const char *msg = "你好, 父进程! 我是子进程发的消息\n";
        size_t remaining = strlen(msg);
        const char *cursor = msg;

        while (remaining > 0) {
            ssize_t written = write(pipefd[1], cursor, remaining);
            if (written > 0) {
                cursor += written;    //从结束位置继续写
                remaining -= (size_t)written;
            } else if (written == -1 && errno == EINTR) {
                continue;
            } else {
                perror("write pipe");
                close(pipefd[1]);
                exit(1);
            }
        }
        printf("[子进程] 已写入管道: %s", msg);

        close(pipefd[1]);  /* 写完关闭写端 */
        exit(0);
    } else {
        /* 父进程: 从管道读数据 */
        close(pipefd[1]);  /* 关闭写端, 父进程只读 */

        char buf[256];
        ssize_t n = read(pipefd[0], buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            printf("[父进程] 从管道读取: %s", buf);
        }

        close(pipefd[0]);  /* 读完关闭读端 */
        wait(NULL);         /* 等待子进程 */
    }
}

/* 演示多个子进程 */
static void multi_fork_demo(void)
{
    int i;

    printf("[INFO] 创建3个子进程\n");
    fflush(NULL);

    for (i = 0; i < 3; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            return;
        }

        if (pid == 0) {
            /* 子进程: 做点事然后退出, 返回自己的编号 */
            printf("[子进程%d] PID=%d 开始工作\n", i, getpid());
            sleep(1);  /* 模拟工作 */
            printf("[子进程%d] PID=%d 工作完成\n", i, getpid());
            exit(i);   /* 用退出状态返回编号 */
        }
    }

    /* 父进程等待所有子进程 */
    printf("[父进程] 等待所有子进程...\n");
    for (i = 0; i < 3; i++) {
        int status;
        pid_t child = wait(&status);
        printf("[父进程] 子进程 %d 结束, 状态: %d\n",
               child, WEXITSTATUS(status));
    }
    printf("[父进程] 所有子进程已结束\n");
}

int main(int argc, char *argv[])
{
    int choice = 0;

    if (argc > 1)
        choice = atoi(argv[1]); // 将命令行参数转换为整数

    printf("=== 进程控制演示 ===\n");
    printf("用法: %s [1-4]\n", argv[0]);
    printf("  1 - fork创建子进程\n");
    printf("  2 - exec执行外部命令\n");
    printf("  3 - pipe管道通信\n");
    printf("  4 - 多子进程\n\n");

    switch (choice) {
        case 1: fork_demo(); break;
        case 2: exec_demo(); break;
        case 3: pipe_demo(); break;
        case 4: multi_fork_demo(); break;
        default:
            printf("请选择 1-4, 例如: %s 1\n", argv[0]);
            break;
    }

    return 0;
}
