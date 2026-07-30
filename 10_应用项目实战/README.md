# 嵌入式 Linux 应用开发实例

这个目录用于展示“完整应用”如何把 Linux 系统编程知识组合起来，而不是孤立演示某一个 API。

## 当前实例

### 01_temperature_monitor

一个基础的温度采集与阈值告警应用，包含：

- 配置文件读取。
- 模拟传感器数据采集。
- 周期任务。
- 阈值判断和告警。
- 文件日志。
- `SIGINT/SIGTERM` 优雅退出。
- 多源文件和 Makefile 工程组织。
- 本机模拟、交叉编译和板端部署说明。

建议先阅读该实例的 `README.md`，再按照 `main.c -> app_config.c -> sensor.c -> logger.c` 的顺序看代码。

