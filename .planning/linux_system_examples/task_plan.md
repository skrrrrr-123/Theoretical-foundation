# Task Plan: Linux 系统编程示例扩展

## Goal

检查 `linux-text` 中现有示例，在保持现有风格的基础上补充一组面向嵌入式 Linux 应用开发的、可独立编译和阅读的示例，并提供统一说明与验证方式。

## Phases

| Phase | Status | Notes |
| --- | --- | --- |
| 1. Inspect existing examples | complete | 现有 hello、fileio、process，均为单 C 文件加独立 Makefile。 |
| 2. Design example set | complete | 确定 9 个互补场景及统一 README/Makefile。 |
| 3. Implement examples and docs | complete | README、根 Makefile 及 04-12 共 9 个新增示例已落地。 |
| 4. Build and run verification | complete | `make clean && make && make test` 通过；串口按设计不访问硬件。 |

## Decisions

- 示例以“能读懂、能运行、能用于真实应用”为目标，不追求复杂框架。
- 每个示例必须包含关键错误检查和必要注释。
- 硬件相关示例允许依赖目标板设备节点，但必须提供无硬件时的说明。
- 新增根目录 `README.md` 和统一 `Makefile`，保留现有三个目录不破坏原结构。

## Errors Encountered

| Error | Attempt | Resolution |
| --- | --- | --- |
| 更新计划记录时补丁 hunk 格式无效。 | 1 | 修正为带有效上下文的独立 hunk，代码文件未受影响。 |
| 首次全量构建出现 4 类编译警告。 | 1 | 修正旧示例未使用参数/无用数组/未检查 write，并补 TCP 的 GNU 特性宏。 |
| PowerShell 调用 WSL 的批量运行命令丢失 `$dir`。 | 1 | 改为 here-string 通过标准输入交给 WSL bash，避免跨 shell 展开。 |
| WSL 与 Windows 文件时间短暂相差约 19 秒。 | 构建验证 | 记录为环境 `clock skew` 提示；代码编译无警告且产物已生成。 |
| here-string 通过管道进入 Bash 时受 CRLF 影响，循环报意外 EOF。 | 2 | 改为 PowerShell 单字符串参数传给 `bash -lc`。 |
| 单字符串 `bash -lc` 中的 `$dir` 仍被 WSL 参数转译丢失。 | 3 | 停止循环方案，改用不含 shell 变量的静态测试命令序列。 |
| 收尾多文件补丁的 hunk 边界格式错误。 | 1 | 拆成具有明确上下文的多文件更新后重新应用。 |
