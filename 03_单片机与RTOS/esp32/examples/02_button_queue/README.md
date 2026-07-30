# 02_button_queue

演示推荐的按键链路：

```text
下降沿中断 → xQueueSendFromISR → 按键任务 → 延时消抖 → 业务处理
```

## 接线

默认使用 GPIO18：

```text
GPIO18 ---- 按键 ---- GND
```

代码开启内部上拉，松开为高，按下为低。不同开发板可通过 `idf.py menuconfig` 修改。若使用 BOOT 按键常见的 GPIO0，不要在复位/上电时一直按住，否则可能进入下载模式。

## 运行

```powershell
idf.py set-target esp32
idf.py menuconfig
idf.py -p COM5 flash monitor
```

## 观察点

- ISR 中不打印日志、不延时、不做按键业务。
- ISR 使用 `xQueueSendFromISR()`，任务使用 `xQueueReceive()`。
- 软件消抖只是基础方案。量产设备还应处理长按、连击、卡键和队列满。
