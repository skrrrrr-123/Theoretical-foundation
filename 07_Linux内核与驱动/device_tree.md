# Device Tree 设备树指南

Device Tree，简称 DT，是嵌入式 Linux 中描述硬件资源的方式。它告诉内核：这块板子上有哪些设备、设备挂在哪条总线上、寄存器地址是多少、中断号是多少、用了哪些 GPIO、时钟、复位和 pinctrl。

学习设备树的目标：

- 能看懂 `.dts`、`.dtsi`、`.dtb` 的关系。
- 能修改一个外设节点并让驱动 probe。
- 能根据设备树找到 GPIO、I2C、SPI、UART、中断、pinctrl 等资源。
- 能排查驱动不加载、GPIO 不生效、中断不触发的问题。

---

## 一、为什么需要设备树

早期 Linux 内核常把板级硬件信息写在 C 文件里，这会导致：

- 每块板子都要改内核代码。
- 同一个 SoC 的不同板子很难复用。
- 内核镜像和硬件绑定太死。

设备树把“硬件描述”从驱动代码里拆出来：

```text
驱动代码：负责通用逻辑
设备树：负责板级硬件差异
```

例如同一个 UART 驱动可以支持多块板子，只要设备树里给出不同的寄存器地址、中断号和 pinctrl。

---

## 二、DTS、DTSI、DTB、DTC

| 名称 | 说明 |
|------|------|
| `.dts` | 板级设备树源文件，描述某块具体板子 |
| `.dtsi` | 公共设备树 include 文件，通常描述 SoC 或公共模块 |
| `.dtb` | 编译后的设备树二进制，U-Boot 传给内核 |
| `dtc` | Device Tree Compiler，设备树编译器 |

关系：

```text
soc.dtsi
  ↓ include
board.dts
  ↓ dtc
board.dtb
  ↓ U-Boot 加载并传给 Kernel
Kernel 解析设备树并创建设备
```

反编译 dtb：

```bash
dtc -I dtb -O dts board.dtb -o board.dts
```

编译 dts：

```bash
dtc -I dts -O dtb board.dts -o board.dtb
```

内核中通常这样编译：

```bash
make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- dtbs
```

---

## 三、最小设备树结构

一个非常简化的设备树：

```dts
/dts-v1/;

/ {
    model = "Demo ARM Board";          /* 板子名称，启动日志里会显示 */
    compatible = "demo,arm-board";     /* 板级兼容字符串 */

    #address-cells = <2>;              /* 子节点地址用几个 cell 表示 */
    #size-cells = <2>;                 /* 子节点长度用几个 cell 表示 */

    memory@80000000 {
        device_type = "memory";
        reg = <0x0 0x80000000 0x0 0x40000000>; /* 1GB DDR */
    };

    chosen {
        stdout-path = "serial0:115200n8";       /* 默认控制台串口 */
        bootargs = "console=ttyS0,115200";      /* 可被 U-Boot 覆盖 */
    };
};
```

重点：

- `/` 是根节点。
- `model` 用于描述板子。
- `compatible` 用于匹配板级或设备驱动。
- `memory` 描述内存范围。
- `chosen` 常放启动相关信息。

---

## 四、节点和属性

设备树由节点和属性组成：

```dts
uart0: serial@ff180000 {
    compatible = "vendor,soc-uart";
    reg = <0x0 0xff180000 0x0 0x100>;
    status = "okay";
};
```

说明：

| 部分 | 含义 |
|------|------|
| `uart0:` | 标签 label，方便其他节点引用 |
| `serial@ff180000` | 节点名，`@` 后通常是基地址 |
| `compatible` | 驱动匹配字符串 |
| `reg` | 寄存器地址和大小 |
| `status` | 设备是否启用 |

引用 label：

```dts
&uart0 {
    status = "okay";
};
```

这种写法常用于板级 `.dts` 修改 SoC `.dtsi` 中已有节点。

---

## 五、`compatible` 与驱动匹配

驱动里通常有匹配表：

```c
static const struct of_device_id demo_of_match[] = {
    { .compatible = "demo,my-device" },
    { }
};
MODULE_DEVICE_TABLE(of, demo_of_match);
```

设备树节点：

```dts
my_device@12340000 {
    compatible = "demo,my-device";
    reg = <0x0 0x12340000 0x0 0x1000>;
    status = "okay";
};
```

匹配流程：

```text
内核解析设备树节点
  ↓
看到 compatible = "demo,my-device"
  ↓
查找驱动 of_match_table
  ↓
匹配成功
  ↓
调用驱动 probe
```

如果驱动不 probe，优先检查：

- `compatible` 字符串是否完全一致。
- 节点 `status` 是否为 `"okay"`。
- 驱动是否编进内核或模块是否已加载。
- 设备树是否真的是当前启动使用的 dtb。

---

## 六、`reg` 与地址表示

`reg` 表示寄存器或内存资源。它的格式受父节点的 `#address-cells` 和 `#size-cells` 影响。

父节点：

```dts
soc {
    #address-cells = <2>;
    #size-cells = <2>;
};
```

子节点：

```dts
uart0: serial@ff180000 {
    reg = <0x0 0xff180000 0x0 0x100>;
};
```

解释：

```text
地址 = 0x00000000ff180000
大小 = 0x0000000000000100
```

如果父节点是：

```dts
#address-cells = <1>;
#size-cells = <1>;
```

那么写法可能是：

```dts
reg = <0xff180000 0x100>;
```

驱动中获取资源：

```c
struct resource *res;

/* 获取设备树 reg 中的第 0 组内存资源 */
res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
if (!res) {
    return -EINVAL;
}
```

---

## 七、`status` 属性

常见状态：

| 值 | 含义 |
|----|------|
| `"okay"` | 启用设备 |
| `"disabled"` | 禁用设备 |
| `"reserved"` | 保留 |
| `"fail"` | 设备不可用 |

SoC `.dtsi` 中通常默认禁用：

```dts
uart2: serial@ff1a0000 {
    compatible = "vendor,soc-uart";
    reg = <0x0 0xff1a0000 0x0 0x100>;
    status = "disabled";
};
```

板级 `.dts` 中启用：

```dts
&uart2 {
    status = "okay";
};
```

这种模式很常见：SoC 提供所有外设节点，具体板子决定启用哪些外设。

---

## 八、pinctrl 引脚复用

SoC 的一个引脚通常有多个功能，例如 GPIO、UART_TX、I2C_SCL、SPI_CLK。pinctrl 用来配置引脚复用和电气属性。

示例：

```dts
&pinctrl {
    uart2_pins: uart2-pins {
        /* 下面内容因芯片厂商不同而不同 */
        pins = "gpio1-0", "gpio1-1";
        function = "uart2";
        bias-disable;              /* 不启用上下拉 */
    };
};

&uart2 {
    pinctrl-names = "default";
    pinctrl-0 = <&uart2_pins>;     /* 引用上面的 pinctrl 配置 */
    status = "okay";
};
```

真实项目中 pinctrl 写法高度依赖芯片厂商。例如 Rockchip、NXP、Allwinner、TI 的语法都不完全一样。

调试思路：

- UART 没输出，先检查 pinctrl。
- GPIO 电平不对，检查是否被复用成其他功能。
- I2C/SPI 不通，检查 SCL/SDA、CLK/MOSI/MISO/CS 引脚复用。

---

## 九、GPIO 属性

设备树中常用 GPIO phandle 表示某个 GPIO。

示例：

```dts
leds {
    compatible = "gpio-leds";

    status_led {
        label = "status";
        gpios = <&gpio1 5 GPIO_ACTIVE_HIGH>;  /* gpio1 的第 5 个引脚，高电平有效 */
        default-state = "off";
    };
};
```

含义：

```text
<&gpio1 5 GPIO_ACTIVE_HIGH>
  ↓
引用 gpio1 控制器
使用第 5 个 GPIO
高电平表示有效
```

驱动中获取 GPIO：

```c
#include <linux/gpio/consumer.h>

struct gpio_desc *reset_gpio;

/* 从设备树 reset-gpios 属性获取 GPIO */
reset_gpio = devm_gpiod_get(&pdev->dev, "reset", GPIOD_OUT_LOW);
if (IS_ERR(reset_gpio)) {
    return PTR_ERR(reset_gpio);
}

/* 拉高复位脚 */
gpiod_set_value(reset_gpio, 1);
```

对应设备树：

```dts
my_device {
    compatible = "demo,my-device";
    reset-gpios = <&gpio2 3 GPIO_ACTIVE_HIGH>;
    status = "okay";
};
```

注意：驱动里 `devm_gpiod_get(..., "reset", ...)` 对应设备树属性名 `reset-gpios`。

---

## 十、中断属性

设备树中断示例：

```dts
my_device@12340000 {
    compatible = "demo,my-device";
    reg = <0x0 0x12340000 0x0 0x1000>;
    interrupts = <GIC_SPI 45 IRQ_TYPE_LEVEL_HIGH>;
    status = "okay";
};
```

含义通常是：

```text
GIC_SPI              使用 GIC SPI 类型中断
45                   中断号
IRQ_TYPE_LEVEL_HIGH  高电平触发
```

驱动中获取中断：

```c
int irq;

/* 获取设备树 interrupts 中的第 0 个中断 */
irq = platform_get_irq(pdev, 0);
if (irq < 0) {
    return irq;
}
```

注册中断：

```c
static irqreturn_t my_irq_handler(int irq, void *dev_id) {
    /* 中断处理要尽量短，复杂工作放到底半部或线程中 */
    return IRQ_HANDLED;
}

ret = devm_request_irq(&pdev->dev, irq, my_irq_handler,
                       0, "my_device", data);
if (ret) {
    return ret;
}
```

查看中断：

```bash
cat /proc/interrupts
```

---

## 十一、I2C 设备树示例

I2C 控制器节点通常在 SoC `.dtsi` 中定义，板级 `.dts` 中添加具体设备。

```dts
&i2c1 {
    status = "okay";
    clock-frequency = <400000>;        /* I2C 速率 400kHz */

    temp_sensor@48 {
        compatible = "ti,tmp102";
        reg = <0x48>;                  /* I2C 7 位地址 */
    };
};
```

说明：

- `&i2c1` 引用 I2C1 控制器。
- `temp_sensor@48` 表示地址为 `0x48` 的设备。
- `reg = <0x48>` 是 I2C 从设备地址，不是内存地址。

调试：

```bash
i2cdetect -y 1
dmesg | grep -i i2c
ls /sys/bus/i2c/devices
```

---

## 十二、SPI 设备树示例

```dts
&spi0 {
    status = "okay";
    pinctrl-names = "default";
    pinctrl-0 = <&spi0_pins>;

    flash@0 {
        compatible = "jedec,spi-nor";
        reg = <0>;                     /* 片选 CS0 */
        spi-max-frequency = <50000000>;/* 最大 50MHz */
    };

    spidev@1 {
        compatible = "rohm,dh2228fv";  /* 示例 spidev 兼容字符串 */
        reg = <1>;                     /* 片选 CS1 */
        spi-max-frequency = <10000000>;
    };
};
```

说明：

- SPI 子节点的 `reg` 表示片选号。
- `spi-max-frequency` 表示该从设备允许的最高频率。
- 实际产品不建议随意暴露 `spidev`，应写具体设备驱动。

调试：

```bash
ls /sys/bus/spi/devices
dmesg | grep -i spi
```

---

## 十三、UART 设备树示例

```dts
&uart2 {
    pinctrl-names = "default";
    pinctrl-0 = <&uart2_pins>;
    status = "okay";
};

aliases {
    serial2 = &uart2;
};
```

如果作为控制台，需要配合 U-Boot 的 `bootargs`：

```bash
console=ttyS2,115200
```

在 Linux 中查看：

```bash
dmesg | grep -i tty
ls /dev/ttyS*
```

---

## 十四、aliases 与 chosen

`aliases` 给设备取别名：

```dts
aliases {
    serial0 = &uart0;
    serial1 = &uart1;
    ethernet0 = &gmac0;
};
```

它会影响设备编号，例如 `serial0` 可能对应 `/dev/ttyS0`。

`chosen` 常用于启动参数：

```dts
chosen {
    stdout-path = "serial0:115200n8";
    bootargs = "console=ttyS0,115200 root=/dev/mmcblk0p2 rw rootwait";
};
```

注意：U-Boot 设置的 `bootargs` 通常会覆盖设备树里的 `chosen/bootargs`。

---

## 十五、overlay 简介

Device Tree Overlay 用于运行时或启动时叠加硬件配置，常见于树莓派、可插拔扩展板。

简化 overlay：

```dts
/dts-v1/;
/plugin/;

&i2c1 {
    status = "okay";

    eeprom@50 {
        compatible = "atmel,24c02";
        reg = <0x50>;
    };
};
```

不是所有平台都启用 overlay。普通产品开发中，更常见的是直接修改板级 `.dts`。

---

## 十六、在 Linux 中查看当前设备树

内核运行后，设备树会出现在：

```bash
/proc/device-tree
```

常用命令：

```bash
cat /proc/device-tree/model
tr '\0' '\n' < /proc/device-tree/compatible
ls /proc/device-tree
```

查看某个节点：

```bash
find /proc/device-tree -name "*uart*"
```

注意：`/proc/device-tree` 中的字符串通常以 `\0` 结尾，所以直接 `cat` 可能显示不换行。

---

## 十七、常见错误排查

### 17.1 驱动不 probe

检查：

```bash
dmesg | grep -i my_device
ls /sys/bus/platform/devices
ls /sys/bus/platform/drivers
```

重点：

- `compatible` 是否匹配。
- `status = "okay"` 是否存在。
- dtb 是否是当前启动用的版本。
- 驱动是否编译进内核或模块是否加载。

### 17.2 GPIO 没反应

检查：

```bash
cat /sys/kernel/debug/gpio
gpioinfo
dmesg | grep -i gpio
```

重点：

- pinctrl 是否把引脚复用为 GPIO。
- GPIO active high/low 是否写反。
- 该引脚是否被别的驱动占用。

### 17.3 I2C 扫不到设备

检查：

```bash
i2cdetect -y 1
dmesg | grep -i i2c
```

重点：

- SCL/SDA pinctrl 是否正确。
- 上拉电阻是否存在。
- 设备地址是否正确。
- 设备供电和复位是否正确。

### 17.4 中断不触发

检查：

```bash
cat /proc/interrupts
dmesg | grep -i irq
```

重点：

- 中断号是否正确。
- 触发类型是否正确。
- pinctrl 是否配置为中断输入。
- 硬件信号是否真的变化。

---

## 十八、建议练习

### 练习 1：确认当前 dtb

```bash
cat /proc/device-tree/model
cat /proc/cmdline
dmesg | grep -i "Machine model"
```

目标：确认内核启动时使用的是你以为的那份设备树。

### 练习 2：启用一个 UART

在 `.dts` 中：

```dts
&uart2 {
    pinctrl-names = "default";
    pinctrl-0 = <&uart2_pins>;
    status = "okay";
};
```

编译并替换 dtb 后，在板子上检查：

```bash
dmesg | grep -i tty
ls /dev/ttyS*
```

### 练习 3：添加一个自定义 platform 设备

设备树：

```dts
my_device@12340000 {
    compatible = "demo,my-device";
    reg = <0x0 0x12340000 0x0 0x1000>;
    status = "okay";
};
```

目标：后续写 platform driver，让它通过 `compatible` 匹配并执行 `probe`。

---

## 十九、学习重点总结

设备树最核心的是：

```text
compatible 决定驱动是否匹配
reg 描述寄存器资源
interrupts 描述中断资源
gpios 描述 GPIO 资源
pinctrl 描述引脚复用
status 决定设备是否启用
```

后续学习驱动时，要不断把“设备树属性”和“驱动获取资源的 API”对应起来。
