# Findings: linux_text 前六例学习文档

## 目录与源码

- 用户口述的 `linux_text` 实际路径是 `linux-text`。
- 目录有显式编号 `01` 至 `12`，因此前六个无歧义：
  1. `01_hello/hello.c`
  2. `02_fileio/fileio.c`
  3. `03_process/process.c`
  4. `04_thread_queue/thread_queue.c`
  5. `05_event_loop/event_loop.c`
  6. `06_shared_memory/shared_memory.c`
- 每个目录都有独立 `Makefile`，根目录还有总 `Makefile` 和 `README.md`。

## 分析约定

- 每份文档需覆盖：用途、编译运行、涉及概念、主流程、错误路径、函数说明、资源生命周期、关键注意事项、复习检查表。

## 各例核心与需指出的边界

### 01_hello

- `main()` 分派帮助、版本、写日志和默认欢迎路径；`write_log_file()` 展示 `open -> write -> close`。
- 当前写入只判断 `write < 0`，未处理短写入、`EINTR` 和 `close` 失败；未知参数会落入默认路径。

### 02_fileio

- 展示写、循环读、`stat`、`lseek`、分块复制和 `unlink`。
- `copy_file()` 能处理短写入，但未判断最终 `read == -1`，且 `write == 0` 时可能死循环；主函数忽略所有子函数与 `unlink` 的返回值。
- `write_file()` 自身仍没有循环处理短写入；`seek_demo()` 未检查 `lseek/read` 失败。

### 03_process

- 四条独立路径：`fork`、`fork+exec`、`pipe+fork`、三个子进程并发。
- `fflush(NULL)` 用于避免 fork 复制尚未输出的 stdio 缓冲。
- 多处未检查 `wait` 返回值，也未先用 `WIFEXITED` 判断就读取 `WEXITSTATUS`；管道创建后 fork 失败会泄漏两个 fd；父进程只读一次。
- 输出顺序由调度器决定；fork 后子进程在更严谨代码中宜用 `_exit()` 处理 exec 失败。

### 04_thread_queue

- 环形队列由 `head/tail/count` 描述；互斥锁保护所有共享状态，`not_empty/not_full` 负责睡眠与唤醒。
- 条件等待必须用 `while`，因为虚假唤醒和竞争线程都可能使条件再次不成立；`pthread_cond_wait` 会原子地解锁、等待并重新加锁。
- 生产者关闭队列后，消费者先排空剩余数据，再在“closed 且 empty”条件退出。
- 线程创建失败路径会关闭队列并 join 已创建线程，但未销毁同步对象；pthread lock/wait/join/destroy 的返回值大多未检查。

### 05_event_loop

- 顺序是屏蔽信号、创建 signalfd、创建并启动 timerfd、创建 epoll、注册事件源、进入循环、统一 cleanup。
- `timerfd` 的 8 字节计数可合并多次到期；source 存在 `epoll_event.data.u32` 里用于分派。
- signalfd 读取的非 `EAGAIN` 错误/短读未处理，EPOLLERR/HUP 未显式处理；退出时未恢复原信号掩码（独立进程退出无影响）。

### 06_shared_memory

- writer 创建/打开、定长、映射、首次初始化、加锁写入、解锁通知；reader 打开、映射、限时等待、加锁读取；cleanup 删除名称。
- `sem_wait` 当前写法只循环 EINTR；若因其他原因失败，会错误地继续访问未加锁数据。`sem_post/clock_gettime/munmap` 等返回值未检查。
- 共享区只保存“一条最新消息”，`data_ready` 是计数器而不是消息队列；多个 writer 先写会导致 reader 多次读到同一条最新值。
- 创建与初始化之间缺少跨进程握手，已有对象也未校验实际大小/ABI；适合教学，不是可直接投产的协议。

## 文档验收

- 六个目标目录各有且仅有一份 `代码流程详解.md`。
- 文档规模为 197～314 行，标题数 14～25，全部 Markdown 围栏成对。
- 六份文档覆盖源码中的全部命名函数，且均包含错误处理、资源生命周期与复习检查章节。
- 六个示例已在 WSL 中使用各自 Makefile 编译，无编译器警告；主要正常路径全部运行成功。
- 验证后已执行六个目录的 `make clean`，并删除 `/tmp/hello.log` 测试文件及 POSIX 共享内存测试对象。
