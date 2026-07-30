# U-Boot 与设备树进阶

> **本文定位**：承接 `08_UBoot与系统构建/uboot_bootloader.md`（已覆盖启动链概览、命令行、环境变量、MMC/TFTP 启动、bootargs、FIT 镜像入门）与 `07_Linux内核与驱动/device_tree.md`（已覆盖 dts/dtsi/dtb 关系、基本语法、compatible/reg/status/pinctrl/GPIO/中断等常用属性、overlay 简介）。那两份笔记里标注了"DM 模型 / 安全启动暂不深入"——本文就是来补这些的：U-Boot 源码结构与板级适配、DM 驱动模型、SPL 深入、env 存储机制、fdt 命令实操、FIT 签名验证启动（verified boot 信任链）、设备树 clocks/resets/power-domains/regulator 进阶属性与驱动侧 API、of_property_read_* 族系统整理、overlay 实操。已讲过的命令用法、基本语法不再重复。

---

## 一、U-Boot 源码目录结构与板级适配流程

### 1.1 目录结构总览

拿到 U-Boot 源码（以 v2024.01 为例），先建立目录地图：

```text
u-boot/
├── arch/               # 架构相关代码
│   └── arm/
│       ├── cpu/armv8/      # ARMv8 启动汇编、cache/mmu 操作
│       ├── dts/            # ★ 所有板子的设备树都放这里（U-Boot 自己用的）
│       ├── lib/            # 架构公共库（relocate、interrupts）
│       └── mach-rockchip/  # SoC 平台代码（每家芯片一个 mach-xxx）
├── board/              # ★ 板级代码：board/<vendor>/<boardname>/
│   └── rockchip/evb_rk3568/
├── configs/            # ★ 板级 defconfig：xxx_defconfig
├── include/
│   ├── configs/        # ★ 板级头文件（老式 CONFIG 宏，正逐步迁往 Kconfig）
│   └── dm/             # DM 模型头文件
├── drivers/            # 驱动，按 uclass 分类
│   ├── mmc/  serial/  gpio/  clk/  ram/  power/ ...
│   └── core/           # ★ DM 核心实现（device.c / uclass.c / lists.c）
├── common/             # 通用逻辑：board_r.c / board_f.c / spl/
│   └── spl/            # SPL 框架代码
├── cmd/                # 所有 U-Boot 命令实现（cmd/fdt.c、cmd/bootm.c...）
├── env/                # 环境变量后端（env/mmc.c、env/sf.c、env/flags.c）
├── lib/                # libfdt、crypto（RSA 验签在 lib/rsa/）
├── dts/                # 设备树构建规则
├── tools/              # mkimage / dumpimage / fdtgrep 等主机工具
└── Kconfig / Makefile
```

记忆锚点：**新板子适配 = configs + board + arch/xxx/dts + include/configs 四个地方**。

### 1.2 board 适配流程（新板子要动哪些文件）

假设基于 RK3568 EVB 派生一块自己的板子 `myboard`，最小适配步骤：

```bash
# 1. 复制一份 defconfig
cp configs/evb-rk3568_defconfig configs/myboard-rk3568_defconfig
# 修改其中的 CONFIG_DEFAULT_DEVICE_TREE="rk3568-myboard"

# 2. 新建设备树（通常从参考板复制再改）
cp arch/arm/dts/rk3568-evb.dts arch/arm/dts/rk3568-myboard.dts
# 并在 arch/arm/dts/Makefile 中追加：
#   dtb-$(CONFIG_ROCKCHIP_RK3568) += rk3568-myboard.dtb

# 3. 板级代码（如果参考板的 board 代码够用，可以直接复用，只改 MAINTAINERS）
mkdir -p board/myvendor/myboard
# 需要的文件：Makefile、myboard.c、Kconfig、MAINTAINERS

# 4. 编译验证
make myboard-rk3568_defconfig
make CROSS_COMPILE=aarch64-linux-gnu- -j$(nproc)
```

`board/myvendor/myboard/Kconfig` 最小模板：

```kconfig
if TARGET_MYBOARD_RK3568

config SYS_BOARD
	default "myboard"        # 对应 board/<vendor>/<SYS_BOARD>/

config SYS_VENDOR
	default "myvendor"

config SYS_CONFIG_NAME
	default "myboard"        # 对应 include/configs/myboard.h

endif
```

板级 C 代码里最常需要覆盖的钩子（都是弱符号，按需实现）：

```c
/* board/myvendor/myboard/myboard.c */
#include <common.h>
#include <dm.h>

/* 早期板级初始化：DM 已可用，DDR 已就绪（在 U-Boot proper 中） */
int board_init(void)
{
	/* 典型工作：使能某个板载电源、拉一个复位 GPIO */
	return 0;
}

/* 晚期初始化：网络/存储都起来之后，常用来根据硬件版本改 env */
int board_late_init(void)
{
	env_set("board_rev", "v2");   /* 把板级信息注入环境变量 */
	return 0;
}

/* 内核启动前最后修改设备树的机会（需 CONFIG_OF_BOARD_SETUP） */
int ft_board_setup(void *blob, struct bd_info *bd)
{
	/* blob 就是即将传给内核的 dtb，可用 fdt_setprop 系列修改 */
	return 0;
}
```

### 1.3 为什么适配主要是"配置"而不是"写代码"

现代 U-Boot（DM + 设备树）的设计目标就是：**SoC 级驱动全部通用，板级差异全部进设备树**。所以同一颗 SoC 的新板子，90% 的工作是改 dts（换 UART、改 DDR 参数、调 pinctrl），而不是写 C。只有板子上有特殊上电时序、特殊 EEPROM 读取需求时才需要动 board/ 下的 C 代码。这与内核的设计哲学完全一致——理解这一点，就理解了后面 DM 模型存在的意义。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| `make xxx_defconfig` 报 target 不存在 | Kconfig 里没定义 TARGET_XXX 或没被 mach 级 Kconfig include | 检查 `arch/arm/mach-xxx/Kconfig` 是否 `source` 了你的 board Kconfig |
| 编译过了但不出 dtb | `arch/arm/dts/Makefile` 忘加 `dtb-$(CONFIG_xxx) +=` | 补上后重新编译 |
| 启动卡在 SPL 无输出 | defconfig 里 `CONFIG_DEBUG_UART_BASE` 指向了错误串口 | 按原理图改 DEBUG_UART 基址与时钟 |
| 改了 include/configs/xxx.h 不生效 | 该选项已迁移到 Kconfig，头文件里的宏被忽略 | 用 `make menuconfig` 搜索确认，优先改 defconfig |
| 复制参考板后 MAC/序列号相同 | env 里 ethaddr 是拷来的 | 在 board_late_init 里从 EEPROM/efuse 读取真实 MAC |

---

## 二、DM 驱动模型：udevice / uclass / driver 三层关系

### 2.1 为什么 U-Boot 需要驱动模型

老 U-Boot 的驱动是"平铺函数 + 全局宏"风格：一个板子一个 UART 基址宏，多实例、多板子复用非常痛苦。DM（Driver Model，2014 年引入）把内核 platform device/driver 那套思想搬了过来：

```text
uclass（设备类，类似内核的 subsystem/class）
   │  例：UCLASS_SERIAL、UCLASS_MMC、UCLASS_GPIO、UCLASS_CLK
   │
driver（驱动，类似内核的 platform_driver）
   │  提供 probe/remove + 一组 uclass 规定的 ops
   │
udevice（设备实例，类似内核的 platform_device）
      每个设备树节点（或手工声明）实例化一个
```

三者关系一句话：**uclass 定义"这一类设备该长什么样"（ops 接口），driver 说"我会驱动 compatible = xxx 的硬件"，udevice 是设备树节点绑定 driver 后生成的实例**。

与内核对照（面试高频）：

| U-Boot DM | Linux 内核 | 说明 |
|-----------|-----------|------|
| `struct udevice` | `struct platform_device` / `struct device` | 设备实例 |
| `struct driver` | `struct platform_driver` | 含 of_match / probe |
| `struct uclass` | 子系统（tty/mmc/gpio 框架） | 规定统一 ops |
| `dev_read_u32()` | `of_property_read_u32()` | 读设备树属性 |
| `plat`（平台数据） | `pdata` / drvdata | 每设备私有数据 |
| bind → probe 两阶段 | 内核只有 probe | DM 的 bind 只建 udevice 不碰硬件，probe 才初始化硬件（惰性 probe，加快启动） |

**bind 与 probe 分离是 DM 的关键设计**：U-Boot 启动时先扫一遍设备树把所有 udevice bind 出来（很快，不碰硬件），只有真正用到某设备（如 `mmc dev 0`）时才 probe。这让 U-Boot 在功能变多的情况下启动依然很快。

### 2.2 U-Boot 里的设备树：和内核 dts 什么关系

U-Boot 与内核**共用同一份 dts 源码是趋势**（很多平台 `arch/arm/dts` 直接从内核同步，新版 U-Boot 已引入 `dts/upstream/` 目录直接内嵌内核设备树），但 U-Boot 有自己的专有需求，通过 **`-u-boot.dtsi` 叠加机制**解决：

```text
构建时自动 include 规则（按优先级找到第一个存在的）：
  <board>-u-boot.dtsi  →  <soc>-u-boot.dtsi  →  <arch>-u-boot.dtsi  →  u-boot.dtsi
例如编译 rk3568-myboard.dts 时，若存在 rk3568-myboard-u-boot.dtsi 会被自动追加
```

`-u-boot.dtsi` 里放什么？U-Boot/SPL 专属的属性：

```dts
/* arch/arm/dts/rk3568-myboard-u-boot.dtsi */
/ {
	chosen {
		/* SPL 阶段用哪个串口打印、从哪个 mmc 引导 */
		u-boot,spl-boot-order = "same-as-spl", &sdmmc0, &sdhci;
	};
};

&uart2 {
	/* bootph-all：该节点在 SPL/TPL/U-Boot 所有阶段都保留
	   （旧写法为 u-boot,dm-spl / u-boot,dm-pre-reloc） */
	bootph-all;
};

&sdhci {
	bootph-pre-ram;   /* DDR 初始化前（SPL 早期）就需要这个节点 */
};
```

**为什么需要 bootph-* 标记**：SPL 空间极小（片内 SRAM 常常只有 100~200KB），构建系统会用 `fdtgrep` 工具把设备树裁剪到只剩带 `bootph-*` 标记的节点，生成 SPL 专用的迷你 dtb。没标记的节点在 SPL 阶段"不存在"——这是"SPL 里 mmc 驱动 probe 不到"这类问题的头号原因。

三份产物的关系：

```text
board.dts + board-u-boot.dtsi
   │ dtc
   ├── u-boot.dtb        # U-Boot proper 用（完整）
   └── spl/u-boot-spl.dtb # fdtgrep 裁剪后，只含 bootph-* 节点
内核 dtb 是另外独立编译的（内核源码树里），U-Boot 只负责加载它、传给内核
```

注意区分两个容易混淆的概念：**U-Boot 控制用 dtb**（描述 U-Boot 自己能用的设备，编进 u-boot.bin）和**传给内核的 dtb**（`booti ${kernel_addr_r} - ${fdt_addr_r}` 里那个）。它们可以是同一份，也可以完全不同。

### 2.3 一个最小 DM 驱动示例

以一个虚构的"板载 LED 控制器"演示 DM 驱动全套要素（可直接放进 `drivers/misc/` 编译）：

设备树节点：

```dts
myled: led-ctrl@fe760000 {
	compatible = "demo,led-ctrl";
	reg = <0x0 0xfe760000 0x0 0x100>;
	blink-rate-ms = <500>;        /* 自定义属性：闪烁周期 */
};
```

驱动代码：

```c
/* drivers/misc/demo_led.c */
#include <common.h>
#include <dm.h>
#include <asm/io.h>

/* 每设备私有数据：从设备树解析的内容放这里 */
struct demo_led_plat {
	fdt_addr_t base;       /* 寄存器基址 */
	u32 blink_ms;          /* 闪烁周期 */
};

/* 阶段1：of_to_plat —— 只解析设备树，不碰硬件（bind 之后、probe 之前调用） */
static int demo_led_of_to_plat(struct udevice *dev)
{
	struct demo_led_plat *plat = dev_get_plat(dev);

	plat->base = dev_read_addr(dev);          /* 解析 reg 属性 */
	if (plat->base == FDT_ADDR_T_NONE)
		return -EINVAL;

	/* 读自定义属性，读不到就给默认值 1000 */
	plat->blink_ms = dev_read_u32_default(dev, "blink-rate-ms", 1000);
	return 0;
}

/* 阶段2：probe —— 真正初始化硬件（第一次被使用时才调用，惰性） */
static int demo_led_probe(struct udevice *dev)
{
	struct demo_led_plat *plat = dev_get_plat(dev);

	writel(1, plat->base + 0x00);             /* 假设 0x00 是使能寄存器 */
	printf("demo-led: base=%llx rate=%ums\n",
	       (u64)plat->base, plat->blink_ms);
	return 0;
}

/* compatible 匹配表：和内核的 of_device_id 一模一样 */
static const struct udevice_id demo_led_ids[] = {
	{ .compatible = "demo,led-ctrl" },
	{ }
};

/* 驱动声明：U_BOOT_DRIVER 宏把驱动放进链接期列表（linker list），
   启动时 DM 遍历这个列表和设备树做 compatible 匹配 */
U_BOOT_DRIVER(demo_led) = {
	.name       = "demo_led",
	.id         = UCLASS_MISC,               /* 属于 MISC 设备类 */
	.of_match   = demo_led_ids,
	.of_to_plat = demo_led_of_to_plat,
	.plat_auto  = sizeof(struct demo_led_plat), /* DM 自动分配 plat 内存 */
	.probe      = demo_led_probe,
};
```

关键机制说明：

- **linker list**：`U_BOOT_DRIVER` 不是注册函数，而是把结构体放进特殊链接段（`.u_boot_list_2_driver_*`）。U-Boot 没有 initcall 机制，靠链接期收集所有 driver/uclass/command——这也是为什么 U-Boot 里"注册"不需要任何运行时调用。
- **`plat_auto`**：告诉 DM 框架在 bind 时自动 malloc 这块私有数据，probe 前通过 `dev_get_plat()` 取——对应内核里手动 `devm_kzalloc`。
- 命令行调试 DM：`dm tree` 看设备树绑定结果（哪个节点绑了哪个驱动、是否已 probe），`dm uclass` 按类列出设备。排查"设备不工作"先看 `dm tree` 里它有没有出现、状态是不是 `+`（已 probe）。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| `dm tree` 里根本没有该设备 | compatible 不匹配 / 节点 status=disabled / 驱动没编进来 | 核对拼写；确认 Kconfig 使能；`status="okay"` |
| U-Boot 里能用，SPL 里 probe 不到 | 节点没有 `bootph-*` 标记，被 fdtgrep 裁掉 | 在 `-u-boot.dtsi` 加 `bootph-all` 或 `bootph-pre-ram` |
| probe 从来不执行 | DM 是惰性 probe，没人用它就不 probe | 用 `dm tree` 确认；需要强制启动时 probe 可加 `DM_FLAG_PROBE_AFTER_BIND` |
| dev_read_addr 返回 FDT_ADDR_T_NONE | 父节点 `#address-cells/#size-cells` 与 reg 写法不一致 | 对齐 cells 数；64 位 SoC 常见 2+2 |
| 改了 dts 不生效 | 只重编了 U-Boot 没重编 dtb，或烧写的镜像没包含新 dtb | `make` 会一起重编，确认烧的是新 u-boot-rockchip.bin 等打包产物 |
| 同一驱动老代码风格冲突 | 板子还在用非 DM 遗留驱动（CONFIG_DM_xxx 未开） | 现代 U-Boot 强制 DM 化，打开对应 CONFIG_DM_* |

---

## 三、SPL 深入

### 3.1 为什么需要 SPL（回顾 + 深化）

基础笔记已讲：BootROM 只能加载小程序到片内 SRAM，DDR 未初始化。这里深化两个问题：

**问题 1：SPL 和 U-Boot proper 是同一份源码吗？**
是。SPL 是用**同一棵源码树、不同配置**编出来的精简版：`CONFIG_SPL_BUILD` 宏控制编译哪些文件，`CONFIG_SPL_*` 系列开关控制 SPL 里包含哪些框架（如 `CONFIG_SPL_MMC`、`CONFIG_SPL_DM`）。产物是 `spl/u-boot-spl.bin`。有些平台还有更小的 TPL（Tertiary），形成 TPL→SPL→proper 三级，用于 SRAM 特别小的芯片。

**问题 2：SPL 到底做哪几件事？**

```text
SPL 主流程（common/spl/spl.c: board_init_r）：
1. 早期初始化：时钟树基本配置、调试串口
2. ★ DDR 初始化（最核心的任务）
3. 按 boot order 探测启动介质（MMC/SPI/USB...）
4. 从介质加载 U-Boot proper（或直接加载内核 = falcon mode）到 DDR
5. 跳转
```

### 3.2 SPL 里 DDR 初始化的位置

DDR 初始化代码在哪，各平台不同，但套路一致——**RAM 也是一个 uclass（UCLASS_RAM）驱动**：

```text
drivers/ram/                    # DM 化的 DDR 驱动
├── rockchip/sdram_rk3399.c     # Rockchip 各 SoC 的 DDR 驱动
├── imx/
└── ...

调用路径（以 DM 化平台为例）：
board_init_f (SPL)
  → spl_early_init()            # 建立早期 DM，解析 SPL 裁剪版 dtb
  → uclass_get_device(UCLASS_RAM, 0, &dev)
      → ram 驱动 probe          # ★ 就是在这里训练/初始化 DDR
  → 之后 DDR 可用，spl_load_image 加载 proper
```

DDR 参数（频率、时序、ODT 等）从哪来？**设备树**。例如 Rockchip 在 dts 里有一个巨大的 `dmc` 节点内嵌整套时序参数（由厂商工具生成），SPL 的 ram 驱动读取它完成训练。所以"换 DDR 颗粒"这种硬件改动，软件侧动作通常是：用厂商工具重新生成 DDR 参数 blob/dtsi → 替换 → 重编 SPL。

注意：部分平台（如 i.MX 系列部分方案、全志）DDR 初始化不走 DM，而是平台专有代码或厂商闭源 blob（如 Rockchip 的 `rkbin` 里的 ddr.bin 可以替代 SPL 的 DDR 功能）。看懂自己平台的启动打包脚本（生成最终烧写镜像那一步）就能确认 DDR init 到底由谁做。

### 3.3 falcon mode（猎鹰模式）

**概念**：SPL 跳过 U-Boot proper，直接加载并启动 Linux 内核。

```text
普通路径：  BootROM → SPL → U-Boot proper（~1-2s）→ kernel
falcon：    BootROM → SPL ──────────────────────→ kernel
```

**为什么可行**：U-Boot proper 对"启动内核"这件事的贡献本质上只有三样——把 kernel/dtb 搬进内存、准备好 bootargs、跳转。这三样 SPL 都能做，前提是**事先把内核需要的参数固化下来**（因为 SPL 没有命令行让你现场折腾）。

**实现要点**：

1. 打开 `CONFIG_SPL_OS_BOOT`。
2. 先用普通路径启动一次，在 U-Boot 里执行 `spl export fdt ${loadaddr} - ${fdt_addr_r}`——这条命令把"bootm 准备好的、已注入 bootargs 的最终设备树"导出，写到约定的存储位置（如 MMC 的固定扇区）。
3. 之后 SPL 每次启动直接读这份预处理好的 dtb + kernel 镜像，跳转。
4. 通常保留一个逃生通道：检测某 GPIO（或启动计数）决定走 falcon 还是回落到完整 U-Boot，否则烧错内核就变砖。

**适用场景**：车载（倒车影像要求 2s 内出画面）、快启动需求的消费电子。代价是灵活性——每次改内核/bootargs 都要重新 `spl export`。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| SPL 打印 "unable to select a mode" 后卡住 | SPL 里 MMC 驱动不完整（缺 pinctrl/clk 节点的 bootph 标记） | 给 mmc、其时钟和 pinctrl 节点都加 `bootph-pre-ram` |
| SPL 二进制超过 SRAM 大小链接报错 | SPL 塞了太多功能（文件系统、USB 等） | 裁剪 CONFIG_SPL_*；字符串/日志是大头，关 CONFIG_SPL_LOG |
| DDR 初始化失败反复重启 | DDR 参数与颗粒不匹配 | 用厂商工具按颗粒 datasheet 重新生成参数 |
| falcon 模式启动的内核 bootargs 是旧的 | 改了 env 但没重新 spl export | 每次变更后重新 export 覆盖固化区 |
| BootROM 不认烧进去的 SPL | 缺平台要求的镜像头（如 Rockchip idbloader、i.MX IVT） | 用平台打包工具（mkimage -T rksd 等）生成带头镜像 |

---

## 四、环境变量存储机制

### 4.1 env 到底存在哪

`saveenv` 把整个环境变量块写到 defconfig 指定的后端。常见后端与关键配置：

```text
CONFIG_ENV_IS_IN_MMC=y          # 存 eMMC/SD
CONFIG_ENV_OFFSET=0x3f8000      # ★ 相对存储器起始的字节偏移
CONFIG_ENV_SIZE=0x8000          # env 块总大小（32KB）
CONFIG_SYS_MMC_ENV_DEV=0        # 哪个 mmc 控制器
CONFIG_SYS_MMC_ENV_PART=0       # 0=用户区，1/2=eMMC boot 分区

CONFIG_ENV_IS_IN_SPI_FLASH=y    # 存 SPI NOR
CONFIG_ENV_OFFSET=0xe0000
CONFIG_ENV_SECT_SIZE=0x10000    # 擦除块大小（NOR 必须按块擦）
```

**这个偏移是"裸偏移"**，不在任何文件系统/分区表里——所以分区规划时必须给它留白，否则 `saveenv` 会直接踩坏该位置的数据（经典事故：env offset 和内核分区重叠，saveenv 之后内核起不来）。

### 4.2 env 块的内部格式与 CRC

```text
单份 env 布局（CONFIG_ENV_SIZE 大小）：
┌───────────┬──────────────────────────────────────┐
│ CRC32(4B) │ "key=value\0key=value\0...\0\0" 数据区 │
└───────────┴──────────────────────────────────────┘

冗余 env 布局（多一个 flags 字节）：
┌───────────┬──────────┬───────────────────────────┐
│ CRC32(4B) │ flags(1B)│ 数据区                     │
└───────────┴──────────┴───────────────────────────┘
```

启动时 U-Boot 读出 env 块，校验 CRC32：**不匹配就打印 `Warning: Bad CRC, using default environment` 并回落到编译进二进制的默认 env**。所以第一次烧写后必然出现这条警告（存储区还是全 0xFF/全 0），`saveenv` 一次即可消除。

### 4.3 redundant env（双份冗余）

`saveenv` 是"擦除+写入"，如果写到一半掉电，env 就损坏了。冗余机制解决这个问题：

```text
CONFIG_ENV_OFFSET=0x3f0000          # 主份
CONFIG_ENV_OFFSET_REDUND=0x3f8000   # 冗余份
```

工作原理：两份 env 各带一个 `flags` 计数字节。**saveenv 永远写"较旧"的那份**，写完才更新其 flags 为更新的序号。启动时选 CRC 正确且 flags 较新的一份。这样任何时刻至少有一份完整 env，写入掉电只会丢"这一次的修改"，不会全丢。

### 4.4 fw_setenv / fw_printenv：Linux 用户态改 env

量产设备经常需要在 Linux 里改启动参数（如 OTA 切换 A/B 系统槽位），这就是 `libubootenv`（旧版叫 u-boot-tools）提供的 `fw_printenv`/`fw_setenv`：

```bash
# /etc/fw_env.config —— 必须与 U-Boot 的 defconfig 严格一致！
# 设备            偏移      env大小   (NOR还需擦除块大小)
/dev/mmcblk0      0x3f0000  0x8000
/dev/mmcblk0      0x3f8000  0x8000    # 第二行 = 冗余份

fw_printenv bootcmd          # 读
fw_setenv boot_slot b        # 写（原子性由冗余机制保证）
fw_setenv bootargs           # 不给值 = 删除该变量
```

OTA A/B 启动的经典配合（U-Boot 侧脚本 + Linux 侧 fw_setenv）：

```bash
# U-Boot 环境变量里写启动选择逻辑（bootcmd 调用）
setenv bootcmd 'if test ${boot_slot} = b; then run boot_b; else run boot_a; fi'
# Linux OTA 完成后切槽：
fw_setenv boot_slot b && fw_setenv boot_count 0
```

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 每次开机都 Bad CRC | env 区从未成功写入，或 offset 配错读到了垃圾 | saveenv 一次；核对 CONFIG_ENV_OFFSET |
| saveenv 后文件系统损坏 | env offset 落在分区数据区内 | 重新规划分区，env 区留白 |
| fw_setenv 报 Bad CRC 且写完 U-Boot 读不到 | fw_env.config 与 defconfig 的 offset/size 不一致 | 逐项核对（含是否冗余、eMMC boot 分区号） |
| fw_setenv 偶发把 env 写坏 | 单份 env + 写入时掉电 | 启用 redundant env 并在 fw_env.config 配两行 |
| eMMC 上读不到 env | env 在 boot 分区（PART=1）而 fw_env.config 指向用户区 | 设备写成 /dev/mmcblk0boot0 并确认解除只读 |
| env 改了重启就丢 | 只 setenv 没 saveenv；或 CONFIG_ENV_IS_NOWHERE=y | saveenv；检查 env 后端配置 |

---

## 五、fdt 命令实操：bootloader 阶段修改设备树

### 5.1 为什么要在 U-Boot 阶段改设备树

三类典型场景：

1. **一份固件多种硬件**：同一镜像跑不同内存容量/不同屏幕的板子，U-Boot 探测硬件后改 dtb，比维护 N 份 dtb 干净。
2. **运行时信息注入**：MAC 地址（从 efuse/EEPROM 读出）、内存大小、启动介质、序列号——这些编译期不知道，只有 bootloader 知道。
3. **调试**：不重编内核 dtb，现场开关一个设备节点验证问题。

**为什么有些参数适合 U-Boot 改而不是写死在 dts**：原则是"编译期确定的进 dts，运行期才知道的由 bootloader 注入"。MAC 地址是最典型的例子——写死在 dts 会导致所有板子 MAC 相同；U-Boot 从 efuse 读出后注入 `local-mac-address`，内核网卡驱动直接使用。`memory` 节点同理：U-Boot 完成 DDR 探测后知道真实容量，会自动 fixup memory 节点（`bootm/booti` 流程里的 `image_setup_libfdt`）。

### 5.2 fdt 命令全流程实操

```bash
# 0. 把 dtb 加载进内存（load 命令来自基础笔记，不赘述）
load mmc 0:1 ${fdt_addr_r} board.dtb

# 1. 告诉 fdt 子系统工作地址（此后所有 fdt 命令都操作这份 dtb）
fdt addr ${fdt_addr_r}

# 2. ★ 扩大 dtb 缓冲区 —— dtb 是紧凑格式，原地加属性会溢出！
fdt resize 8192            # 追加 8KB 空闲空间（新增节点/属性前必做）

# 3. 查看
fdt print /                 # 打印整棵树（慎用，很长）
fdt print /chosen           # 打印某节点
fdt list /soc/serial@fe660000   # 只列该节点自身属性，不递归

# 4. 修改/新增属性
fdt set /chosen bootargs "console=ttyS2,1500000 root=/dev/mmcblk0p3 rw"
fdt set /soc/serial@fe660000 status "okay"
fdt set /soc/ethernet@fe010000 local-mac-address [00 11 22 33 44 55]  # 字节数组
fdt set /memory@0 reg <0x0 0x0 0x0 0x80000000>                        # cell 数组(2GB)

# 5. 新建节点
fdt mknode / my-hw-info
fdt set /my-hw-info board-rev "v2.1"

# 6. 删除
fdt rm /soc/wifi@fe310000            # 删除整个节点
fdt rm /chosen bootargs              # 只删属性

# 7. 用修改后的 dtb 启动（booti 第三个参数就是刚才那份地址）
booti ${kernel_addr_r} - ${fdt_addr_r}
```

### 5.3 bootargs 注入的两条通道（重要辨析）

内核最终看到的 cmdline 来自 `/chosen/bootargs`，但它的来源有两条通道：

```text
通道A（主流）：U-Boot 环境变量 bootargs
   booti/bootm 启动流程会自动执行 fixup：
   把 env 里的 ${bootargs} 写入 dtb 的 /chosen/bootargs（覆盖 dts 里写的）
通道B：dts 里 chosen { bootargs = "..." }
   仅当 env 里没有 bootargs（或 fixup 被关闭）时才生效
```

所以基础笔记里"dts 的 bootargs 可被 U-Boot 覆盖"的机制真相是：`bootm` 调用 `fdt_chosen()` 主动改写了这份 dtb。如果你手工 `fdt set /chosen bootargs` 之后又发现被 env 覆盖了，就是这个 fixup 在起作用——要么直接改 env，要么 `setenv bootargs`（清空）让 fdt 里的生效。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| fdt set 报 FDT_ERR_NOSPACE | dtb 无剩余空间 | 先 `fdt resize 8192` |
| fdt addr 后 print 报 bad magic | 地址上不是 dtb（load 失败或地址被内核镜像覆盖） | 确认 load 成功；kernel/fdt/ramdisk 地址间距要够 |
| 手工 fdt set 的 bootargs 没生效 | booti 时被 env 的 bootargs fixup 覆盖 | 清空 env bootargs 或直接改 env |
| 节点路径写不对 | 节点名带单元地址，必须全名 `serial@fe660000` | 先 `fdt print /soc` 逐层确认；也可用别名 |
| 设置的字节数组变成了字符串 | `[..]` 与 `<..>` 与 `"..."` 语义不同 | 字节数组用 `[00 11]`，cell 用 `<0x1>`，字符串用引号 |
| 改完 dtb 内核仍用旧配置 | booti 传的 fdt 地址不是修改的那份 | 确认 fdt addr 与 booti 第三参数一致 |

---

## 六、FIT image 深入与 verified boot

### 6.1 its 文件编写（多镜像 + 多配置）

FIT（Flattened Image Tree）用设备树语法描述一组镜像。基础笔记提过概念，这里给一个**多 dtb 多配置**的完整 its：

```dts
/* fit.its —— mkimage -f fit.its image.fit */
/dts-v1/;

/ {
	description = "MyBoard kernel FIT";
	#address-cells = <1>;

	images {
		kernel {
			description = "Linux kernel";
			data = /incbin/("Image.gz");       /* 直接内嵌文件 */
			type = "kernel";
			arch = "arm64";
			os = "linux";
			compression = "gzip";              /* U-Boot 负责解压 */
			load = <0x02080000>;               /* 解压目标地址 */
			entry = <0x02080000>;
			hash-1 { algo = "sha256"; };       /* 完整性校验 */
		};
		fdt-evb {
			description = "EVB dtb";
			data = /incbin/("rk3568-evb.dtb");
			type = "flat_dt";
			arch = "arm64";
			compression = "none";
			hash-1 { algo = "sha256"; };
		};
		fdt-myboard {
			description = "MyBoard dtb";
			data = /incbin/("rk3568-myboard.dtb");
			type = "flat_dt";
			arch = "arm64";
			compression = "none";
			hash-1 { algo = "sha256"; };
		};
		ramdisk {
			description = "initramfs";
			data = /incbin/("rootfs.cpio.gz");
			type = "ramdisk";
			arch = "arm64";
			os = "linux";
			compression = "none";              /* cpio.gz 由内核解压，这里写 none */
			hash-1 { algo = "sha256"; };
		};
	};

	configurations {
		default = "conf-myboard";              /* 不指定时用的配置 */
		conf-evb {
			description = "boot on EVB";
			kernel = "kernel";
			fdt = "fdt-evb";
			ramdisk = "ramdisk";
		};
		conf-myboard {
			description = "boot on MyBoard";
			kernel = "kernel";
			fdt = "fdt-myboard";
			ramdisk = "ramdisk";
		};
	};
};
```

制作与启动：

```bash
mkimage -f fit.its image.fit          # 打包
mkimage -l image.fit                  # 查看内容

# U-Boot 中：
load mmc 0:1 ${loadaddr} image.fit
bootm ${loadaddr}                     # 用 default 配置
bootm ${loadaddr}#conf-evb            # ★ # 号指定配置 —— 一个镜像适配多板
```

FIT 相对"kernel+dtb 散文件"的核心价值：**原子性**（一个文件整体更新，不会出现 kernel 新 dtb 旧的中间态）、**自带 hash/签名**、**多配置**。

### 6.2 签名验证：verified boot 的 U-Boot 环节

FIT 的签名机制：hash 保证完整性，签名保证**来源可信**。做法是给 configuration 签名（比只签 image 更安全，防止"镜像重组攻击"——用旧的已签名 kernel 搭配新 dtb 组装恶意配置）：

```dts
	configurations {
		default = "conf-myboard";
		conf-myboard {
			kernel = "kernel";
			fdt = "fdt-myboard";
			signature-1 {
				algo = "sha256,rsa2048";
				key-name-hint = "dev";         /* 对应 dev.key/dev.crt */
				sign-images = "kernel", "fdt"; /* 签名覆盖这些镜像的内容 */
			};
		};
	};
```

完整操作流：

```bash
# 1. 生成 RSA 密钥对
openssl genrsa -out keys/dev.key 2048
openssl req -batch -new -x509 -key keys/dev.key -out keys/dev.crt

# 2. 签名打包：私钥签 FIT，公钥写入 U-Boot 的控制 dtb
mkimage -f fit.its -k keys -K u-boot.dtb -r image.fit
#   -k keys     私钥目录
#   -K u-boot.dtb  ★ 把公钥嵌入 U-Boot 自己的 dtb（/signature 节点）
#   -r          标记 key 为 required，即验证失败必须拒绝启动

# 3. 用带公钥的 u-boot.dtb 重新打包 U-Boot 并烧写
#    （defconfig 需 CONFIG_FIT_SIGNATURE=y，此时 bootm 强制验签）
```

验证发生在 `bootm` 内部：读取 U-Boot dtb 中 `/signature/key-dev` 的公钥 → 计算所选 configuration 的哈希 → RSA 验签 → 失败则拒绝启动（打印 `Bad Data Hash` / `- ` 验签失败标记）。

### 6.3 完整信任链：ROM → SPL → U-Boot → kernel（面试高频）

verified boot 的本质是**每一级用"自己拥有的可信公钥"验证下一级，把信任从硬件不可改的根一路传递下去**：

```text
┌────────────┐  芯片出厂固化，不可修改 —— 信任根（Root of Trust）
│  BootROM   │  公钥哈希烧在 eFuse（OTP）里
└─────┬──────┘
      │ 验证 SPL 镜像签名（用 eFuse 中公钥哈希核对镜像携带的公钥，再验签）
┌─────▼──────┐
│    SPL     │  编译时内嵌了下一级的公钥（或沿用 eFuse 公钥体系）
└─────┬──────┘
      │ 验证 U-Boot proper（FIT 格式，CONFIG_SPL_FIT_SIGNATURE）
┌─────▼──────┐
│  U-Boot    │  控制 dtb 中嵌有内核 FIT 的公钥（mkimage -K 注入）
└─────┬──────┘
      │ 验证 kernel FIT（CONFIG_FIT_SIGNATURE）
┌─────▼──────┐
│  Kernel    │  再往下可用 dm-verity 保证 rootfs 只读分区完整性
└────────────┘
```

面试常被追问的三点：

1. **信任根为什么必须在硬件里**：任何存在可改介质上的公钥都可能被替换。eFuse 一次性编程 + BootROM 掩膜固化，攻击者无法替换第一级验证逻辑和密钥，链条才成立。
2. **私钥永远不上设备**：设备上只有公钥（或公钥哈希）。私钥在签名服务器/HSM，泄露私钥 = 整条链作废，所以量产密钥管理比技术实现更关键。
3. **验签失败的策略**：安全启动闭环要求"验证失败即停止启动"（或进入恢复模式），若只打印警告继续启动（很多开发板默认如此），链条形同虚设。`mkimage -r`（required key）就是把策略从"可选"变"强制"。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| bootm 提示 `Verifying Hash ... error` | 镜像传输损坏，或 its 里 data 文件在签名后又被改动 | 重新打包；用 crc32/md5sum 双侧核对 |
| 签名验证总是 `-`（跳过） | U-Boot 未开 CONFIG_FIT_SIGNATURE，或公钥没进控制 dtb | 检查 config；确认烧写的 U-Boot 用的是 -K 处理过的 dtb |
| mkimage -K 后 u-boot.dtb 变大导致打包失败 | dtb 预留空间不足 | its 编译时给 u-boot.dtb 预留 padding，或重编 U-Boot |
| 签了 image 却仍可被重组攻击 | 只签 images 没签 configurations | signature 节点放到 configuration 层，配 sign-images |
| bootm #conf 选不到配置 | 配置名拼错或 default 缺失 | `mkimage -l` 核对配置名 |
| 换 initramfs 后启动失败但验签通过 | ramdisk 不在 sign-images 列表里 | 把 ramdisk 加入 sign-images |

---

## 七、设备树进阶属性：clocks / resets / power-domains / regulator

基础笔记讲了 reg/中断/GPIO/pinctrl，这里补齐另外四大资源。它们共同的模式是：**消费者节点用 `<资源>s = <&提供者 参数>` 引用 + 用 `<资源>-names` 命名**，驱动侧用对应 `devm_*_get` API 按名字取。

### 7.1 clocks / clock-names

```dts
/* 提供者：时钟控制器（SoC dtsi 里，一般不用你写） */
cru: clock-controller@fdd20000 {
	compatible = "rockchip,rk3568-cru";
	reg = <0x0 0xfdd20000 0x0 0x1000>;
	#clock-cells = <1>;            /* 引用时需要 1 个参数（时钟 ID） */
};

/* 消费者：你的外设节点 */
mydev: myuart@fe660000 {
	compatible = "demo,myuart";
	reg = <0x0 0xfe660000 0x0 0x100>;
	clocks = <&cru SCLK_UART2>, <&cru PCLK_UART2>;
	clock-names = "baudclk", "apb_pclk";
	/* SCLK_UART2 等是头文件里的宏：
	   #include <dt-bindings/clock/rk3568-cru.h> */
};
```

两个时钟各是什么：`baudclk` 是功能时钟（决定波特率），`apb_pclk` 是总线时钟（不开它连寄存器都读不了——**访问寄存器前必须使能总线时钟，否则总线 abort**，这是"读寄存器就死机"的最常见原因）。

驱动侧 API（内核）：

```c
#include <linux/clk.h>

static int mydrv_probe(struct platform_device *pdev)
{
	struct clk *baud, *pclk;
	int ret;

	/* 按 clock-names 里的名字获取；devm_ 前缀 = 驱动卸载自动释放 */
	baud = devm_clk_get(&pdev->dev, "baudclk");
	if (IS_ERR(baud))
		return dev_err_probe(&pdev->dev, PTR_ERR(baud),
				     "获取 baudclk 失败\n");
	pclk = devm_clk_get(&pdev->dev, "apb_pclk");
	if (IS_ERR(pclk))
		return PTR_ERR(pclk);

	/* prepare（可睡眠的准备，如使能 PLL）+ enable（原子的开门）
	   分成两步是因为 enable 可能在原子上下文调用，而 PLL 锁定需要睡眠 */
	ret = clk_prepare_enable(pclk);      /* 先开总线时钟！ */
	if (ret)
		return ret;
	ret = clk_prepare_enable(baud);
	if (ret)
		goto err_pclk;

	clk_set_rate(baud, 48000000);        /* 设置频率（会向上游传播） */
	dev_info(&pdev->dev, "baud 实际频率 %lu\n", clk_get_rate(baud));
	return 0;

err_pclk:
	clk_disable_unprepare(pclk);
	return ret;
}
```

面试高频："为什么 clk 有 prepare/enable 两级？"——`clk_enable/clk_disable` 必须可在中断上下文（原子）调用，但很多时钟的开启涉及 PLL 锁定等待（要睡眠）。于是拆成 `prepare`（进程上下文、可睡眠）+ `enable`（原子、快速），`clk_prepare_enable` 只是两者的连招。

### 7.2 resets

外设复位线由复位控制器管理。很多 IP 上电后必须先解除复位（deassert）才能工作：

```dts
mydev: myuart@fe660000 {
	/* ... */
	resets = <&cru SRST_P_UART2>, <&cru SRST_S_UART2>;
	reset-names = "apb", "func";
};
```

```c
#include <linux/reset.h>

	struct reset_control *rst;

	rst = devm_reset_control_get_exclusive(&pdev->dev, "func");
	if (IS_ERR(rst))
		return PTR_ERR(rst);

	reset_control_assert(rst);       /* 拉复位 */
	usleep_range(10, 20);            /* 保持时间看 IP 手册 */
	reset_control_deassert(rst);     /* 解除复位，IP 开始工作 */
	/* 或一步到位的脉冲复位： reset_control_reset(rst); */
```

### 7.3 power-domains

SoC 为省电把外设分组供电（电源域）。域断电时访问其中外设的寄存器 = 总线挂死。设备树里声明设备属于哪个域，内核 genpd 框架在 probe 前自动上电：

```dts
gpu: gpu@fde60000 {
	compatible = "arm,mali-bifrost";
	power-domains = <&power RK3568_PD_GPU>;   /* 属于 GPU 电源域 */
};
```

驱动侧**通常什么都不用写**——设备绑定时 genpd 自动 attach 并在 runtime PM resume 时上电。驱动只需正确使用 runtime PM：

```c
	pm_runtime_enable(&pdev->dev);
	ret = pm_runtime_resume_and_get(&pdev->dev);  /* 确保域已上电再碰寄存器 */
	/* ... 访问硬件 ... */
	pm_runtime_put(&pdev->dev);                    /* 允许域断电省电 */
```

### 7.4 regulator（vcc-supply）

板级电源（PMIC 的 LDO/DCDC）用 regulator 框架描述。**命名约定：`<名字>-supply`**，名字来自设备 binding 文档（如 MMC 的 `vmmc`、传感器的 `vdd`）：

```dts
/* 提供者：PMIC（I2C 设备）内部的一路 LDO */
&i2c0 {
	rk809: pmic@20 {
		compatible = "rockchip,rk809";
		regulators {
			vcc3v3_sd: LDO_REG4 {
				regulator-name = "vcc3v3_sd";
				regulator-min-microvolt = <3300000>;
				regulator-max-microvolt = <3300000>;
				regulator-boot-on;      /* 启动阶段保持开启 */
			};
		};
	};
};

/* 消费者：SD 卡控制器 */
&sdmmc0 {
	vmmc-supply = <&vcc3v3_sd>;      /* ★ 属性名 = binding 规定的名字 + "-supply" */
	status = "okay";
};
```

```c
#include <linux/regulator/consumer.h>

	struct regulator *vmmc;

	/* 注意：get 的名字是 "vmmc"，框架自动找 "vmmc-supply" 属性 */
	vmmc = devm_regulator_get(&pdev->dev, "vmmc");
	if (IS_ERR(vmmc))
		return PTR_ERR(vmmc);

	regulator_set_voltage(vmmc, 3300000, 3300000);  /* 单位微伏 */
	ret = regulator_enable(vmmc);                    /* 引用计数式开启 */
	/* ... */
	regulator_disable(vmmc);   /* enable/disable 必须严格配对，否则计数泄漏 */
```

**为什么 regulator 是引用计数的**：一路电源可能给多个设备供电（共享 rail）。A 设备 disable 时如果 B 还在用，电不能真的关——框架靠计数决定何时真正关断。这也是"我 disable 了但电压还在"的原因（别人还持有）或"regulator-always-on 属性存在"的意义（防止误关系统关键电源）。

### 7.5 四种资源的统一心智模型

```text
                提供者节点                    消费者节点                 驱动 API
clock    #clock-cells + 时钟驱动     clocks/clock-names          devm_clk_get
reset    #reset-cells                resets/reset-names          devm_reset_control_get
power    #power-domain-cells         power-domains               (genpd 自动) + runtime PM
supply   regulator 子节点            xxx-supply                  devm_regulator_get
中断      #interrupt-cells(已学)      interrupts                  platform_get_irq
GPIO     #gpio-cells(已学)           xxx-gpios                   devm_gpiod_get
```

phandle + cells 参数化引用是设备树最重要的"语法范式"，掌握这张表后看任何新 binding 都是同一个套路。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 读外设寄存器系统直接挂死 | 总线时钟没开 / 电源域没上电 / 复位没解除 | probe 顺序：regulator→power domain→clk→deassert reset→访问寄存器 |
| devm_clk_get 返回 -EPROBE_DEFER | 时钟提供者驱动还没 probe | 正常现象，内核会自动重试；不要当错误处理死 |
| clk_set_rate 设了没变 | 该时钟无 set_rate 能力或被上游共享钳制 | `cat /sys/kernel/debug/clk/clk_summary` 查时钟树 |
| regulator_get 拿到 dummy regulator | dts 里没写 xxx-supply，框架给了假 regulator 兜底 | 补 supply 属性；开 CONFIG_REGULATOR_DEBUG 观察 |
| 系统 suspend 后外设失联 | 电源域断电丢寄存器状态，驱动没做 resume 恢复 | 实现 runtime PM/系统 PM 回调重新初始化 |
| disable 后电压未掉 | 共享 rail 引用计数未归零 / always-on | clk 与 regulator 同理，查 /sys/kernel/debug/regulator |

---

## 八、of_property_read_* API 族系统整理

### 8.1 总表

驱动 probe 里解析设备树属性的 API 全家福（`#include <linux/of.h>`、`<linux/property.h>`）：

| API | 读取内容 | dts 写法示例 | 返回 |
|-----|---------|-------------|------|
| `of_property_read_u32(np, name, &v)` | 单个 u32 | `foo = <100>;` | 0 或负 errno |
| `of_property_read_u64(np, name, &v)` | 单个 u64 | `foo = <0x1 0x0>;` | 同上 |
| `of_property_read_u32_array(np, name, arr, n)` | u32 数组 | `foo = <1 2 3>;` | 同上 |
| `of_property_read_variable_u32_array` | 变长数组 | 同上 | 实读个数或负 errno |
| `of_property_read_string(np, name, &str)` | 单字符串 | `foo = "abc";` | 指针指向 dtb 内存，勿修改/free |
| `of_property_read_string_index(np, name, i, &str)` | 字符串数组第 i 个 | `foo = "a", "b";` | 同上 |
| `of_property_count_strings(np, name)` | 字符串个数 | 同上 | 个数或负 errno |
| `of_property_read_bool(np, name)` | 布尔（存在即真） | `foo;` | true/false，不会失败 |
| `of_property_count_elems_of_size(np, name, 4)` | 元素个数 | `foo = <1 2 3>;` | 3 |
| `of_get_property(np, name, &len)` | 原始指针+长度 | 任意 | 底层接口，注意大端字节序！ |
| `of_parse_phandle(np, name, i)` | 第 i 个 phandle 指向的节点 | `foo = <&nodeA>;` | node 指针，用完 `of_node_put` |
| `of_parse_phandle_with_args` | phandle+参数 | `foo = <&ctrl 3 1>;` | 解析进 of_phandle_args |
| `of_get_child_by_name(np, name)` | 子节点 | 子节点结构 | 用完 of_node_put |
| `for_each_child_of_node(np, child)` | 遍历子节点 | — | 宏，break 时注意 put |
| `of_device_get_match_data(dev)` | 匹配项的 .data | of_device_id 里的私有数据 | 常用于一驱动多型号 |

现代驱动更推荐 **`device_property_read_*` 族**（`device_property_read_u32(dev, name, &v)` 等）：接口形状一致，但同时兼容设备树和 ACPI，写新驱动优先用它。

### 8.2 综合使用示例

```dts
mydev: sensor@48 {
	compatible = "demo,thermal-sensor";
	reg = <0x48>;
	sample-rate-hz = <25>;                     /* u32 */
	calib-offsets = <100 200 300>;             /* u32 数组 */
	mode = "continuous";                       /* 字符串 */
	labels = "ch0", "ch1", "ch2";              /* 字符串数组 */
	demo,fast-start;                           /* 布尔 */
	backup-sensor = <&other_sensor>;           /* phandle */
};
```

```c
static int sensor_parse_dt(struct device *dev)
{
	struct device_node *np = dev->of_node;
	struct sensor_priv *priv = dev_get_drvdata(dev);
	struct device_node *backup;
	const char *mode;
	int ret, i, nlabels;

	/* u32：读失败时给默认值的惯用写法 */
	ret = of_property_read_u32(np, "sample-rate-hz", &priv->rate);
	if (ret)
		priv->rate = 10;                     /* 属性可选，缺省 10Hz */

	/* 定长数组：个数不匹配返回 -EOVERFLOW */
	ret = of_property_read_u32_array(np, "calib-offsets",
					 priv->calib, 3);
	if (ret)
		return dev_err_probe(dev, ret, "calib-offsets 必须是 3 个\n");

	/* 字符串：str 直接指向 dtb 数据区，只读，生命周期与 dtb 相同 */
	ret = of_property_read_string(np, "mode", &mode);
	if (!ret && !strcmp(mode, "continuous"))
		priv->continuous = true;

	/* 字符串数组遍历 */
	nlabels = of_property_count_strings(np, "labels");
	for (i = 0; i < nlabels; i++) {
		const char *s;
		of_property_read_string_index(np, "labels", i, &s);
		dev_dbg(dev, "通道 %d: %s\n", i, s);
	}

	/* 布尔：只看存在性 */
	priv->fast_start = of_property_read_bool(np, "demo,fast-start");

	/* phandle：拿到引用节点，用完必须 put（引用计数） */
	backup = of_parse_phandle(np, "backup-sensor", 0);
	if (backup) {
		dev_info(dev, "备份传感器: %pOF\n", backup);
		of_node_put(backup);                 /* ★ 别忘 */
	}
	return 0;
}
```

### 8.3 底层原理：为什么读出来不需要转字节序

dtb 内所有整数都是**大端**存储（设备树规范）。`of_property_read_u32` 内部做了 `be32_to_cpu` 转换，所以你拿到的是本机字节序。但如果用底层的 `of_get_property` 直接拿指针再强转 `u32*`，在小端 ARM 上就会得到字节序颠倒的错值——这是自己解析属性时的经典翻车点。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 读出的数值是 0x64000000 而不是 0x64 | 用 of_get_property 裸读没转字节序 | 用 of_property_read_u32 或手动 be32_to_cpu |
| read_string 后 kfree 崩溃 | 字符串指针指向 dtb，不是分配的内存 | 只读使用；需要保存就 kstrdup |
| of_parse_phandle 后节点引用泄漏 | 忘了 of_node_put | 配对调用；循环中 break 也要 put |
| read_u32_array 返回 -EOVERFLOW | dts 元素个数与请求不符 | 先 count_elems 再读，或用 variable 版本 |
| 属性明明写了却读不到 | 属性写到了别的节点/被 overlay 覆盖 | `/proc/device-tree/` 或 `/sys/firmware/devicetree` 下直接查运行时值 |
| ACPI 平台驱动无法复用 | 直接用了 of_ 前缀 API | 新驱动改用 device_property_* 族 |

---

## 九、overlay 实操

基础笔记介绍了 overlay 概念（运行时叠加片段），这里补齐三条实操路径：编写、内核 configfs 动态加载、U-Boot 阶段应用。

### 9.1 编写 .dtso

现代语法（推荐，`.dtso` 后缀）：

```dts
/* enable-i2c-sensor.dtso —— 给 i2c1 挂一个温度传感器并使能 */
/dts-v1/;
/plugin/;                     /* ★ 声明这是 overlay 插件 */

/* &i2c1 是基础树里的 label：编译时留下未解析符号，
   加载时由 dtc 生成的 __fixups__ 节点指引运行时重定位 */
&i2c1 {
	status = "okay";
	#address-cells = <1>;
	#size-cells = <0>;

	temp_sensor: tmp102@48 {
		compatible = "ti,tmp102";
		reg = <0x48>;
	};
};
```

编译（**基础 dtb 必须带符号表才能被 overlay**）：

```bash
# 基础树编译时要加 -@ ，生成 __symbols__ 节点（否则 &i2c1 无从解析）
dtc -@ -I dts -O dtb base.dts -o base.dtb
# 编译 overlay
dtc -@ -I dts -O dtb enable-i2c-sensor.dtso -o enable-i2c-sensor.dtbo
# 内核构建系统里：DTC_FLAGS += -@
```

**原理一句话**：overlay 的跨树引用（`&i2c1`）在编译期无法确定 phandle 数值，dtc 把它们记录在 overlay 的 `__fixups__` 节点里；应用时（U-Boot 的 fdt apply 或内核 of_overlay_fdt_apply）查基础树的 `__symbols__` 节点找到真实 phandle，完成"动态链接"。

### 9.2 configfs 动态加载（内核运行时）

需要内核选项 `CONFIG_OF_OVERLAY=y` + `CONFIG_CONFIGFS_FS=y`（部分发行版还需 out-of-tree 的 configfs overlay 接口补丁；树莓派等平台默认可用）：

```bash
mount -t configfs none /sys/kernel/config    # 若未挂载

mkdir /sys/kernel/config/device-tree/overlays/mysensor
cat enable-i2c-sensor.dtbo > /sys/kernel/config/device-tree/overlays/mysensor/dtbo

cat /sys/kernel/config/device-tree/overlays/mysensor/status   # applied 即成功
# 验证：新节点出现在运行时设备树中，且驱动应已 probe
ls /proc/device-tree/soc/i2c@fe5a0000/tmp102@48
dmesg | tail                                  # 应看到 tmp102 probe 日志

rmdir /sys/kernel/config/device-tree/overlays/mysensor        # 卸载 overlay
```

典型用途：FPGA 加载 bitstream 后动态插入其外设节点、树莓派式插件板（HAT）、调试期免重启验证节点改动。

### 9.3 U-Boot 阶段应用 overlay

产品化更常用的方式——启动时按硬件配置选择性叠加，内核看到的直接是合成后的树：

```bash
# 手工流程
load mmc 0:1 ${fdt_addr_r} base.dtb
load mmc 0:1 ${loadaddr} enable-i2c-sensor.dtbo

fdt addr ${fdt_addr_r}
fdt resize 16384                    # ★ 必须先扩容，overlay 要往里塞节点
fdt apply ${loadaddr}               # 应用 overlay（可多次 apply 叠多个）

booti ${kernel_addr_r} - ${fdt_addr_r}
```

自动化：写进 env 脚本，按板级 ID 决定叠哪些：

```bash
setenv apply_overlays 'fdt addr ${fdt_addr_r}; fdt resize 16384; \
  for ov in ${overlay_list}; do \
    load mmc 0:1 ${loadaddr} overlays/${ov}.dtbo && fdt apply ${loadaddr}; \
  done'
setenv overlay_list "enable-i2c-sensor enable-spi1"
```

三种应用时机对比：

| 方式 | 时机 | 适用 |
|------|------|------|
| U-Boot fdt apply | 内核启动前 | 产品形态固定组合、内核无需感知 overlay |
| configfs | 运行时任意 | 热插拔硬件、FPGA、调试 |
| 内核 cmdline/固件接口（如 RPi config.txt） | 固件托管 | 平台私有机制 |

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| fdt apply 报 FDT_ERR_NOTFOUND | 基础 dtb 编译没加 -@，缺 __symbols__ | 基础树和 overlay 都用 -@ 编译 |
| fdt apply 报 FDT_ERR_NOSPACE | 没 resize | 先 `fdt resize 16384` |
| configfs 写入 dtbo 后 status 是 "unapplied" | 符号解析失败/节点冲突 | dmesg 看 OF 错误详情；核对 label 是否存在于基础树 |
| overlay 应用成功但驱动没 probe | 目标总线不支持热添加，或 status 仍 disabled | I2C/SPI/platform 支持较好；确认 overlay 里 status="okay" |
| rmdir 卸载后系统异常 | 驱动不支持 remove 路径 | overlay 卸载要求相关驱动能干净 remove，调试期慎用 |
| 多个 overlay 顺序不同结果不同 | 后应用者覆盖先应用者的同名属性 | 明确依赖顺序；避免多个 overlay 改同一属性 |

---

## 十、自测题

1. 给一颗已被 U-Boot 支持的 SoC 适配新板子，通常需要新增/修改哪四处文件？为什么大多数情况下不需要写驱动代码？
2. DM 模型中 bind 和 probe 分别做什么？为什么要拆成两阶段？
3. `-u-boot.dtsi` 文件的作用是什么？`bootph-pre-ram` 标记不加会导致什么问题？
4. U-Boot 的"控制 dtb"和"传给内核的 dtb"有什么区别？它们必须是同一份吗？
5. falcon mode 的原理是什么？为什么部署前必须先执行一次 `spl export`？
6. 描述 redundant env 的写入与选择算法，它解决了什么问题？
7. `fw_setenv` 正常工作的前提是什么？配置不一致会发生什么？
8. 为什么 `fdt set` 新增属性前要先 `fdt resize`？
9. 手工 `fdt set /chosen bootargs` 之后启动，内核 cmdline 却是 env 里的值，为什么？
10. FIT 签名为什么推荐签 configuration 而不是只签各 image？`mkimage -K` 和 `-r` 分别做什么？
11. verified boot 信任链中，为什么信任根必须放在 eFuse/BootROM 这类不可修改的载体里？
12. 驱动访问外设寄存器前，和 clk/reset/power-domain/regulator 相关的正确准备顺序是什么？漏掉总线时钟会怎样？
13. `clk_prepare` 和 `clk_enable` 为什么分开？`clk_prepare_enable` 是什么？
14. overlay 编译时基础树为什么必须加 `-@`？`__symbols__` 和 `__fixups__` 各起什么作用？

---

## 参考答案

**1.** 四处：`configs/xxx_defconfig`（板级配置）、`arch/arm/dts/` 新增 dts 并改 Makefile、`board/<vendor>/<board>/`（Kconfig/Makefile/板级 C）、`include/configs/xxx.h`（遗留宏头文件）。因为现代 U-Boot 是 DM + 设备树架构：SoC 级驱动全部通用，板级差异（外设开关、引脚、DDR 参数）都表达在设备树和配置里，只有特殊上电时序等才需要 C 代码。

**2.** bind：扫描设备树按 compatible 匹配 driver，创建 udevice 并分配 plat 数据，不接触硬件；probe：第一次实际使用设备时才初始化硬件。拆分原因：启动时把所有设备 bind 出来很便宜，硬件初始化按需惰性执行，保证功能丰富的同时启动快。

**3.** 为同名 dts 自动叠加 U-Boot 专属属性（bootph 标记、SPL 启动顺序等），避免污染与内核共享的 dts。不加 `bootph-pre-ram` 的节点会被 fdtgrep 从 SPL 的迷你 dtb 里裁掉，SPL 阶段该设备"不存在"，典型后果是 SPL 找不到 MMC/串口。

**4.** 控制 dtb 编进 u-boot 镜像，供 U-Boot 自身 DM 使用（也承载 verified boot 公钥）；传给内核的 dtb 是 booti 第三个参数指向的那份，来自存储介质，描述内核视角的硬件。可以是同一份，但通常独立维护。

**5.** falcon = SPL 跳过 U-Boot proper 直接启动内核，省 1~2 秒。因为 SPL 没有交互能力，无法运行 bootm 那套"注入 bootargs、fixup 内存节点"的逻辑，所以要先走一次正常启动，用 `spl export` 把 bootm 加工完成的最终 dtb 固化到约定存储位置，SPL 以后直接取用。

**6.** 两份 env 各带 flags 序号字节。写入时永远写较旧的一份，成功后更新其序号；读取时选 CRC 正确且序号较新的一份。解决"擦写过程掉电导致 env 全丢"的问题——任意时刻至少一份完整。

**7.** `/etc/fw_env.config` 中设备路径、偏移、大小（及冗余第二行、NOR 擦除块大小）必须与 U-Boot defconfig 完全一致。不一致时轻则读出 Bad CRC，重则往错误偏移写入、破坏相邻分区数据。

**8.** dtb 是紧凑序列化格式，节点属性紧密排列，头部记录的 totalsize 之外没有空闲空间。新增属性需要移动后续数据并扩大总大小，缓冲区不扩容就会 FDT_ERR_NOSPACE。resize 在内存中扩大缓冲区并更新头部。

**9.** booti/bootm 启动流程会执行 fdt chosen fixup：若环境变量 bootargs 非空，则用它覆盖 dtb 中 /chosen/bootargs。解决办法：直接改 env，或清空 env 的 bootargs 让 fdt 里的值保留。

**10.** 只签 image 时，攻击者可把多个"各自签名合法"的旧镜像重新组合成恶意配置（如新内核配旧的有漏洞 dtb）；签 configuration 把 kernel+fdt+ramdisk 的组合关系一起锁定。`-K` 把签名用的公钥写入指定的 U-Boot 控制 dtb；`-r` 把该 key 标记为 required，使验签失败时 bootm 拒绝启动而非仅警告。

**11.** 链条的安全性等于最薄弱一环。若第一级公钥存在可写介质上，攻击者替换公钥+镜像即可伪造整条链。eFuse 一次性编程、BootROM 掩膜固化，物理上不可修改，才能充当 Root of Trust。

**12.** 顺序：使能 regulator（供电）→ 电源域上电（runtime PM get）→ clk_prepare_enable 总线时钟与功能时钟 → reset deassert → 访问寄存器。漏掉总线时钟（如 apb_pclk）时，对寄存器的访问会触发总线错误，常表现为系统直接挂死或 synchronous external abort。

**13.** enable/disable 必须能在原子上下文（中断里）调用，而许多时钟开启涉及 PLL 锁定等可睡眠操作。因此拆成可睡眠的 prepare 与原子的 enable 两级。`clk_prepare_enable` 是两者的顺序组合，供进程上下文一次调用。

**14.** overlay 中对基础树 label 的引用（&i2c1）编译期无法得到 phandle 值。`-@` 让基础树生成 `__symbols__` 节点（label→路径映射），overlay 编译时生成 `__fixups__` 节点（记录哪些位置引用了哪些外部符号）。应用时按 fixups 去 symbols 查真实 phandle 并回填，相当于动态链接的符号重定位。缺 `-@` 就没有符号表，apply 报 NOTFOUND。
