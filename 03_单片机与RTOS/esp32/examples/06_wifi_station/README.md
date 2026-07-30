# 06_wifi_station

演示 ESP32 作为 Station 连接 2.4 GHz Wi-Fi：

```text
NVS → esp_netif → event loop → Wi-Fi driver
    → 关联 AP → DHCP 获得 IP → 启动网络业务
```

代码会限制重连次数、记录断线 reason code，并且不会把 SSID 密码打印到日志。

## 配置与运行

```powershell
idf.py set-target esp32
idf.py menuconfig
```

进入 `Wi-Fi station example configuration`，填写 SSID、密码和最大重试次数，然后：

```powershell
idf.py -p COM5 flash monitor
```

示例默认要求 WPA2-PSK 或更强的个人网络。经典 ESP32 只支持 2.4 GHz Wi-Fi，若路由器是纯 5 GHz 网络将无法连接。

## 安全提醒

学习示例会把配置写进 `sdkconfig`。不要提交包含真实密码的 `sdkconfig`，也不要把该方式直接用于量产。产品应设计配网、每设备身份、安全存储、Flash Encryption 和凭据轮换。

## 观察点

- `WIFI_EVENT_STA_CONNECTED` 只说明已关联 AP。
- `IP_EVENT_STA_GOT_IP` 后，依赖 TCP/IP 的业务才真正具备启动条件。
- Wi-Fi 恢复不代表旧 socket 自动恢复；HTTP/MQTT 连接也要重建。

## 故障实验

1. 运行中关闭路由器，观察 reason code 与重试。
2. 路由器重新打开后，检查达到重试上限后的产品策略应该是什么。
3. 把 HTTP/MQTT 启动动作放进独立网络管理任务，而不是直接塞进事件回调。
