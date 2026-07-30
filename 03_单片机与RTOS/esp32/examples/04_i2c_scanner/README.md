# 04_i2c_scanner

使用 ESP-IDF 6.0 推荐的 `driver/i2c_master.h` 扫描 7 位 I2C 地址。代码没有使用已经 EOL 的旧 `driver/i2c.h`。

## 接线

默认：

```text
ESP32 GPIO21 (SDA) ---- I2C 模块 SDA
ESP32 GPIO22 (SCL) ---- I2C 模块 SCL
ESP32 3V3          ---- I2C 模块 VCC
ESP32 GND          ---- I2C 模块 GND
```

确认模块电压兼容。SDA/SCL 需要上拉；很多模块已带上拉电阻。本示例默认还开启内部上拉，适合短线低速验证，正式电路应按总线电容和速度计算外部上拉。

## 运行

```powershell
idf.py set-target esp32
idf.py menuconfig
idf.py -p COM5 flash monitor
```

示例每 5 秒扫描一次。`ESP_ERR_NOT_FOUND` 表示该地址 NACK，是扫描过程的正常结果；`ESP_ERR_TIMEOUT` 往往意味着总线被拉住、接线或上拉有问题。

## 地址陷阱

日志显示的是 7 位地址。若数据手册写了“写地址 0x78、读地址 0x79”，真正的 7 位地址通常是 `0x3C`，不要把读写位也塞进 `device_address`。
