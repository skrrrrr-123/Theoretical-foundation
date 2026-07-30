# Linux 系统编程指南（嵌入式方向）

## 一、文件 I/O（最基础）

Linux 中一切皆文件——普通文件、设备、管道、socket 都用同一套 I/O 接口。

### 1.1 基本文件操作

```c
#include <stdio.h>
#include <fcntl.h>      // open
#include <unistd.h>     // read, write, close
#include <string.h>
#include <errno.h>      // perror

int main(void) {
    // ===== 写文件 =====
    int fd = open("test.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);                                     //所有者可读写，其他成员只能读
    if (fd == -1) {
        perror("open 写");                                                                // 打印错误原因，形式为   “open写：错误信息”
        return 1;
    }

    const char *msg = "Hello, Linux!\n";
    ssize_t n = write(fd, msg, strlen(msg));                           // ssize_t 有符号整数类型  read和write都是返回字节数，错误返回-1
    printf("写了 %zd 字节\n", n);
    close(fd);

    // ===== 读文件 =====
    fd = open("test.txt", O_RDONLY);
    if (fd == -1) {
        perror("open 读");
        return 1;
    }

    char buf[128] = {0};
    n = read(fd, buf, sizeof(buf) - 1);
    printf("读到 %zd 字节: %s", n, buf);
    close(fd);

    return 0;
}
```

**open 标志位：**

| 标志 | 含义 |
|------|------|
| `O_RDONLY` | 只读 |
| `O_WRONLY` | 只写 |
| `O_RDWR` | 读写 |
| `O_CREAT` | 文件不存在则创建 |
| `O_TRUNC` | 打开时清空 |
| `O_APPEND` | 追加写入 |
| `O_EXCL` | 与 O_CREAT 配合，文件必须不存在 |

### 1.2 文件偏移与随机访问

```c
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

int main(void) {
    // 创建测试文件
    int fd = open("data.bin", O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd == -1) { perror("open"); return 1; }

    // 写入数据：10, 20, 30, 40, 50
    int nums[] = {10, 20, 30, 40, 50};
    write(fd, nums, sizeof(nums));                                           //这块写小数据没问题，大数据需要用循环分批写入

    // 移动到第 2 个 int（偏移 8 字节）处读取                                                           pos为当前光标位置处
    off_t pos = lseek(fd, 2 * sizeof(int), SEEK_SET);
    printf("文件偏移到: %ld\n", (long)pos);

    int val;
    read(fd, &val, sizeof(val));
    printf("读到的值: %d\n", val);   // 30

    // 查看文件大小
    off_t size = lseek(fd, 0, SEEK_END);               //这块就相当于光标移动到了最后一个数据位置后面，因此光标位置即文件大小
    printf("文件大小: %ld 字节\n", (long)size);                         //后续会了解到，可以使用st结构体来查看文件大小更方便

    close(fd);
    return 0;
}
```

`lseek` 参数说明：
- `SEEK_SET`：从文件开头算
- `SEEK_CUR`：从当前位置算
- `SEEK_END`：从文件末尾算

### 1.3 文件信息与权限

```c
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>

int main(int argc, char *argv[]) {                             //这两个参数依次是，参数数量以及具体参数 eg：./program "my file.txt"   # 被识别                                                                      为1个参数，./program my file.txt     # 被识别为2个参数（my 和 file.txt）
    if (argc < 2) {
        printf("用法: %s <文件路径>\n", argv[0]);
        return 1;
    }

    struct stat st;
    if (stat(argv[1], &st) == -1) {                                         //将文件信息传入st结构体内，一般第一位是文件路径
        perror("stat");
        return 1;
    }

    printf("文件名:   %s\n", argv[1]);
    printf("大小:     %ld 字节\n", (long)st.st_size);
    printf("权限:     %o\n", st.st_mode & 0777);   // 八进制权限
    printf("硬链接数: %ld\n", (long)st.st_nlink);
    printf("所有者:   %d\n", st.st_uid);
    printf("修改时间: %s", ctime(&st.st_mtime));                    //这块就是利用st结构体来进行访问文件的各种信息

    // 判断文件类型
    if (S_ISREG(st.st_mode))  printf("类型: 普通文件\n");
    if (S_ISDIR(st.st_mode))  printf("类型: 目录\n");
    if (S_ISCHR(st.st_mode))  printf("类型: 字符设备\n");
    if (S_ISBLK(st.st_mode))  printf("类型: 块设备\n");
    if (S_ISFIFO(st.st_mode)) printf("类型: 管道\n");
    if (S_ISLNK(st.st_mode))  printf("类型: 符号链接\n");
    if (S_ISSOCK(st.st_mode)) printf("类型: Socket\n");  // 网络套接字
    if (S_ISWHT(st.st_mode))  printf("类型: 白出（Whiteout）\n"); // 特殊，极少用    

    return 0;
}
```

```bash
gcc info.c -o info
./info /etc/passwd
```

---

## 二、进程

### 2.1 进程基本概念

每个进程有独立的内存空间，有唯一的 PID（进程 ID）。

```c
#include <stdio.h>
#include <unistd.h>

int main(void) {
    printf("当前进程 PID:  %d\n", getpid());
    printf("父进程 PPID:   %d\n", getppid());
    printf("用户 UID:      %d\n", getuid());
    printf("有效用户 EUID: %d\n", geteuid());

    return 0;
}
```

### 2.2 fork — 创建子进程

```c
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>

int main(void) {
    printf("fork 前: PID=%d\n", getpid());

    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        // 子进程：fork 返回 0
        printf("[子进程] PID=%d, PPID=%d\n", getpid(), getppid());
        sleep(1);
        printf("[子进程] 结束\n");
    } else {
        // 父进程：fork 返回子进程的 PID
        printf("[父进程] PID=%d, 子进程PID=%d\n", getpid(), pid);

        int status;
        waitpid(pid, &status, 0);   // 等待子进程结束
        printf("[父进程] 子进程退出状态: %d\n", WEXITSTATUS(status));                             //一般WEXITSTATUS(status)返回为0代表成功
    }

    return 0;
}
```

输出示例：
```
fork 前: PID=1234
[父进程] PID=1234, 子进程PID=1235
[子进程] PID=1235, PPID=1234
[子进程] 结束
[父进程] 子进程退出状态: 0
```

**fork 关键点：**
- 调用一次，返回两次（父进程返回子进程 PID，子进程返回 0）
- 子进程是父进程的**副本**（代码、数据、堆栈都复制）
- fork 之后父子进程**各自独立运行**，执行顺序不确定

### 2.3 exec — 替换进程映像

```c
#include <stdio.h>
#include <unistd.h>

int main(void) {
    printf("当前 PID: %d\n", getpid());

    // 用 ls 命令替换当前进程
    char *args[] = {"ls", "-la", "/tmp", NULL};
    execvp("ls", args);                            //先在目录下寻找ls文件，然后参数是args数组内部，相当于终端执行ls -la /tmp

    // 如果 execvp 成功，下面的代码不会执行
    // 因为进程已经被 ls 替换了
    perror("execvp");   // 只有失败才会到这里
    return 1;
}
```

**exec 家族：**

| 函数 | 说明 |
|------|------|
| `execl(path, arg0, arg1, ..., NULL)` | 参数逐个列出 |
| `execv(path, argv[])` | 参数放数组里 |
| `execlp(file, arg0, ..., NULL)` | 在 PATH 中搜索，参数逐个列出 |
| `execvp(file, argv[])` | 在 PATH 中搜索，参数放数组 |
| `execle(path, arg0, ..., NULL, envp[])` | 指定环境变量 |
| `execve(path, argv[], envp[])` | 系统调用，其他都是库函数封装 |

### 2.4 fork + exec 实现 Shell

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

#define MAX_ARGS 64

int main(void) {
    char line[256];

    while (1) {
        printf("mysh> ");
        fflush(stdout);                                                                                      //强制刷新

        if (fgets(line, sizeof(line), stdin) == NULL) break;                                          //获取命令行的输入

        // 去掉换行符
        line[strcspn(line, "\n")] = '\0';

        if (strcmp(line, "exit") == 0) break;
        if (strlen(line) == 0) continue;

        // 解析参数
        char *args[MAX_ARGS];
        int i = 0;
        args[i] = strtok(line, " ");
        while (args[i] != NULL && i < MAX_ARGS - 1) {
            i++;
            args[i] = strtok(NULL, " ");                                                    //从上次分割的地方继续分割
        }

        // fork 子进程执行命令
        pid_t pid = fork();
        if (pid == 0) {
            execvp(args[0], args);   //分别是类似于ls，ls -la /tmp
            perror(args[0]);   // 执行失败
            exit(1);
        } else if (pid > 0) {
            int status;
            waitpid(pid, &status, 0);
        } else {
            perror("fork");
        }
    }

    printf("退出 shell\n");
    return 0;
}
```

```bash
gcc mysh.c -o mysh
./mysh
mysh> ls -la
mysh> echo hello
mysh> exit
```

### 2.5 孤儿进程与僵尸进程

```c
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

// 孤儿进程演示：父进程先退出，子进程变成孤儿
void orphan_demo(void) {
    pid_t pid = fork();
    if (pid == 0) {
        printf("[子进程] PID=%d, PPID=%d\n", getpid(), getppid());
        sleep(2);
        // 父进程已退出，子进程被 init/systemd 收养
        printf("[子进程] PPID 变为: %d (被 init 收养)\n", getppid());
    } else {
        printf("[父进程] 退出\n");
        exit(0);   // 父进程立刻退出
    }
}

// 僵尸进程：子进程退出，父进程没有 wait
void zombie_demo(void) {
    pid_t pid = fork();
    if (pid == 0) {
        printf("[子进程] 退出\n");
        exit(0);
    } else {
        printf("[父进程] 子进程 PID=%d 已退出，但不 wait\n", pid);
        printf("[父进程] 此时子进程变成僵尸（Z 状态）\n");
        sleep(10);   // 期间用 ps aux | grep Z 查看
        waitpid(pid, NULL, 0);   // 最终回收
        printf("[父进程] 僵尸已回收\n");
    }
}

int main(int argc, char *argv[]) {
    if (argc > 1 && strcmp(argv[1], "zombie") == 0) {
        zombie_demo();
    } else {
        orphan_demo();
    }
    return 0;
}
```

---

## 三、线程

进程是操作系统分配资源的基本单位，每个进程有独立的内存空间，进程之间互不影响但通信成本高；线程是 CPU 调度的基本单位，同一进程内的线程共享内存空间（全局变量、堆、文件描述符等），只有栈是各自独立的，线程之间通信方便但需要加锁防止数据竞争。创建和切换线程的开销远小于进程。简单理解：进程是独立的房子，线程是房子里的多个住户，住户共享客厅厨房但各有各的卧室。

### 3.1 线程基本操作

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

// 线程函数
void *thread_func(void *arg) {
    int id = *(int *)arg;
    printf("[线程 %d] 开始运行, TID: %ld\n", id, (long)pthread_self());

    for (int i = 0; i < 3; i++) {
        printf("[线程 %d] 工作中... %d\n", id, i);
        usleep(500000);   // 500ms
    }

    printf("[线程 %d] 结束\n", id);

    int *result = malloc(sizeof(int));
    *result = id * 100;
    return result;   // 返回结果
}

int main(void) {
    pthread_t threads[3];         //创建的三个线程
    int ids[3] = {1, 2, 3};       //传入线程函数的参数

    // 创建线程
    for (int i = 0; i < 3; i++) {
        if (pthread_create(&threads[i], NULL, thread_func, &ids[i]) != 0) {                  //一般创建线程后会直接进入线程函数
            perror("pthread_create");
            return 1;
        }
        printf("[主线程] 创建线程 %d\n", ids[i]);
    }

    // 等待所有线程结束
    for (int i = 0; i < 3; i++) {
        void *retval;
        pthread_join(threads[i], &retval);                                                      //申请的那片内存，后续需要回收
        printf("[主线程] 线程 %d 返回值: %d\n", ids[i], *(int *)retval);
        free(retval);
    }

    printf("[主线程] 所有线程结束\n");
    return 0;
}
```

```bash
gcc thread.c -o thread -lpthread                                                                                 #线程库 -l
./thread
```

### 3.2 互斥锁（Mutex）

防止多个线程同时访问共享数据：

```c
#include <stdio.h>
#include <pthread.h>

int counter = 0;              // 共享变量
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;                                                     //将互斥锁变为待使用状态

void *increment(void *arg) {
    int times = *(int *)arg;
    for (int i = 0; i < times; i++) {
        pthread_mutex_lock(&lock);      // 加锁
        counter++;                      // 临界区进行操作
        pthread_mutex_unlock(&lock);    // 解锁
    }
    return NULL;
}

int main(void) {
    pthread_t t1, t2;
    int n = 100000;

    pthread_create(&t1, NULL, increment, &n);                                                             //n是传入函数的参数
    pthread_create(&t2, NULL, increment, &n);

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    printf("期望: %d, 实际: %d\n", n * 2, counter);
    // 不加锁的话实际值会小于 200000（数据竞争）

    pthread_mutex_destroy(&lock);  
    return 0;
}
```

### 3.3 条件变量（Condition Variable）

线程间的等待/通知机制：

```c
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

#define QUEUE_SIZE 10

int queue[QUEUE_SIZE];
int count = 0;

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t  cond = PTHREAD_COND_INITIALIZER;            //用于消费者和生产者之间的消息通知，两线程之间的

void *producer(void *arg) {
    for (int i = 0; i < 20; i++) {
        pthread_mutex_lock(&lock);

        while (count >= QUEUE_SIZE) {
            pthread_cond_wait(&cond, &lock);   // 队列满，等待消费者，挂起，然后释放锁
        }

        queue[count++] = i;
        printf("[生产者] 生产 %d, 队列长度: %d\n", i, count);

        pthread_cond_signal(&cond);   // 通知消费者   这个函数只唤醒一个线程，cond上的
        pthread_mutex_unlock(&lock);

        usleep(100000);   // 100ms
    }
    return NULL;
}

void *consumer(void *arg) {
    for (int i = 0; i < 20; i++) {
        pthread_mutex_lock(&lock);

        while (count <= 0) {
            pthread_cond_wait(&cond, &lock);   // 队列空，等待生产者
        }

        int val = queue[--count];
        printf("[消费者] 消费 %d, 队列长度: %d\n", val, count);

        pthread_cond_signal(&cond);   // 通知生产者
        pthread_mutex_unlock(&lock);

        usleep(200000);   // 200ms
    }
    return NULL;
}

int main(void) {
    pthread_t prod, cons;

    pthread_create(&prod, NULL, producer, NULL);
    pthread_create(&cons, NULL, consumer, NULL);

    pthread_join(prod, NULL);
    pthread_join(cons, NULL);

    pthread_mutex_destroy(&lock);
    pthread_cond_destroy(&cond);

    return 0;
}
```

---

## 四、信号（Signal）

### 4.1 常见信号

| 信号      | 触发方式                                 |
| --------- | ---------------------------------------- |
| `SIGINT`  | 键盘按 Ctrl+C                            |
| `SIGTERM` | 终端执行 `kill <PID>`                    |
| `SIGKILL` | 终端执行 `kill -9 <PID>`                 |
| `SIGUSR1` | 终端执行 `kill -USR1 <PID>`              |
| `SIGUSR2` | 终端执行 `kill -USR2 <PID>`              |
| `SIGSEGV` | 程序访问非法内存（段错误），系统自动发送 |
| `SIGALRM` | `alarm()` 定时器到期，系统自动发送       |
| `SIGCHLD` | 子进程退出，系统自动发送                 |

| 信号 | 编号 | 默认行为 | 说明 |
|------|------|---------|------|
| `SIGINT` | 2 | 终止 | Ctrl+C |
| `SIGTERM` | 15 | 终止 | `kill` 命令默认信号 |
| `SIGKILL` | 9 | 终止 | 无法捕获，强制杀死 |
| `SIGSEGV` | 11 | 终止 | 段错误（内存非法访问） |
| `SIGCHLD` | 17 | 忽略 | 子进程状态变化 |
| `SIGALRM` | 14 | 终止 | `alarm()` 定时器到时 |
| `SIGUSR1` | 10 | 终止 | 用户自定义信号 |

### 4.2 信号处理

```c
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>

volatile int running = 1;

void sigint_handler(int sig) {
    printf("\n收到 SIGINT (Ctrl+C), sig=%d\n", sig);
    printf("优雅退出中...\n");
    running = 0;   // 设置退出标志
}

void sigusr1_handler(int sig) {
    printf("收到 SIGUSR1, sig=%d\n", sig);
    printf("执行用户自定义操作\n");
}

int main(void) {
    // 注册信号处理函数
    signal(SIGINT,  sigint_handler);
    signal(SIGUSR1, sigusr1_handler);

    printf("PID: %d\n", getpid());
    printf("按 Ctrl+C 发送 SIGINT\n");
    printf("在另一个终端执行: kill -USR1 %d\n", getpid());

    int count = 0;
    while (running) {
        printf("运行中... %d\n", count++);
        sleep(1);
    }

    printf("程序退出\n");
    return 0;
}
```

### 4.3 定时器

```c
#include <stdio.h>
#include <signal.h>
#include <unistd.h>

int count = 0;

void alarm_handler(int sig) {
    count++;
    printf("定时器触发 #%d (PID=%d)\n", count, getpid());

    if (count < 5) {
        alarm(2);   // 再次设置 2 秒后触发
    } else {
        printf("定时器结束\n");
    }
}

int main(void) {
    signal(SIGALRM, alarm_handler);
    alarm(2);   // 2 秒后触发 SIGALRM

    printf("等待定时器...\n");

    while (count < 5) {
        pause();                               													// 挂起等待信号，cpu休息，直到信号到来
    }

    return 0;
}
```

### 4.4 sigaction（推荐用法）

`signal` 在不同系统上行为不一致，`sigaction` 更可靠：

```c
#include <stdio.h>               //这个可以获取发送者的信息
#include <signal.h>
#include <unistd.h>
#include <string.h>

void handler(int sig, siginfo_t *info, void *context) {
    printf("收到信号 %d\n", sig);
    printf("发送者 PID: %d\n", info->si_pid);
    printf("发送者 UID: %d\n", info->si_uid);
}

int main(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));   //先清0

    sa.sa_sigaction = handler;     // 使用三参数版本，对应函数
    sa.sa_flags = SA_SIGINFO;      // 启用 siginfo_t，必须启用这个
    sigemptyset(&sa.sa_mask);      // 清空屏蔽集，表示在处理器执行期间，不屏蔽任何其他信号

    sigaction(SIGUSR1, &sa, NULL);

    printf("PID: %d, 等待 SIGUSR1...\n", getpid());
    pause();

    return 0;
}
```

---

## 五、进程间通信（IPC）

### 5.1 管道（Pipe）

这个属于匿名通道

父子进程之间的单向通信：

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

int main(void) {
    int pipefd[2];   // pipefd[0]=读端, pipefd[1]=写端

    if (pipe(pipefd) == -1) {                               // pipe() 系统调用创建一个单向管道（数据只能从写端流向读端）
        perror("pipe");
        return 1;
    }

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        // 子进程：写入数据
        close(pipefd[0]);   // 关闭读端

        const char *msg = "Hello from child!";
        write(pipefd[1], msg, strlen(msg) + 1);
        printf("[子进程] 发送: %s\n", msg);

        close(pipefd[1]);
        exit(0);
    } else {
        // 父进程：读取数据
        close(pipefd[1]);   // 关闭写端

        char buf[128] = {0};
        read(pipefd[0], buf, sizeof(buf));
        printf("[父进程] 收到: %s\n", buf);

        close(pipefd[0]);
        waitpid(pid, NULL, 0);
    }

    return 0;
}
```

### 5.2 命名管道（FIFO）

无关进程之间也能通信：

```c
// === 写端 fifo_writer.c ===
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string.h>

int main(void) {
    // 创建 FIFO（如果不存在）
    mkfifo("/tmp/myfifo", 0666);

    int fd = open("/tmp/myfifo", O_WRONLY);                                                                     //阻塞管道等待读端
    printf("已连接，可以发送消息\n");

    char msg[256];
    while (1) {
        printf("输入: ");
        fgets(msg, sizeof(msg), stdin);
        write(fd, msg, strlen(msg));
    }

    close(fd);
    return 0;
}
```

```c
// === 读端 fifo_reader.c ===
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

int main(void) {
    int fd = open("/tmp/myfifo", O_RDONLY);                                                                    //阻塞管道等待写端
    printf("等待消息...\n");

    char buf[256];
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        printf("收到: %s", buf);
    }

    close(fd);
    return 0;
}
```

```bash
# 终端1
gcc fifo_writer.c -o writer && ./writer

# 终端2
gcc fifo_reader.c -o reader && ./reader
```

### 5.3 共享内存

最快的 IPC 方式，多个进程直接访问同一块内存：

```c
// === 写端 shm_write.c ===
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>

typedef struct {
    int id;
    char name[32];
    float value;
} sensor_data_t;

int main(void) {
    // 创建共享内存
    key_t key = ftok("/tmp", 65);                  // key: 唯一标识符（所有进程使用相同 key）
    int shmid = shmget(key, sizeof(sensor_data_t), 0666 | IPC_CREAT);   //shmid 共享内存 ID
    if (shmid == -1) { perror("shmget"); return 1; }

    // 映射到进程地址空间
    sensor_data_t *data = (sensor_data_t *)shmat(shmid, NULL, 0);
    if (data == (void *)-1) { perror("shmat"); return 1; }

    // 写入数据
    data->id = 1;
    strcpy(data->name, "温度传感器");
    data->value = 25.6;

    printf("已写入: ID=%d, Name=%s, Value=%.1f\n",
           data->id, data->name, data->value);

    shmdt(data);   // 解除映射
    return 0;
}
```

```c
// === 读端 shm_read.c ===
#include <stdio.h>
#include <sys/ipc.h>
#include <sys/shm.h>

typedef struct {
    int id;
    char name[32];
    float value;
} sensor_data_t;

int main(void) {
    key_t key = ftok("/tmp", 65);
    int shmid = shmget(key, sizeof(sensor_data_t), 0666);
    if (shmid == -1) { perror("shmget"); return 1; }

    sensor_data_t *data = (sensor_data_t *)shmat(shmid, NULL, 0);
    if (data == (void *)-1) { perror("shmat"); return 1; }

    printf("读取到: ID=%d, Name=%s, Value=%.1f\n",
           data->id, data->name, data->value);

    shmdt(data);

    // 不再需要时删除共享内存
    // shmctl(shmid, IPC_RMID, NULL);

    return 0;
}
```

### 5.4 消息队列

```c
// === 发送端 msg_send.c ===
#include <stdio.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>

typedef struct {
    long mtype;          // 消息类型（必须 > 0）
    char mtext[256];     // 消息内容
} message_t;

int main(void) {
    key_t key = ftok("/tmp", 66);
    int msqid = msgget(key, 0666 | IPC_CREAT);

    message_t msg;
    msg.mtype = 1;   // 类型 1
    strcpy(msg.mtext, "温度过高警告: 85°C");

    msgsnd(msqid, &msg, strlen(msg.mtext) + 1, 0);
    printf("已发送: %s\n", msg.mtext);

    msg.mtype = 2;   // 类型 2
    strcpy(msg.mtext, "湿度过低警告: 20%");
    msgsnd(msqid, &msg, strlen(msg.mtext) + 1, 0);
    printf("已发送: %s\n", msg.mtext);

    return 0;
}
```

```c
// === 接收端 msg_recv.c ===
#include <stdio.h>
#include <sys/ipc.h>
#include <sys/msg.h>

typedef struct {
    long mtype;
    char mtext[256];
} message_t;

int main(void) {
    key_t key = ftok("/tmp", 66);
    int msqid = msgget(key, 0666);

    message_t msg;

    // 接收类型 1 的消息
    msgrcv(msqid, &msg, sizeof(msg.mtext), 1, 0);
    printf("收到类型1: %s\n", msg.mtext);

    // 接收类型 2 的消息
    msgrcv(msqid, &msg, sizeof(msg.mtext), 2, 0);
    printf("收到类型2: %s\n", msg.mtext);

    // 删除消息队列
    msgctl(msqid, IPC_RMID, NULL);

    return 0;
}
```

---

## 六、Socket 网络编程

### 6.1 TCP 客户端/服务器

```c
// === server.c ===
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#define PORT 8888    //先定义的端口

int main(void) {
    // 1. 创建 socket
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) { perror("socket"); return 1; }

    // 允许端口复用（解决 "Address already in use"）
    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // 2. 绑定地址
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(PORT),
        .sin_addr.s_addr = INADDR_ANY,    // 监听所有网卡
    };
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind"); close(server_fd); return 1;
    }

    // 3. 监听
    if (listen(server_fd, 5) == -1) {
        perror("listen"); close(server_fd); return 1;
    }
    printf("服务器监听端口 %d...\n", PORT);

    // 4. 接受连接
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);
    int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
    if (client_fd == -1) {
        perror("accept"); close(server_fd); return 1;
    }
    printf("客户端连接: %s:%d\n",
           inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));

    // 5. 收发数据
    char buf[256];
    ssize_t n = read(client_fd, buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        printf("收到: %s", buf);
        write(client_fd, "OK\n", 3);
    }

    close(client_fd);
    close(server_fd);
    return 0;
}
```

```c
// === client.c ===
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#define PORT 8888

int main(void) {
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd == -1) { perror("socket"); return 1; }

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(PORT),
    };
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("connect"); close(sock_fd); return 1;
    }
    printf("已连接服务器\n");

    // 发送数据
    write(sock_fd, "Hello Server!\n", 14);

    // 接收回复
    char buf[256];
    ssize_t n = read(sock_fd, buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        printf("服务器回复: %s", buf);
    }

    close(sock_fd);
    return 0;
}
```

```bash
gcc server.c -o server
gcc client.c -o client

# 终端1
./server

# 终端2
./client
```

### 6.2 UDP 通信

```c
// === udp_server.c ===
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

int main(void) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(9999),
        .sin_addr.s_addr = INADDR_ANY,
    };
    bind(fd, (struct sockaddr *)&addr, sizeof(addr));

    printf("UDP 服务器监听端口 9999...\n");

    char buf[256];
    struct sockaddr_in client;
    socklen_t len = sizeof(client);

    ssize_t n = recvfrom(fd, buf, sizeof(buf) - 1, 0,
                         (struct sockaddr *)&client, &len);
    buf[n] = '\0';
    printf("收到来自 %s:%d: %s",
           inet_ntoa(client.sin_addr), ntohs(client.sin_port), buf);

    sendto(fd, "ACK\n", 4, 0, (struct sockaddr *)&client, len);

    close(fd);
    return 0;
}
```

```c
// === udp_client.c ===
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

int main(void) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(9999),
    };
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    sendto(fd, "Hello UDP!\n", 11, 0,
           (struct sockaddr *)&addr, sizeof(addr));

    char buf[256];
    ssize_t n = recvfrom(fd, buf, sizeof(buf) - 1, 0, NULL, NULL);
    buf[n] = '\0';
    printf("服务器回复: %s", buf);

    close(fd);
    return 0;
}
```

---

## 七、多路复用（select/poll/epoll）

同时监听多个文件描述符，常用于高并发服务器：

### 7.1 select

```c
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/select.h>

int main(void) {
    fd_set readfds;                      // 文件描述符集合（位图）
    struct timeval tv;
    char buf[256];                // 数据缓冲区

    printf("请输入文本（5秒超时）: ");
    fflush(stdout);

    FD_ZERO(&readfds);
    FD_SET(STDIN_FILENO, &readfds);   // 监听标准输入

    tv.tv_sec = 5;
    tv.tv_usec = 0;

    int ret = select(STDIN_FILENO + 1, &readfds, NULL, NULL, &tv);

    if (ret == -1) {
        perror("select");
    } else if (ret == 0) {
        printf("\n超时！没有输入\n");
    } else {
        if (FD_ISSET(STDIN_FILENO, &readfds)) {                             //FD_ISSET() 检查哪个 fd 就绪
            ssize_t n = read(STDIN_FILENO, buf, sizeof(buf) - 1);
            buf[n] = '\0';
            printf("你输入了: %s", buf);
        }
    }

    return 0;
}
```

### 7.2 epoll（Linux 独有，性能最好）

```c
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/epoll.h>
 //先创建实例，然后注册 fd，之后反复使用
int main(void) {
    int epfd = epoll_create1(0);

    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.fd = STDIN_FILENO;
    epoll_ctl(epfd, EPOLL_CTL_ADD, STDIN_FILENO, &ev);

    printf("请输入文本（等待 epoll 事件）: ");
    fflush(stdout);

    struct epoll_event events[1];
    int nfds = epoll_wait(epfd, events, 1, 5000);   // 5秒超时

    if (nfds == -1) {
        perror("epoll_wait");
    } else if (nfds == 0) {
        printf("超时\n");
    } else {
        char buf[256];
        ssize_t n = read(events[0].data.fd, buf, sizeof(buf) - 1);     //从就绪的fd里面读取，存放到buf里
        buf[n] = '\0';
        printf("你输入了: %s", buf);
    }

    close(epfd);
    return 0;
}
```

---

## 八、设备文件操作（嵌入式核心）

### 8.1 串口通信

```c
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>

int open_serial(const char *device, int baudrate) {
    int fd = open(device, O_RDWR | O_NOCTTY);
    if (fd == -1) {
        perror("open serial");
        return -1;
    }

    struct termios tty;
    memset(&tty, 0, sizeof(tty));                 														//整个结构体清零，初始化
    tcgetattr(fd, &tty);                         																 //读取当前配置

    // 设置波特率
    speed_t speed;
    switch (baudrate) {
        case 9600:   speed = B9600;   break;
        case 115200: speed = B115200; break;
        default:     speed = B9600;   break;
    }
    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);                                      										//设置串口/终端的波特率

    // 8N1（8数据位，无校验，1停止位）
    tty.c_cflag &= ~PARENB;    // 无校验
    tty.c_cflag &= ~CSTOPB;    // 1 停止位
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;         // 8 数据位
    tty.c_cflag |= CREAD | CLOCAL;   // 启用接收，忽略 modem 控制线

    // 原始模式
    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_oflag &= ~OPOST;

    tty.c_cc[VMIN]  = 1;    // 最少读 1 字节
    tty.c_cc[VTIME] = 0;   // 不超时

    tcsetattr(fd, TCSANOW, &tty);                                                                //将修改后的终端属性写回内核并立即生效
    return fd;
}

int main(void) {
    int fd = open_serial("/dev/ttyUSB0", 115200);
    if (fd == -1) return 1;

    // 发送数据
    const char *cmd = "AT\r\n";
    write(fd, cmd, strlen(cmd));
    printf("发送: %s", cmd);

    // 接收回复
    char buf[256];
    usleep(100000);   // 等待 100ms
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        printf("收到: %s", buf);
    }

    close(fd);
    return 0;
}
```

### 8.2 GPIO 操作（通过 sysfs）

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

int gpio_export(int pin) {
    int fd = open("/sys/class/gpio/export", O_WRONLY);
    if (fd == -1) return -1;
    char buf[8];
    int len = snprintf(buf, sizeof(buf), "%d", pin);              //指定pin
    write(fd, buf, len);
    close(fd);
    return 0;
}

int gpio_set_direction(int pin, const char *dir) {        //dir为in或者out来控制方向
    char path[64];
    snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/direction", pin);
    int fd = open(path, O_WRONLY);
    if (fd == -1) return -1;
    write(fd, dir, strlen(dir));
    close(fd);
    return 0;
}

int gpio_write(int pin, int value) {
    char path[64];
    snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/value", pin);
    int fd = open(path, O_WRONLY);
    if (fd == -1) return -1;
    write(fd, value ? "1" : "0", 1);
    close(fd);
    return 0;
}

int gpio_read(int pin) {
    char path[64];
    snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/value", pin);
    int fd = open(path, O_RDONLY);
    if (fd == -1) return -1;
    char val;
    read(fd, &val, 1);
    close(fd);
    return val - '0';
}

int main(void) {
    int pin = 18;

    gpio_export(pin);
    usleep(100000);   // 等待 sysfs 创建节点
    gpio_set_direction(pin, "out");

    // LED 闪烁 5 次
    for (int i = 0; i < 5; i++) {
        gpio_write(pin, 1);
        printf("LED ON\n");
        usleep(500000);
        gpio_write(pin, 0);
        printf("LED OFF\n");
        usleep(500000);
    }

    return 0;
}
```

---

## 九、守护进程（Daemon）

后台运行的进程，不依赖终端：

```c
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>

static volatile int running = 1;

void sigterm_handler(int sig) {
    running = 0;
}

int daemonize(void) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid > 0) exit(0);   // 父进程退出

    // 子进程继续
    setsid();                // 创建新会话
    umask(0);               // 重设文件权限掩码
    chdir("/");              // 切换工作目录

    // 关闭标准文件描述符，重定向到 /dev/null
    close(STDIN_FILENO);
    close(STDOUT_FILENO);
    close(STDERR_FILENO);

    open("/dev/null", O_RDONLY);   // stdin
    open("/dev/null", O_WRONLY);   // stdout
    open("/dev/null", O_WRONLY);   // stderr

    return 0;
}

int main(void) {
    if (daemonize() == -1) {
        perror("daemonize");
        return 1;
    }

    signal(SIGTERM, sigterm_handler);
    signal(SIGINT,  sigterm_handler);

    // 写入 PID 文件
    FILE *fp = fopen("/tmp/mydaemon.pid", "w");
    if (fp) {
        fprintf(fp, "%d\n", getpid());
        fclose(fp);
    }

    // 守护进程主循环
    while (running) {
        // 获取当前时间
        time_t now = time(NULL);
        struct tm *t = localtime(&now);

        // 写入日志
        FILE *log = fopen("/tmp/mydaemon.log", "a");
        if (log) {
            fprintf(log, "[%04d-%02d-%02d %02d:%02d:%02d] 守护进程运行中 (PID=%d)\n",
                    t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
                    t->tm_hour, t->tm_min, t->tm_sec, getpid());
            fclose(log);
        }

        sleep(5);
    }

    // 清理
    remove("/tmp/mydaemon.pid");
    return 0;
}
```

```bash
gcc daemon.c -o daemon
./daemon

# 查看进程
ps aux | grep daemon
cat /tmp/mydaemon.log

# 停止
kill $(cat /tmp/mydaemon.pid)
```

---

## 十、常用系统调用速查

```
┌──────────────────────────────────────────────────────────────────┐
│                   Linux 系统编程速查表                              │
├────────────────────┬─────────────────────────────────────────────┤
│ 文件 I/O           │ open, close, read, write, lseek, stat       │
├────────────────────┼─────────────────────────────────────────────┤
│ 进程               │ fork, exec*, wait/waitpid, exit, getpid     │
├────────────────────┼─────────────────────────────────────────────┤
│ 线程               │ pthread_create, pthread_join                │
│                    │ pthread_mutex_lock/unlock                   │
│                    │ pthread_cond_wait/signal                    │
├────────────────────┼─────────────────────────────────────────────┤
│ 信号               │ signal, sigaction, kill, alarm, pause       │
├────────────────────┼─────────────────────────────────────────────┤
│ 管道               │ pipe, mkfifo                                │
├────────────────────┼─────────────────────────────────────────────┤
│ 共享内存           │ shmget, shmat, shmdt, shmctl               │
├────────────────────┼─────────────────────────────────────────────┤
│ 消息队列           │ msgget, msgsnd, msgrcv, msgctl             │
├────────────────────┼─────────────────────────────────────────────┤
│ Socket             │ socket, bind, listen, accept, connect       │
│                    │ send, recv, sendto, recvfrom               │
├────────────────────┼─────────────────────────────────────────────┤
│ 多路复用           │ select, poll, epoll_create/ctl/wait         │
├────────────────────┼─────────────────────────────────────────────┤
│ 定时               │ alarm, sleep, usleep, nanosleep             │
├────────────────────┼─────────────────────────────────────────────┤
│ 文件系统           │ mkdir, rmdir, opendir, readdir, closedir    │
│                    │ chmod, chown, link, unlink, rename          │
├────────────────────┼─────────────────────────────────────────────┤
│ 内存映射           │ mmap, munmap                                │
├────────────────────┼─────────────────────────────────────────────┤
│ 守护进程           │ setsid, umask, chdir                        │
└────────────────────┴─────────────────────────────────────────────┘
```

编译时记得链接对应库：
```bash
gcc prog.c -o prog              # 基础编译
gcc prog.c -o prog -lpthread    # 使用线程
gcc prog.c -o prog -lrt         # 使用共享内存/消息队列（部分系统需要）
```

---

# 补充：嵌入式 Linux 核心知识

## 十一、嵌入式 Linux 整体架构

一套典型嵌入式 Linux 系统通常由下面几部分组成：

```text
BootROM
  ↓
SPL / TF-A
  ↓
U-Boot
  ↓
Linux Kernel + Device Tree
  ↓
RootFS
  ↓
系统服务 / 应用程序
```

各部分职责：

| 组件 | 作用 |
|------|------|
| BootROM | 芯片内部固化代码，决定从 SD/eMMC/NAND/SPI Flash/USB 等介质启动 |
| SPL | 初始化 DDR、时钟、电源等最小硬件环境 |
| TF-A | ARMv8 平台常见安全固件，负责 EL3、安全世界切换等 |
| U-Boot | 加载内核、设备树、RootFS，设置启动参数 |
| Kernel | 管理进程、内存、文件系统、网络、驱动 |
| Device Tree | 描述板级硬件资源 |
| RootFS | 用户态文件系统，包含 `/sbin/init`、库、配置和应用 |

嵌入式 Linux 学习不能只学应用层 API，还要理解“启动链 + 内核 + 设备树 + 根文件系统 + 驱动”之间如何配合。

## 十二、U-Boot 基础

U-Boot 是最常见的嵌入式 bootloader。常用命令：

```bash
printenv                 # 查看环境变量
setenv key value         # 设置环境变量
saveenv                  # 保存环境变量
tftp ${loadaddr} Image   # 从 TFTP 下载内核
tftp ${fdt_addr_r} board.dtb
booti ${loadaddr} - ${fdt_addr_r}
```

关键环境变量：

| 变量 | 说明 |
|------|------|
| `bootcmd` | 默认启动命令 |
| `bootargs` | 传给内核的命令行参数 |
| `loadaddr` | 内核加载地址 |
| `fdt_addr_r` | 设备树加载地址 |
| `serverip` | TFTP 服务器 IP |
| `ipaddr` | 开发板 IP |

常见 NFS RootFS 启动参数：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/nfs rw \
nfsroot=192.168.1.10:/nfs/rootfs,tcp,v3 \
ip=192.168.1.100:192.168.1.10:192.168.1.1:255.255.255.0::eth0:off'
```

常见 eMMC/SD 启动参数：

```bash
setenv bootargs 'console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait'
```

调试启动问题时，优先看串口日志和 `bootargs` 是否正确。

## 十三、Linux 内核编译

基本流程：

```bash
export ARCH=arm64
export CROSS_COMPILE=aarch64-linux-gnu-

make defconfig
make menuconfig
make Image dtbs modules -j$(nproc)
```

常见产物：

| 文件 | 说明 |
|------|------|
| `Image` | ARM64 常见未压缩内核镜像 |
| `zImage` | ARM32 常见压缩内核镜像 |
| `*.dtb` | 编译后的设备树二进制 |
| `*.ko` | 内核模块 |
| `.config` | 当前内核配置 |

安装模块到 RootFS：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- \
  INSTALL_MOD_PATH=/nfs/rootfs modules_install
```

常用配置方式：

```bash
make menuconfig       # 菜单配置
make savedefconfig    # 生成精简 defconfig
make oldconfig        # 基于旧配置补齐新选项
```

## 十四、设备树 Device Tree

设备树用于描述硬件，而不是写死在驱动代码里。

一个简单节点示例：

```dts
uart0: serial@ff180000 {
    compatible = "rockchip,rk3568-uart", "snps,dw-apb-uart";
    reg = <0x0 0xff180000 0x0 0x100>;
    interrupts = <GIC_SPI 99 IRQ_TYPE_LEVEL_HIGH>;
    clocks = <&cru SCLK_UART0>, <&cru PCLK_UART0>;
    clock-names = "baudclk", "apb_pclk";
    pinctrl-names = "default";
    pinctrl-0 = <&uart0_xfer>;
    status = "okay";
};
```

常见属性：

| 属性 | 说明 |
|------|------|
| `compatible` | 驱动匹配字符串 |
| `reg` | 寄存器基地址和长度 |
| `interrupts` | 中断号和触发方式 |
| `clocks` | 时钟资源 |
| `pinctrl-*` | 引脚复用配置 |
| `status` | `okay` 启用，`disabled` 禁用 |

编译设备树：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- dtbs
```

反编译查看：

```bash
dtc -I dtb -O dts board.dtb -o board.dts
```

## 十五、字符设备驱动基础

字符设备驱动是学习 Linux 驱动的入口。用户态通过 `/dev/xxx` 访问，内核态实现 `file_operations`。

最小结构：

```c
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/uaccess.h>

static int major;
static char kernel_buf[128] = "hello driver\n";

static ssize_t hello_read(struct file *file, char __user *buf,
                          size_t count, loff_t *ppos) {
    return simple_read_from_buffer(buf, count, ppos,
                                   kernel_buf, strlen(kernel_buf));
}

static ssize_t hello_write(struct file *file, const char __user *buf,
                           size_t count, loff_t *ppos) {
    size_t len = min(count, sizeof(kernel_buf) - 1);

    if (copy_from_user(kernel_buf, buf, len)) {
        return -EFAULT;
    }

    kernel_buf[len] = '\0';
    return len;
}

static const struct file_operations hello_fops = {
    .owner = THIS_MODULE,
    .read  = hello_read,
    .write = hello_write,
};

static int __init hello_init(void) {
    major = register_chrdev(0, "hello_drv", &hello_fops);
    return major < 0 ? major : 0;
}

static void __exit hello_exit(void) {
    unregister_chrdev(major, "hello_drv");
}

module_init(hello_init);
module_exit(hello_exit);
MODULE_LICENSE("GPL");
```

加载和测试：

```bash
insmod hello_drv.ko
cat /proc/devices | grep hello_drv
mknod /dev/hello c <major> 0
cat /dev/hello
echo test > /dev/hello
dmesg
rmmod hello_drv
```

实际项目中更推荐使用 `alloc_chrdev_region`、`cdev_init`、`class_create`、`device_create` 自动创建设备节点。

## 十六、platform 驱动模型

设备树节点通常匹配 platform driver。

```c
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>

static int my_probe(struct platform_device *pdev) {
    struct resource *res;

    res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
    if (!res) {
        return -EINVAL;
    }

    dev_info(&pdev->dev, "probe ok, mem start=%pa\n", &res->start);
    return 0;
}

static int my_remove(struct platform_device *pdev) {
    dev_info(&pdev->dev, "remove\n");
    return 0;
}

static const struct of_device_id my_of_match[] = {
    { .compatible = "demo,my-device" },
    { }
};
MODULE_DEVICE_TABLE(of, my_of_match);

static struct platform_driver my_driver = {
    .probe  = my_probe,
    .remove = my_remove,
    .driver = {
        .name = "my_device",
        .of_match_table = my_of_match,
    },
};

module_platform_driver(my_driver);
MODULE_LICENSE("GPL");
```

对应设备树：

```dts
my_device@12340000 {
    compatible = "demo,my-device";
    reg = <0x0 0x12340000 0x0 0x1000>;
    status = "okay";
};
```

驱动核心流程：

```text
设备树 compatible
  ↓
内核匹配 of_match_table
  ↓
调用 probe
  ↓
驱动获取 reg/irq/gpio/clock 等资源
  ↓
注册字符设备、输入设备、网络设备等接口
```

## 十七、`ioctl` 与 `mmap`

普通 `read/write` 适合数据流，控制命令常用 `ioctl`。

用户态：

```c
#include <sys/ioctl.h>

#define LED_ON  _IO('L', 1)
#define LED_OFF _IO('L', 2)

ioctl(fd, LED_ON);
```

驱动侧：

```c
static long led_ioctl(struct file *file, unsigned int cmd, unsigned long arg) {
    switch (cmd) {
    case LED_ON:
        /* 打开 LED */
        return 0;
    case LED_OFF:
        /* 关闭 LED */
        return 0;
    default:
        return -EINVAL;
    }
}
```

`mmap` 用于把设备内存或 DMA 缓冲区映射到用户态，适合高吞吐场景，比如视频采集、图像处理、共享缓冲区。

## 十八、GPIO 新接口：libgpiod

前文介绍的 `/sys/class/gpio` 方式已经被内核标记为旧接口。新项目建议使用 GPIO character device，也就是 `libgpiod`。

命令行工具：

```bash
gpiodetect
gpioinfo
gpioset gpiochip0 18=1
gpioget gpiochip0 18
```

C 代码通常链接 `libgpiod`：

```bash
gcc gpio_demo.c -o gpio_demo -lgpiod
```

如果目标板内核较老，可能仍只能使用 sysfs GPIO；新内核和新项目优先考虑 `libgpiod`。

## 十九、RootFS 与 init

RootFS 是内核启动后挂载的第一个用户态文件系统。最小 RootFS 需要：

```text
/bin
/sbin
/lib
/etc
/dev
/proc
/sys
/tmp
/usr/bin
/usr/sbin
```

内核启动后会尝试执行：

```text
/sbin/init
/etc/init
/bin/init
/bin/sh
```

常见 RootFS 构建方式：

| 方式 | 说明 |
|------|------|
| BusyBox | 适合手工学习最小根文件系统 |
| Buildroot | 简洁，适合快速生成工具链、RootFS、内核、U-Boot |
| Yocto | 工业级，复杂但可定制性强，适合产品化 |

挂载伪文件系统：

```bash
mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev
```

如果启动报错 `Kernel panic - not syncing: No working init found`，重点检查 RootFS 是否存在 init、动态库是否完整、`root=` 参数是否正确。

## 二十、常用板级调试流程

### 20.1 启动失败

检查顺序：

```text
串口是否有输出
  ↓
U-Boot 是否启动
  ↓
bootcmd / bootargs 是否正确
  ↓
内核 Image 和 dtb 是否加载到正确地址
  ↓
内核是否识别 rootfs
  ↓
init 是否存在且可执行
```

常用命令：

```bash
printenv
bdinfo
ls mmc 0:1
tftp ${loadaddr} Image
tftp ${fdt_addr_r} board.dtb
booti ${loadaddr} - ${fdt_addr_r}
```

### 20.2 驱动不工作

检查顺序：

```text
设备树节点 status 是否 okay
  ↓
compatible 是否和驱动匹配
  ↓
probe 是否被调用
  ↓
reg/irq/gpio/clock/pinctrl 是否正确
  ↓
/dev 或 /sys 节点是否创建
  ↓
用户态访问权限是否正确
```

常用命令：

```bash
dmesg | grep -i driver
cat /proc/devices
cat /proc/interrupts
ls /sys/bus/platform/devices
ls /sys/kernel/debug/gpio
```

### 20.3 应用运行异常

常用命令：

```bash
file app
readelf -l app
ldd app
strace ./app
gdbserver :1234 ./app
top
free
cat /proc/meminfo
cat /proc/<pid>/maps
```

在嵌入式板子上，`strace` 和 `dmesg` 经常比直接看代码更快定位问题。

## 二十一、学习路线建议

建议按下面顺序补齐：

```text
C 语言底层能力
  ↓
GCC / Makefile / 交叉编译
  ↓
Linux 系统编程
  ↓
U-Boot 启动流程
  ↓
内核编译与配置
  ↓
设备树
  ↓
字符设备驱动
  ↓
platform / GPIO / I2C / SPI / UART 驱动
  ↓
RootFS / Buildroot / Yocto
  ↓
板级调试和性能分析
```
