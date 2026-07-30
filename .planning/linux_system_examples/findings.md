# Findings: Linux 系统编程示例扩展

## Initial State

- 根目录现有 `task_plan.md`、`findings.md`、`progress.md` 属于已完成的 CAN 文档任务，本任务使用独立作用域。
- 待检查 `linux-text` 的实际位置和三个现有示例。

## Existing Examples

- 实际目录：`C:/Users/dunk-li/Desktop/mimopro/linux-text`。
- `01_hello`：命令行参数、日志、`open/write/close`。
- `02_fileio`：读写、复制、`stat`、`lseek`。
- `03_process`：`fork/exec/wait`、匿名管道、多子进程。
- 每个目录使用单源文件和独立 Makefile，默认本机 `gcc`。
- 当前没有根目录说明、一键构建、线程同步、事件循环、Socket、共享内存、串口、配置监听或进程监管示例。

## Proposed Additions

- `04_thread_queue`：生产者/消费者、互斥锁、条件变量、优雅退出。
- `05_event_loop`：`epoll + timerfd + signalfd`，模拟长期服务主循环。
- `06_shared_memory`：POSIX 共享内存和进程共享信号量。
- `07_tcp_socket`：TCP 服务端/客户端。
- `08_udp_heartbeat`：UDP 心跳、超时和重试。
- `09_serial_port`：termios 串口配置、`poll` 超时收发。
- `10_inotify_config`：配置文件变化监听和热加载。
- `11_unix_socket`：本机 Unix Domain Socket IPC。
- `12_supervisor`：子进程启动、退出回收和有限重启。
- 根目录 README：学习顺序、编译运行、交叉编译、目标板注意事项。
- 根目录 Makefile：递归编译和清理全部示例。

## Final Verification

- 新增 9 个示例目录，最终共 12 个示例。
- 根目录 `make` 可统一编译，`make test` 可运行全部自测，`make clean` 可清理产物。
- WSL 严格参数构建通过，没有 C 编译器警告。
- 线程队列总和校验通过，事件循环按时退出，共享内存 writer/reader 配对成功。
- TCP、UDP、Unix Socket 配对成功，inotify 完成两次热加载，supervisor 按限制重启。
- 串口示例编译通过；由于无指定真实串口，自测仅输出运行说明。
- WSL 与 Windows 文件系统时间存在约 18-19 秒偏差，make 输出 `clock skew`，属于环境提示。
