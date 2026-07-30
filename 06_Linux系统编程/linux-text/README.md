# 嵌入式 Linux 应用开发示例

本目录用于练习和阅读常见 Linux 应用代码。重点不是背诵 API，而是理解：

- 数据从哪里来、到哪里去。
- 系统调用失败时如何处理。
- 文件描述符、线程、进程和设备资源何时创建、何时释放。
- 程序如何优雅退出，而不是被强制断电结束。
- 本机调试通过后，如何交叉编译并部署到目标板。

## 示例目录

| 目录 | 主要内容 | 典型用途 |
| --- | --- | --- |
| `01_hello` | 命令行、日志、基础文件写入 | 应用程序基本骨架 |
| `02_fileio` | `read/write/lseek/stat` | 配置、日志、数据文件 |
| `03_process` | `fork/exec/wait/pipe` | 启动工具、进程控制 |
| `04_thread_queue` | 线程、互斥锁、条件变量 | 采集线程和处理线程解耦 |
| `05_event_loop` | `epoll/timerfd/signalfd` | 长期运行的事件驱动服务 |
| `06_shared_memory` | POSIX 共享内存、进程共享信号量 | 多进程高速传递状态或数据 |
| `07_tcp_socket` | TCP 服务端和客户端 | 板端与上位机可靠通信 |
| `08_udp_heartbeat` | UDP、超时、心跳 | 设备发现、在线状态上报 |
| `09_serial_port` | termios、`poll`、串口收发 | UART、Modbus、AT 指令设备 |
| `10_inotify_config` | inotify、配置热加载 | 配置文件修改后自动生效 |
| `11_unix_socket` | Unix Domain Socket | 同一块板上的进程间通信 |
| `12_supervisor` | 子进程回收、有限重启、信号退出 | 监管业务子进程 |

## 本机编译

在 Linux 或 WSL 中执行：

```bash
cd linux-text
make
```

清理全部编译产物：

```bash
make clean
```

编译并运行全部示例自测：

```bash
make test
```

串口示例在自测中只打印运行说明，不会访问真实硬件。

也可以进入单个目录：

```bash
cd 04_thread_queue
make
make run
```

## 交叉编译

以 LQ560 SDK 的 AArch64 工具链为例，先把工具链加入 `PATH`，再覆盖 `CC`：

```bash
make clean
make CC=aarch64-none-linux-gnu-gcc
```

编译后先检查文件架构：

```bash
file 04_thread_queue/thread_queue
readelf -l 04_thread_queue/thread_queue
```

目标板程序通常可以先通过 NFS 或 `scp` 放到板端测试，稳定后再复制到 SDK 的：

```text
main/richos/linux/fs/userfs/base/bin/
```

最终在板子上的路径通常是：

```text
/opt/bin/
```

## 阅读方式

每个示例建议按下面顺序阅读：

1. 先看 `main()`，确认程序入口、参数和生命周期。
2. 找出创建资源的位置，例如 `open/socket/pthread_create/mmap`。
3. 找出释放资源的位置，例如 `close/pthread_join/munmap`。
4. 查看所有失败返回值是否被处理。
5. 判断哪些调用可能阻塞，例如 `read/accept/poll/sem_wait`。
6. 最后再看数据结构和辅助函数。

## 目标板注意事项

- 网络示例需要确认板端 IP、端口和防火墙。
- 串口示例需要把 `/dev/ttyS1` 替换为板子真实设备节点。
- 访问设备节点前检查权限、驱动是否加载以及节点是否存在。
- `09_serial_port` 依赖真实串口或伪终端，统一测试不会自动运行它。
- 示例代码用于学习和原型验证，正式产品还要补充日志轮转、配置校验、故障恢复和安全限制。
