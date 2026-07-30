# Progress: Linux 系统编程示例扩展

## Log

- 启动任务。
- 读取 `planning-with-files` 工作流并完成会话恢复检查。
- 建立独立计划目录，保留旧任务记录。
- 找到并读取 `linux-text` 中三个现有示例及其 Makefile。
- 完成缺口分析，确定新增示例分类和统一构建入口。
- 新增 `linux-text/README.md` 和根目录递归 Makefile。
- 新增 `04_thread_queue`、`05_event_loop`、`06_shared_memory` 的源码和独立 Makefile。
- 新增 `07_tcp_socket`、`08_udp_heartbeat`、`09_serial_port`。
- 新增 `10_inotify_config`、`11_unix_socket`、`12_supervisor`。
- 实现阶段完成，进入全量构建和运行验证。
- 一次计划记录补丁因 hunk 格式错误失败，已修正重试。
- 首次 WSL 全量构建成功；严格警告暴露旧示例和 TCP 声明问题，已针对性修复。
- 第二次全量构建无代码警告，仅有 WSL/Windows 时钟偏差提示。
- 第一次批量运行命令因跨 shell 引号导致循环变量为空，已更换执行方式。
- 第二种管道脚本执行方式受 CRLF 影响失败，继续改为单参数 `bash -lc`。
- 第三次循环变量方案仍失败；按三次错误协议停止该方案，改为静态测试序列。
- 静态测试序列成功运行全部 12 个示例；串口示例按设计只输出硬件运行说明。
- 根据运行输出修正 UTF-8 字节截断和 `fork` 前 stdio 缓冲问题，并增加根目录 `make test`。
- 一次收尾多文件补丁因 hunk 边界格式错误失败，已拆分上下文修正。
- 最终执行 `make clean && make && make test` 成功，全部测试检查点通过。
- 代码验证完成；仅保留 WSL/Windows 文件时间偏差的环境提示。
