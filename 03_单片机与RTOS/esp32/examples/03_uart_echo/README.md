# 03_uart_echo

使用 UART1 接收字节，把英文字母转换成大写后原样发回。UART0 通常保留给 ESP-IDF 控制台日志，避免业务数据和日志混在一起。

## 接线方式 A：USB-TTL

```text
ESP32 GPIO17 (TX) ---- USB-TTL RX
ESP32 GPIO16 (RX) ---- USB-TTL TX
ESP32 GND         ---- USB-TTL GND
```

USB-TTL 必须使用 3.3 V 逻辑电平。串口助手设置为 115200、8N1、无流控。

## 接线方式 B：自回环

短接 GPIO17 和 GPIO16。发送端和接收端是同一个 UART，收到的数据会再次写回；该方式适合示波器/逻辑分析仪观察，不适合作为交互终端。

## 运行

```powershell
idf.py set-target esp32
idf.py menuconfig
idf.py -p COM5 flash monitor
```

开发板引脚不同，可在 `UART echo example configuration` 修改。

## 继续练习

把回显协议改成：

```text
SOF(0xAA) + LEN(1 byte) + PAYLOAD + XOR_CHECKSUM
```

刻意分两次发送一帧，验证解析器能处理半包；再一次发送两帧，验证能处理粘包。
