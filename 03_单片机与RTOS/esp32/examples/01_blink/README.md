# 01_blink

最小的 ESP-IDF GPIO 输出工程，同时演示如何用 Kconfig 适配不同开发板。

## 运行

```powershell
idf.py set-target esp32
idf.py menuconfig
idf.py build
idf.py -p COM5 flash monitor
```

进入 `Blink example configuration`，按开发板原理图设置：

- `LED GPIO number`：板载 LED 对应的 GPIO；没有板载 LED 时可外接。
- `LED active level`：高电平点亮选 1，低电平点亮选 0。
- `Blink period`：每次状态保持的时间。

外接普通 LED 时，应串联限流电阻。不要仅凭“常见开发板 GPIO2”假定你的板也相同。

## 观察点

1. 修改周期，比较日志时间戳。
2. 把 `vTaskDelay()` 临时换成空转延时，观察为什么这会浪费 CPU。
3. 查看生成的 `sdkconfig`，找到 `CONFIG_BLINK_*`。
