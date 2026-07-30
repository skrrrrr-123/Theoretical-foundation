# 01：温度采集与阈值告警应用

## 一、需求

假设目标板连接了一个温度传感器，应用需要：

1. 周期读取温度。
2. 在终端打印当前温度。
3. 温度超过阈值时输出告警。
4. 把采集结果保存到日志文件。
5. 收到停止信号后安全退出。
6. 通过配置文件修改设备路径、采样周期和告警阈值。

这就是一个基础嵌入式 Linux 应用。它不只调用一个系统函数，而是围绕具体需求组织多个模块。

## 二、运行流程

```text
程序启动
  ↓
解析命令行参数
  ↓
读取配置文件
  ↓
注册 SIGINT/SIGTERM
  ↓
周期读取传感器文件
  ↓
解析温度并判断阈值
  ↓
打印并写入日志
  ↓
达到采样次数或收到退出信号
  ↓
记录退出信息并释放资源
```

## 三、目录结构

```text
01_temperature_monitor/
├── config/
│   └── app.conf             # 应用配置
├── include/
│   ├── app_config.h         # 配置模块接口
│   ├── logger.h             # 日志模块接口
│   └── sensor.h             # 传感器模块接口
├── scripts/
│   └── run_demo.sh          # 无硬件模拟脚本
├── src/
│   ├── app_config.c         # key=value 配置解析
│   ├── logger.c             # 追加写日志
│   ├── main.c               # 应用主流程
│   └── sensor.c             # 从文件读取温度
├── Makefile
└── README.md
```

## 四、为什么用文件模拟传感器

Linux 驱动经常通过 `/dev` 或 `/sys` 暴露接口。应用程序并不直接操作寄存器，而是打开设备节点或属性文件。

本例默认读取：

```text
/tmp/temperature
```

文件中的 `40500` 表示 `40.500°C`。以后换到真实板子时，可以把配置改为类似：

```text
/sys/class/thermal/thermal_zone0/temp
```

前提是目标板确实存在该节点，并且数值格式也是毫摄氏度。

## 五、编译和运行

在 Linux 或 WSL 中执行：

```bash
cd 01_temperature_monitor
make
make demo
```

`make demo` 会启动一个模拟脚本，周期修改 `/tmp/temperature`，应用读取这些数据并产生告警。

查看日志：

```bash
cat /tmp/temperature_monitor.log
```

手动运行：

```bash
printf '42000\n' > /tmp/temperature
./temperature_monitor -c config/app.conf
```

按 `Ctrl+C` 可以测试信号退出。

## 六、配置文件

```ini
sensor_path=/tmp/temperature
log_path=/tmp/temperature_monitor.log
interval_ms=500
threshold_milli_c=40000
sample_count=8
```

字段说明：

| 字段 | 含义 |
| --- | --- |
| `sensor_path` | 传感器数据文件或设备属性路径 |
| `log_path` | 日志文件路径 |
| `interval_ms` | 采样周期，单位毫秒 |
| `threshold_milli_c` | 告警阈值，单位为千分之一摄氏度 |
| `sample_count` | 采样次数，设置为 `0` 表示一直运行 |

## 七、交叉编译和 LQ560 部署

工具链加入 `PATH` 后执行：

```bash
make clean
make CC=aarch64-none-linux-gnu-gcc
file temperature_monitor
```

开发阶段可以先通过 NFS 或 `scp` 放到板子运行。

稳定后，可以复制到 LQ560 SDK：

```text
main/richos/linux/fs/userfs/base/bin/temperature_monitor
main/richos/linux/fs/userfs/base/etc/temperature_monitor.conf
```

板端对应路径通常是：

```text
/opt/bin/temperature_monitor
/opt/etc/temperature_monitor.conf
```

然后在 `userfs/base/user_init.sh` 中加入：

```sh
/opt/bin/temperature_monitor -c /opt/etc/temperature_monitor.conf &
```

日志更适合写入可写数据分区，例如把配置改为：

```ini
log_path=/data/temperature_monitor.log
```

最后重新打包并烧录 `userfs.img`。

## 八、阅读重点

你不需要背代码，重点看懂：

- `main.c` 如何组织应用生命周期。
- 为什么信号处理函数只修改退出标志。
- `sensor.c` 如何把硬件接口封装起来。
- 配置错误、设备读取错误、日志写入错误分别如何处理。
- 为什么可执行程序、配置、日志应该放在不同位置。

