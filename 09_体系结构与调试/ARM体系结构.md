# ARM 体系结构（面向嵌入式 Linux，AArch64 为主）

> **本文定位**：承接 `08_UBoot与系统构建/uboot_bootloader.md`（启动链概览）与已有驱动/系统编程笔记。那些笔记讲了"怎么把系统跑起来"，本文补体系结构这一层的"底下发生了什么"：异常等级、启动信任链的处理器视角、寄存器与调用约定（看懂崩溃现场）、GIC 中断、MMU/页表、Cache 与 DMA 一致性、内存屏障、原子指令。以 AArch64（ARMv8-A）为主线，末尾专门做 Cortex-M 对照，帮助从 STM32 迁移的读者建立映射。这些是嵌入式 Linux 面试被追问到底层时的主战场，相应小节标注了"面试高频"。

---

## 一、Cortex-A / Cortex-M / Cortex-R 定位区别（面试高频）

ARM 用三条产品线覆盖不同场景，差异不是"性能高低"而是**架构 profile 不同**（A/R/M profile，指令集、异常模型、内存模型都不一样）：

| 维度 | Cortex-A（Application） | Cortex-R（Real-time） | Cortex-M（Microcontroller） |
|------|------------------------|----------------------|---------------------------|
| 典型芯片 | RK3588、i.MX8、骁龙 | R5F（TI 杂核）、硬盘/基带控制器 | STM32、GD32、nRF52 |
| 跑什么 | Linux/Android（富操作系统） | RTOS 或裸机，硬实时 | RTOS 或裸机 |
| 内存管理 | **MMU**（虚拟内存，必须有才能跑 Linux） | MPU（只保护不翻译） | MPU（可选） |
| 中断控制器 | GIC | GIC/VIC | **NVIC**（架构内建） |
| 中断延迟 | 不确定（cache/MMU/流水线深） | 低且确定（TCM、锁步核） | 极低且确定（12 周期级） |
| 特权模型 | EL0~EL3 异常等级 | 类似 A 但简化 | Thread/Handler 模式 + 特权/非特权 |
| 指令集 | AArch64 + AArch32 | A32/T32 | 仅 Thumb/Thumb-2 |
| 可靠性特性 | ECC 可选 | 锁步双核（lock-step）、ECC 强制场景 | — |

面试标准回答的骨架：**A 核有 MMU 所以能跑 Linux；M 核追求确定性低延迟和低功耗，NVIC 和内核状态自动保存做到极简中断模型；R 核介于两者之间，用 MPU + TCM（紧耦合内存，访问周期固定）+ 锁步核换取硬实时和功能安全**。追问"为什么 Linux 必须要 MMU"：进程隔离、写时复制 fork、mmap、按需分页全部建立在虚拟地址翻译上（uClinux 无 MMU 方案是阉割版，无独立地址空间）。

大小核（big.LITTLE / DynamIQ）也属于 A 系话题：同一 ISA 不同微架构（如 RK3588 的 4×A76 + 4×A55），调度器按负载迁移任务——ISA 相同是迁移可行的前提。

### 1.1 ARMv7 → ARMv8 变了什么（快速对齐术语）

从 STM32（ARMv7-M）或老 A 核（ARMv7-A，如 Cortex-A7）过来，先对齐这些术语变化：

| ARMv7-A | ARMv8-A (AArch64) | 说明 |
|---------|-------------------|------|
| 处理器模式（USR/SVC/IRQ/FIQ/ABT/UND） | 异常等级 EL0~EL3 | 模式大幅简化，IRQ/FIQ 不再是独立"模式" |
| r0~r15（r13=sp, r14=lr, r15=pc） | x0~x30 + sp（pc 不可直接读写） | 寄存器翻倍且 64 位 |
| CPSR | PSTATE（打散成 NZCV/DAIF 等独立字段） | 无整块 CPSR 寄存器 |
| 协处理器 CP15（mcr/mrc 访问） | 系统寄存器（msr/mrs 按名字访问） | `mrs x0, sctlr_el1` 可读性大增 |
| swp 指令（已废）/ ldrex/strex | ldxr/stxr → LSE 原子指令 | 见第九章 |
| 短描述符/长描述符页表 | 统一 64 位长描述符 4 级页表 | 见第六章 |

另一个常混淆的概念对：**ARMv8-A 是架构版本，Cortex-A55 是微架构（实现），AArch64/AArch32 是执行状态**。一颗 A53 可以在 AArch32 状态跑 32 位系统——"64 位 CPU 跑 32 位系统"就是执行状态的切换（只能在异常等级切换时改变执行状态，低 EL 的位宽不能高于高 EL）。

### 常见坑与排错表

| 现象/误区 | 原因 | 纠正 |
|-----------|------|------|
| 以为 R 核 = 性能介于 A 和 M 之间 | 把三条线理解成档次 | 三者是 profile 差异：A 重吞吐与虚拟内存、R 重确定性与功能安全、M 重低功耗低延迟 |
| 以为 A 核中断一定比 M 核快 | 主频高 ≠ 延迟低 | A 核 cache miss/MMU 走查/深流水线使延迟不确定，M 核 12 周期级确定延迟 |
| uClinux 能跑就说"M 核支持 Linux" | 忽略 no-MMU 的代价 | no-MMU 下无 fork（只有 vfork）、无内存保护、mmap 受限，与"标准 Linux"差别本质 |
| 32 位程序不能在 arm64 内核上跑 | 混淆执行状态与内核位宽 | 内核开 CONFIG_COMPAT 后 EL0 可跑 AArch32 程序（CPU 需支持 AArch32 EL0） |
| 大核小核当成不同指令集 | 混淆 ISA 与微架构 | 同一 DynamIQ 簇内 ISA 一致，任务才能被调度器自由迁移 |

---

## 二、AArch64 异常等级 EL0~EL3

### 2.1 四个等级各跑什么

ARMv8 用 Exception Level 替代了 ARMv7 的处理器模式（User/SVC/IRQ...）：

```text
EL3 │ Secure Monitor —— ATF 的 BL31（安全世界与普通世界的切换枢纽）
────┼──────────────────────────────────────────────
EL2 │ Hypervisor —— KVM/Xen（虚拟化；无虚拟化需求时内核也可跑在 EL2）
────┼──────────────────────────────────────────────
EL1 │ OS 内核 —— Linux kernel（我们写的驱动代码跑在这里）
────┼──────────────────────────────────────────────
EL0 │ 用户程序 —— app、你写的所有用户态代码
```

配合 TrustZone，每个 EL（EL3 除外）还分 Secure / Non-secure 两个世界：Secure EL1 跑 TEE OS（如 OP-TEE），指纹/密钥操作在安全世界完成，Linux（Non-secure EL1）只能通过 SMC 调用请求服务，物理上读不到安全内存。

### 2.2 异常等级切换规则（面试高频）

核心规则只有两条：

1. **升级只能靠异常**（svc/hvc/smc 指令或中断/缺页等），**降级只能靠 eret**。
2. 异常**永远不会降级处理**：EL0 的异常至少到 EL1 处理；ELx 的异常在 ELx 或更高处理。

```text
EL0 ──svc──▶ EL1     # 系统调用：用户态陷入内核（syscall 的本质）
EL1 ──hvc──▶ EL2     # 内核请求 hypervisor 服务
EL1 ──smc──▶ EL3     # 内核请求安全监控器（如 PSCI 开核/关机）
ELx ◀──eret── ELy    # 高等级返回低等级（内核返回用户态）
```

发生异常时硬件自动做三件事（以 EL0→EL1 为例）：

```text
1. PSTATE 快照存入 SPSR_EL1（含当时的 EL、中断屏蔽位）
2. 返回地址存入 ELR_EL1
3. PC 跳到 VBAR_EL1 指向的向量表对应条目，切到 EL1，用 SP_EL1
```

`eret` 则反向：从 SPSR_EL1 恢复 PSTATE、跳回 ELR_EL1。**系统调用 = svc 指令 + 这套硬件机制 + 内核向量表里的分发代码**，理解这一点，"用户态/内核态切换开销"这类问题就有了具体着落（保存恢复上下文 + 流水线/TLB 影响，而非玄学）。

一个实际可见的对应：`cat /proc/cpuinfo` 之外，内核启动日志里的 `CPU: All CPU(s) started at EL2` 就说明 U-Boot 把控制权在 EL2 交给了内核（内核随后自己降到 EL1 运行主体代码，EL2 留给 KVM）。

### 2.3 亲手验证：读当前 EL 与关键系统寄存器

裸机/U-Boot/内核早期代码里经常需要判断自己在哪个 EL（例如内核 head.S 的 `init_kernel_el`）：

```asm
/* 读 CurrentEL：bit[3:2] 存放当前等级 */
	mrs   x0, CurrentEL       // x0 = 0x4 表示 EL1，0x8 表示 EL2，0xC 表示 EL3
	lsr   x0, x0, #2          // 右移得到 1/2/3
	cmp   x0, #2
	b.eq  in_el2              // 在 EL2：配置 HCR_EL2 后 eret 降到 EL1

/* "降级"的标准写法 —— 没有"降级指令"，只有伪造一次异常返回： */
in_el2:
	mov   x0, #(1 << 31)      // HCR_EL2.RW=1：EL1 使用 AArch64
	msr   hcr_el2, x0
	mov   x0, #0x3c5          // SPSR：EL1h（用 SP_EL1），DAIF 全屏蔽
	msr   spsr_el2, x0
	adr   x0, el1_entry
	msr   elr_el2, x0         // "返回地址" = 想去的 EL1 入口
	eret                      // 假装从异常返回 → 落到 EL1 的 el1_entry
```

这段代码揭示一个重要事实：**eret 是唯一的降级手段，"降到 EL1"= 手工填好 SPSR/ELR 再 eret**——U-Boot 跳内核、BL31 跳 U-Boot、内核回用户态，全是同一招。

每个 EL 有自己的一套关键系统寄存器（后缀区分）：

| 寄存器 | 作用 | 记忆 |
|--------|------|------|
| `SCTLR_ELx` | 系统控制：MMU 开关(M 位)、cache 开关(C/I 位)、对齐检查 | System ConTroL |
| `VBAR_ELx` | 向量表基址 | Vector Base |
| `TTBR0/1_EL1` | 页表基址（用户/内核两张） | Translation Table Base |
| `MAIR_EL1` | 内存属性表（Normal/Device 定义处） | Memory Attribute |
| `ESR_ELx` | 异常原因（EC+ISS） | Exception Syndrome |
| `FAR_ELx` | 出错虚拟地址 | Fault Address |
| `ELR_ELx` / `SPSR_ELx` | 异常返回地址 / 返回状态 | — |

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 裸机代码 msr 某 _EL2 寄存器触发异常 | 当前在 EL1，无权访问 EL2 寄存器 | 先 mrs CurrentEL 判级再操作 |
| eret 之后跑飞 | SPSR 的 M[3:0] 位填错（目标 EL/SP 选择不对）或 ELR 未设 | 对照 SPSR 编码表：EL1h=0x5、EL0t=0x0 |
| 内核起来后 KVM 不可用 | U-Boot 在 EL1 交出控制权，EL2 已错过 | 检查 bootloader 链，确保内核从 EL2 进入 |
| 用户程序想 mrs 读系统寄存器段错误 | 多数系统寄存器 EL0 无权访问 | 用内核暴露的接口（如 /proc、perf、cntvct 等 EL0 可读的少数例外） |
| svc 后内核没反应 | VBAR_EL1 未指向有效向量表（裸机场景） | 先建向量表再开中断/发 svc |

---

## 三、完整启动信任链：BootROM → ATF → U-Boot → kernel

### 3.1 ATF 与 BL 命名

ARM Trusted Firmware（ATF，现名 TF-A）定义了标准启动阶段命名（面试常直接问 BL31 是什么）：

| 阶段 | 全称 | 运行位置/EL | 职责 |
|------|------|-------------|------|
| BL1 | 一级引导 | ROM 或 SRAM，EL3 | 通常就是 BootROM 本身（或其直接加载的小引导） |
| BL2 | 二级引导 | SRAM，EL3→EL1 | 初始化 DDR，加载 BL31/BL32/BL33（很多平台由 U-Boot SPL 兼任） |
| BL31 | EL3 运行时固件 | DDR/SRAM，**EL3 常驻** | Secure Monitor：PSCI（CPU 开关核、休眠、复位）、世界切换 |
| BL32 | 安全 OS（可选） | Secure EL1 | OP-TEE 等 TEE 系统 |
| BL33 | 普通世界引导 | EL2/EL1 | 就是 U-Boot proper |

### 3.2 每一步做什么（以典型 ARM64 SoC 为例）

```text
┌──────────┐ EL3  芯片掩膜固化。读 boot pin/eFuse 选介质；
│ BootROM  │      （安全启动时）用 eFuse 公钥哈希验证下一级签名；
└────┬─────┘      加载 BL2/SPL 到片内 SRAM
     ▼
┌──────────┐ EL3  初始化时钟/DDR（★ 此后才有大内存可用）；
│ SPL(BL2) │      依次加载 BL31、（可选 BL32）、BL33 到 DDR 并验签
└────┬─────┘
     ▼
┌──────────┐ EL3  建立 EL3 运行环境和世界切换框架；注册 PSCI 服务；
│   BL31   │      初始化 GIC 安全侧配置；然后 eret 降级跳入 BL33
└────┬─────┘      ★ 它不退出——常驻内存，内核之后仍通过 smc 调它
     ▼
┌──────────┐ EL2  完整驱动栈；从存储加载 kernel+dtb（可验签 FIT）；
│U-Boot    │      fixup 设备树（内存节点/bootargs/MAC）；
│  (BL33)  │      booti 跳转内核入口
└────┬─────┘
     ▼
┌──────────┐ EL2→EL1  解析 dtb；自建页表开 MMU；起 SMP 各核
│  kernel  │      （每个副核的唤醒都是内核向 BL31 发 PSCI smc 完成的！）
└──────────┘
```

三个容易被追问的点：

1. **BL31 为什么常驻**：CPU 热插拔（`echo 0 > /sys/devices/system/cpu/cpu3/online`）、系统 suspend、reboot 全都是内核发 `smc` 请求 PSCI 服务，由 EL3 的 BL31 直接操作电源控制寄存器。所以它不是"引导完就没了"，而是运行期固件。
2. **安全性视角**：每级验证下一级（详见 U-Boot 进阶篇的 verified boot 章节），EL 逐级下降——权限最高的代码最早运行、最小且最难被替换。
3. **内核入口状态契约**：Linux arm64 boot protocol 要求进入内核时 MMU 关闭、D-cache 关闭（或对内核镜像范围 clean）、x0 = dtb 物理地址、EL2 或 EL1。U-Boot 的 booti 负责满足这份契约——"Starting kernel ... 后没输出"排查清单的理论依据就在这（earlycon 看内核早期、检查 dtb 地址是否被踩等）。

### 3.3 PSCI：内核与 BL31 的日常对话

PSCI（Power State Coordination Interface）是启动链留给运行期的最重要接口。设备树里声明：

```dts
psci {
	compatible = "arm,psci-1.0";
	method = "smc";              /* 用 smc 指令陷入 EL3（无 EL3 的虚机用 hvc） */
};

cpus {
	cpu@0 {
		compatible = "arm,cortex-a55";
		enable-method = "psci";  /* ★ 副核唤醒方式 = 请 BL31 帮忙 */
		reg = <0x0 0x0>;
	};
	/* ... cpu@100 等其余核同理 ... */
};
```

内核起副核的实际动作（`smp_boot_secondary` 路径）本质上就是一次函数调用约定明确的 smc：

```c
/* 语义等价示意：唤醒 mpidr 为 target 的核，从 entry 物理地址开始执行 */
/* x0 = 0xC4000003 (CPU_ON 的功能号)
   x1 = 目标核 MPIDR
   x2 = 入口物理地址（secondary_entry）
   x3 = 传给新核的上下文参数
   smc #0     → 陷入 EL3，BL31 写电源控制器寄存器把核拉起来 */
```

`reboot`、`echo mem > /sys/power/state`、`echo 0 > .../cpu3/online` 走的都是同族接口（SYSTEM_RESET / CPU_SUSPEND / CPU_OFF）。**面试延伸**：老平台（无 ATF 时代）用 spin-table——U-Boot 把副核圈在一段轮询代码里等内核往约定地址写入口——对比之下 PSCI 把电源管理细节全部封装进 EL3 固件，内核得以平台无关。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| Starting kernel ... 后无输出 | 违反 boot 契约：dtb 被内核解压区覆盖 / console 没配 / 内核格式错 | 拉开 kernel/fdt/initrd 加载地址间距；加 earlycon；核对 Image 与 booti 匹配 |
| 只有 CPU0 起来，其余核 offline | dts 的 enable-method 与固件不符，或 BL31 没部署 | 确认烧写包里含 ATF；dts 用 psci；看内核日志 psci 探测行 |
| reboot 命令卡死不复位 | PSCI SYSTEM_RESET 未实现/BL31 版本问题 | 换平台厂商配套 ATF；临时用看门狗复位 |
| suspend 后无法唤醒 | BL31 电源序列与硬件不匹配（PMIC 配置） | 用厂商验证过的 ATF+PMIC 组合，别混搭版本 |
| 虚机里 psci method 写 smc 起不来副核 | 虚机无 EL3，应走 hvc 到 hypervisor | KVM 客户机 method = "hvc" |

---

## 四、寄存器与调用约定（看懂崩溃现场必备）

### 4.1 通用寄存器与 AAPCS64

AArch64 有 31 个 64 位通用寄存器 x0~x30（w0~w30 是其低 32 位视图），加 sp、pc（不可直接访问）：

| 寄存器 | AAPCS64 角色 | 谁负责保存 |
|--------|-------------|-----------|
| x0~x7 | **参数 1~8 + 返回值（x0，x1 可作第二返回值）** | 调用者（caller-saved） |
| x8 | 间接结果寄存器；**Linux 系统调用号**放这里 | 调用者 |
| x9~x15 | 临时寄存器 | 调用者 |
| x16/x17 | IP0/IP1，链接器 veneer 用（PLT 跳板会踩它） | 调用者 |
| x18 | 平台寄存器（内核用作 shadow call stack 等） | 平台约定 |
| x19~x28 | **被调用者保存**（函数用了就必须恢复） | 被调用者（callee-saved） |
| x29 | **FP 帧指针** | 被调用者 |
| x30 | **LR 链接寄存器**（bl 指令把返回地址放这里） | 被调用者 |
| sp | 栈指针，**必须 16 字节对齐**（硬件检查，可 trap） | — |

第 9 个及以后的参数走栈。超过 16 字节的结构体按指针传（x8 指向调用者预留的返回空间）。

### 4.2 函数调用与栈帧长什么样

```c
/* demo.c —— aarch64-linux-gnu-gcc -O0 -S demo.c 可亲自验证 */
long add3(long a, long b, long c) { return a + b + c; }
long caller(void) { return add3(1, 2, 3); }
```

典型生成的汇编（关键部分，中文注释）：

```asm
caller:
	stp  x29, x30, [sp, #-16]!   // 序言：FP 和 LR 一起压栈（stp=成对存储）
	mov  x29, sp                 // 建立新栈帧：FP 指向本帧底部
	mov  x0, #1                  // 参数1 → x0
	mov  x1, #2                  // 参数2 → x1
	mov  x2, #3                  // 参数3 → x2
	bl   add3                    // 调用：返回地址自动进 x30(LR)
	                             // 返回值已在 x0
	ldp  x29, x30, [sp], #16     // 尾声：恢复 FP/LR
	ret                          // ret = 跳到 x30
```

**栈回溯（backtrace）的原理**就藏在序言里：每个栈帧开头都是 `[旧FP, 返回LR]` 一对，且 x29 指向它——沿着 FP 链一路走就能还原调用栈。这就是内核 oops 能打印 Call trace 的机制（CONFIG_FRAME_POINTER 或 ORC/SFrame 元数据）。

### 4.3 实战：读懂内核 oops 崩溃现场（面试高频）

```text
Unable to handle kernel NULL pointer dereference at virtual address 0000000000000008
...
pc : mydrv_read+0x24/0x88 [mydrv]     ← 崩溃指令位置：函数+偏移/函数总长
lr : vfs_read+0xc8/0x1f0              ← 谁调的它（最近一次 bl 的下一条）
sp : ffff80000b3cbd30
x0 : 0000000000000000  x1 : ffff000002d45800   ← 崩溃瞬间的参数/中间值
...
Call trace:
 mydrv_read+0x24/0x88 [mydrv]
 vfs_read+0xc8/0x1f0
 ksys_read+0x68/0xf0
 el0_svc_common+0x44/0xf0             ← 一路来自 EL0 的 svc（read 系统调用）
```

分析套路：

1. **pc 定位崩溃点**：`aarch64-linux-gnu-objdump -dS mydrv.ko` 或 `./scripts/faddr2line mydrv.ko mydrv_read+0x24` 直接对到源码行。
2. **x0 = 0 且访问地址 0x8**：典型的"对 NULL 指针取成员"（偏移 8 的成员），结合 AAPCS64——x0 是第一个参数，多半是传进来的对象指针为空。
3. **lr 交叉验证调用路径**是否符合预期。

没有调用约定知识，这屏字就是乱码；有了它，寄存器现场是最诚实的证词。

### 4.4 系统调用在寄存器层的样子

```asm
/* 用户态发起 read(fd, buf, 16) 的真实指令序列（glibc 内部） */
mov  x0, #3          // fd        —— 参数照常走 x0~x5
mov  x1, x19         // buf
mov  x2, #16         // count
mov  x8, #63         // ★ 系统调用号 __NR_read=63 放 x8
svc  #0              // 陷入 EL1，内核向量表 el0_sync 入口接管
                     // 返回后 x0 = 读到的字节数或 -errno
```

注意与 x86 的差异点（移植/排查常踩）：ARM64 系统调用号在 **x8** 而不是 x0；出错时 x0 直接是 `-errno`（glibc 负责转成 errno 变量 + 返回 -1）；strace 看到的就是这层原始值。

### 4.5 两个细节：叶子函数与栈对齐

**叶子函数不建栈帧**：不再调用别人的函数（叶子）如果寄存器够用，编译器会省掉 stp x29/x30——所以叶子函数崩溃时 backtrace 有时会"跳过"一层（LR 还在寄存器里没进栈）。看崩溃栈时若调用链看起来"少一环"，这是首要嫌疑。

**16 字节栈对齐是硬件强制**：AAPCS64 规定公共接口处 sp 必须 16 字节对齐，且 SCTLR_EL1.SA 使能时硬件直接对不对齐的 sp 访存抛异常。手写汇编时 `sub sp, sp, #8` 再访存就会炸——永远按 16 的倍数动 sp。

### 4.6 用户态崩溃同样适用：core dump 快速剖析

调用约定知识对用户态段错误同样是主武器：

```bash
# 交叉环境下分析 ARM64 core 文件
ulimit -c unlimited                       # 目标机开核心转储
aarch64-linux-gnu-gdb ./myapp core
(gdb) bt                                  # 栈回溯（沿 x29 链）
(gdb) info registers x0 x1 x29 x30 sp pc  # 崩溃现场寄存器
(gdb) disassemble $pc-16, $pc+8           # 出事指令前后
(gdb) x/8gx $sp                           # 看栈上内容（返回地址/保存的 FP）
```

判读套路与内核 oops 完全一致：pc 定位指令 → 结合 x0~x7 猜参数 → x29 链走栈帧 → LR 验证调用者。**栈溢出（爆栈/越界写）会破坏栈上保存的 [x29, x30] 对**，表现为 bt 输出乱码地址或循环——这是"backtrace 不可信"的典型原因。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| backtrace 少了一层调用 | 叶子函数未压栈 LR | 结合 pc/lr 寄存器手工补全调用链 |
| bt 全是问号或循环地址 | 栈被越界写破坏，FP 链断裂 | 改查栈溢出：加 -fstack-protector、看崩溃前的大数组/递归 |
| 手写汇编偶发 sp 对齐异常 | sp 移动量不是 16 的倍数 | 所有 sub/add sp 用 16 对齐值 |
| 内联汇编后周边变量值错乱 | clobber 列表没声明用过的 caller-saved 寄存器 | asm 语句补全 clobber（"x9","x10"...） |
| 系统调用返回 -1 但 x0 是 -13 | 混淆内核层 -errno 与 glibc 层 errno | 内核接口层返回 -EACCES(-13)，glibc 转 errno=13 |
| 结构体传参性能差 | >16 字节结构体按引用+拷贝传递 | 大结构改传指针；热点路径避免值传结构体 |

---

## 五、异常向量表与中断处理（GIC）

### 5.1 AArch64 向量表

VBAR_EL1 指向一张 2KB 对齐的向量表：**16 个条目，每个条目 128 字节**（不是一个跳转地址，而是直接放 32 条指令的空间——省一次跳转）：

```text
按"异常来自哪、当时用哪个 SP"分 4 组，每组 4 类：
             Sync（同步）   IRQ      FIQ      SError
当前EL,SP_EL0   0x000      0x080    0x100    0x180
当前EL,SP_ELx   0x200      0x280    0x300    0x380   ← 内核态发生的中断走这
低EL,AArch64    0x400      0x480    0x500    0x580   ← 用户态 svc/缺页/中断走这
低EL,AArch32    0x600      0x680    0x700    0x780
```

- **Sync**（同步异常）：svc、缺页、未定义指令、对齐错误——与当前指令强相关，可精确定位。
- **IRQ/FIQ**：异步中断。Linux 主用 IRQ；FIQ 在安全世界（EL3/TEE）使用。
- **SError**：异步系统错误（如写入 Device 内存的总线错误延迟报告），最难查——现场可能远离肇事指令。

同步异常进来后靠 **ESR_EL1**（异常综合征寄存器：异常类别 EC + 具体原因 ISS）和 **FAR_EL1**（出错的虚拟地址）分发——内核缺页处理拿到的地址就来自 FAR_EL1。

### 5.2 GIC：分发器与 CPU 接口

A 核平台的中断控制器是 GIC（Generic Interrupt Controller，主流 GICv2/v3）。两大组件：

```text
外设中断线 ──▶ ┌─────────────┐      ┌──────────────┐
外设中断线 ──▶ │ Distributor │ ───▶ │ CPU Interface│──▶ 核0 的 IRQ 线
外设中断线 ──▶ │  （分发器）  │ ───▶ │ CPU Interface│──▶ 核1 的 IRQ 线
               └─────────────┘      └──────────────┘
分发器：全局唯一。使能/优先级/目标核路由，决定"这个中断给哪个核"
CPU 接口：每核一份。优先级掩码、中断确认(ACK)与结束(EOI)
（GICv3 新增 Redistributor：每核一份，管理该核的 PPI/SGI）
```

三类中断号（面试高频）：

| 类型 | 中断号 | 含义 | 例子 |
|------|--------|------|------|
| SGI | 0~15 | Software Generated，核间中断（IPI） | 调度 IPI、TLB shootdown |
| PPI | 16~31 | Private Peripheral，每核私有 | 每核的 arch timer、本地 PMU |
| SPI | 32~1019 | Shared Peripheral，共享外设中断 | UART、MMC、网卡 |

这解释了设备树中断属性的第一个 cell：`interrupts = <GIC_SPI 12 IRQ_TYPE_LEVEL_HIGH>` 里的 GIC_SPI/GIC_PPI 就在声明类型，**硬件号 12 是 SPI 空间内编号，实际 GIC 中断号 = 32+12=44**——这就是"设备树中断号和 /proc/interrupts 对不上"的谜底之一（内核还会再映射成虚拟 irq 号）。

### 5.3 一次中断的完整旅程

```text
1. 外设拉中断线 → Distributor 判定优先级/路由 → 目标核 CPU Interface 置 IRQ
2. 核在指令边界响应：硬件存 SPSR_EL1/ELR_EL1，跳 VBAR_EL1+0x280
3. 内核入口汇编：保存 x0~x30 现场（pt_regs）
4. 读 GIC 的 IAR 寄存器 → 获得中断号并"确认"（中断进入 active 态）
5. 按 irq_domain 映射找到 handler → 执行驱动注册的中断处理函数（上半部）
6. 写 EOI 寄存器 → 通知 GIC 该中断处理完毕（active 态解除）
7. 恢复现场，eret 回被打断的代码（或先走一趟调度/软中断）
```

驱动侧要点回扣：上半部要快（此期间同号中断被压住）、耗时活交给下半部（threaded irq/workqueue）——为什么？看第 6 步，EOI 之前这条中断线等于被独占。

### 5.4 驱动侧：把体系结构知识落到 request_irq

```c
/* 典型 threaded irq：上半部只确认硬件，重活在内核线程里干 */
static irqreturn_t mydev_hardirq(int irq, void *data)
{
	struct mydev *dev = data;
	u32 stat = readl(dev->base + REG_IRQ_STATUS);

	if (!(stat & MYDEV_IRQ_MASK))
		return IRQ_NONE;                 /* 共享中断线：不是我的，速退 */

	writel(stat, dev->base + REG_IRQ_CLEAR); /* ★ 先清源！电平触发不清源
	                                            EOI 后 GIC 会立刻再报 → 中断风暴 */
	return IRQ_WAKE_THREAD;              /* 唤醒下半部线程 */
}

static irqreturn_t mydev_thread(int irq, void *data)
{
	struct mydev *dev = data;
	/* 这里是普通内核线程上下文：可以睡眠、可以 mutex、可以 I2C 读寄存器 */
	mydev_process_data(dev);
	return IRQ_HANDLED;
}

/* probe 中注册：中断号从设备树来（platform_get_irq 内部完成 GIC 号→virq 映射） */
	irq = platform_get_irq(pdev, 0);
	if (irq < 0)
		return irq;
	ret = devm_request_threaded_irq(&pdev->dev, irq,
					mydev_hardirq, mydev_thread,
					IRQF_ONESHOT,    /* 线程跑完前保持屏蔽该中断 */
					dev_name(&pdev->dev), dev);
```

`IRQF_ONESHOT` 的体系结构解释：对电平中断，上半部返回后若立即 EOI 而线程还没把外设状态处理干净，中断线仍为高，GIC 会马上再次触发。ONESHOT 让内核把该中断保持 mask 直到线程完成，避免风暴——这不是 API 细节，是 GIC 电平触发语义的必然要求。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 电平中断注册后 CPU 占用 100% | handler 未清中断源就返回 | 上半部先写外设的中断清除寄存器 |
| request_threaded_irq 返回 -EINVAL | 电平触发+线程化但没给 IRQF_ONESHOT | 加 IRQF_ONESHOT |
| 中断从来不来 | 触发类型与硬件不符（沿/电平、极性） | dts 的 IRQ_TYPE_* 对照原理图；`/proc/interrupts` 看计数 |
| 共享中断线上别的设备变慢 | 自己的 handler 对非本设备事件也返回 IRQ_HANDLED | 不是本设备触发要返回 IRQ_NONE |
| SMP 下中断总打在 CPU0 | GIC 默认路由 + 没设 affinity | `echo 2 > /proc/irq/N/smp_affinity` 或 irqbalance |
| 在 handler 里调用了 msleep 死锁/告警 | 上半部是原子上下文不可睡眠 | 睡眠类操作全部挪到线程化下半部 |

---

## 六、MMU 与页表

### 6.1 地址翻译总览

AArch64 Linux 常用配置：4KB granule、48 位虚拟地址、4 级页表：

```text
虚拟地址（48 位）切片：
 63          48 47    39 38    30 29    21 20    12 11         0
┌──────────────┬────────┬────────┬────────┬────────┬────────────┐
│ 全1或全0(选表)│ L0 索引 │ L1 索引 │ L2 索引 │ L3 索引 │ 页内偏移    │
│              │ 9 bit  │ 9 bit  │ 9 bit  │ 9 bit  │ 12 bit(4KB)│
└──────────────┴────────┴────────┴────────┴────────┴────────────┘
高 16 位全 1 → 内核地址，用 TTBR1_EL1 指的页表
高 16 位全 0 → 用户地址，用 TTBR0_EL1 指的页表   ★ 两张表分治，切进程只换 TTBR0
```

### 6.2 一次页表走查（walk）

以内核访问虚拟地址 `0xffff_8000_1234_5678` 为例：

```text
1. 高位全 1 → 取 TTBR1_EL1 = L0 表物理基址
2. L0 表[VA(47:39)] → 读出 L1 表物理地址        （每级表 512 项×8B=4KB）
3. L1 表[VA(38:30)] → L2 表地址（或直接 1GB 块映射，走查提前结束）
4. L2 表[VA(29:21)] → L3 表地址（或 2MB 块映射——内核线性区常用，省一级）
5. L3 表[VA(20:12)] → 页描述符：物理页帧号 + 属性位
6. 物理地址 = 页帧号<<12 | VA(11:0)
```

每个描述符的低位/高位是属性：AF（访问标志）、AP（读写权限）、UXN/PXN（用户/特权不可执行）、AttrIndx（指向 MAIR_EL1 中的内存类型，见下节）。**缺页异常的本质**：走查中遇到无效描述符或权限不符 → 同步异常 → ESR_EL1 记录原因、FAR_EL1 记录地址 → 内核 `do_page_fault` 决定是补页（合法的按需分页/COW）还是发 SIGSEGV。

走查由硬件完成但代价是最多 4 次额外内存访问，所以有 **TLB** 缓存翻译结果；进程切换不必清空 TLB——每条 TLB 项带 **ASID**（地址空间 ID，写 TTBR0 时一起换），这是"为什么 ARM 切进程比无 ASID 架构便宜"的答案。

页描述符（L3 页表项）的关键位分布，读内核 `PTE_*` 宏时对照：

```text
63      55 54 53  52  51    48 47              12 11 10 9 8 7 6 5 4  2 1 0
┌─────────┬───┬───┬───┬────────┬──────────────────┬──┬──┬────┬──┬──────┬─┬─┐
│ 软件保留 │UXN│PXN│... │  保留   │  物理页帧号 PFN   │nG│AF│ SH │AP│AttrIdx│1│1│
└─────────┴───┴───┴───┴────────┴──────────────────┴──┴──┴────┴──┴──────┴─┴─┘
UXN/PXN：用户/特权态不可执行（W^X 安全策略的硬件基础）
AF：访问标志——首次访问置位，内核借此实现页面老化统计（LRU 依据）
SH：共享域（内核页统一 inner shareable，多核一致性范围）
AP：AP[2]=只读，AP[1]=EL0 可访问 —— "用户态读内核地址必炸"就在这一位
nG：非全局——用户页带 ASID，内核页全局（切进程免刷）
```

亲手观察翻译结果：用 `/proc/self/pagemap` 可以查任意虚拟页对应的物理页帧：

```c
/* vaddr2paddr.c —— 演示虚拟→物理翻译的用户态观察窗口（需 root） */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>

int main(void)
{
	long psize = sysconf(_SC_PAGESIZE);
	char *buf = malloc(psize);
	buf[0] = 'A';                        /* 先写一下，确保物理页已分配（按需分页！） */

	uint64_t vpn = (uint64_t)buf / psize;      /* 虚拟页号 */
	int fd = open("/proc/self/pagemap", O_RDONLY);
	uint64_t entry;
	/* pagemap 每个虚拟页对应 8 字节记录 */
	pread(fd, &entry, 8, vpn * 8);

	if (entry & (1ULL << 63))            /* bit63 = present */
		printf("VA %p → PA 0x%llx\n", buf,
		       (unsigned long long)((entry & ((1ULL<<55)-1)) * psize
		       + (uint64_t)buf % psize));
	else
		printf("页未驻留（未分配或已换出）\n");
	close(fd);
	return 0;
}
```

把 `buf[0]='A'` 注释掉再跑，会看到"页未驻留"——malloc 只给了虚拟区间，第一次写触发缺页异常才真正分配物理页。**按需分页从概念变成可观测的事实**，这一实验值得亲手做一次。

### 6.4 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| malloc 大块内存 free 后 RSS 不降 | 虚拟区间释放策略（brk/箭簇缓存），页仍驻留 | 理解 VSZ/RSS 区别；大块用 mmap（free 即 munmap） |
| mmap 的文件页第一次访问特别慢 | 缺页异常 + 磁盘 IO（按需分页） | 顺序预读 madvise(WILLNEED)/mlock 锁常驻 |
| 用户态拿到的指针传给 DMA 不能用 | 虚拟地址连续 ≠ 物理连续 | 用 dma_alloc_* 或 scatter-gather；用户缓冲需 pin+映射 |
| fork 后父子进程写同一变量互不影响却都很快 | COW：页表只读共享，写时缺页复制 | 正是设计行为；理解它才能解释 fork 大进程不慢 |
| 内核 oops: unable to handle paging request | 访问了未映射内核地址（悬垂指针/越界） | 与 NULL deref 同法：pc/FAR 定位 + KASAN 复现 |
| hugepage 开启后 TLB miss 骤降 | 2MB 块映射一项顶 512 项 | 数据库/大内存场景开 THP 或 hugetlbfs 是正收益 |

### 6.3 内存属性：Normal vs Device（面试高频）

页表属性里的 AttrIndx 指向 MAIR_EL1 中预设的内存类型，最重要的两类：

| 属性 | 允许的优化 | 用途 |
|------|-----------|------|
| Normal（可 cache） | 缓存、预取、乱序、合并、投机访问 | DDR（代码、数据） |
| Device（nGnRE 等） | **全部禁止**：不缓存、不预取、不合并、不乱序、不投机 | 外设寄存器 |

**为什么外设必须映射为 Device 内存**——因为寄存器访问有副作用，Normal 内存的每一项优化都会破坏语义：

- **缓存**：写 cache 不下总线，外设根本收不到；读 cache 返回旧状态。
- **合并**：连写 FIFO 寄存器 4 次会被合并成 1 次，丢 3 个字节。
- **乱序**：先写"启动位"后写"配置"，顺序反了外设按错配置启动。
- **投机预取**：CPU 猜测性地读了"读清零"的中断状态寄存器，中断标志被无辜清掉。

`ioremap()` 做的事就是建立 Device 属性的页表映射——这就是"为什么驱动不能直接解引用物理地址、必须 ioremap + readl/writel"的体系结构级答案（readl/writel 还内嵌了必要的屏障）。

---

## 七、Cache 层次与一致性

### 7.1 层次与索引方式

```text
典型 A 核：每核私有 L1 I/D（32~64KB）→ 每簇共享 L2 → 全芯片共享 L3(可选) → DDR
查找单位是 cache line（ARM64 一般 64 字节）
```

**VIPT / PIPT**（面试常考概念题）：cache 用地址的一部分做索引（选组）、另一部分做标签（比对命中）。索引和标签各用虚拟地址还是物理地址，产生组合：

| 类型 | 索引 | 标签 | 特点 |
|------|------|------|------|
| PIPT | 物理 | 物理 | 无别名问题，但必须等 TLB 翻译完成；ARM64 D-cache 行为上等效 PIPT |
| VIPT | 虚拟 | 物理 | 索引与 TLB 翻译并行（快）；若索引位超出页内偏移会有**别名问题** |
| VIVT | 虚拟 | 虚拟 | 老架构，切进程要清 cache，已淘汰 |

VIPT 别名问题一句话：两个虚拟地址映射同一物理页时，若用于索引的位不同，同一份数据会占两条 cache line，互相看不见对方的修改。硬件约束"索引位 ≤ 页内偏移 12 位"（即每路 ≤4KB）时 VIPT 退化为无别名，等效 PIPT——这就是 L1 常为 "32KB 8 路" 的原因之一（32K/8=4K）。

### 7.2 多核一致性与 DMA 一致性是两回事

- **核间一致性**：由硬件 MESI 类协议（ARM 的 SCU/CHI 互连）自动维护，软件通常无感。
- **DMA 一致性**：DMA 控制器直接读写 DDR，**不经过 CPU cache**——这才是驱动工程师要亲手处理的。

DMA 两个经典事故：

```text
事故1（发送方向）：CPU 把要发的数据写进缓冲区 → 数据还躺在 cache 没落 DDR
                 → DMA 从 DDR 搬走旧数据 → 网卡发出去一包垃圾
事故2（接收方向）：DMA 把新数据写进 DDR → CPU 读时命中 cache 里的旧行
                 → 驱动看到旧数据（更阴险：cache 脏行回写还会反过来覆盖 DMA 新数据）
```

### 7.3 三种解法（面试高频）

**解法一：硬件一致性（cache coherent interconnect）**。DMA 主设备挂在 ACE/CHI 一致性端口（如 ARM CCI），它的访问会窥探 CPU cache。设备树里 `dma-coherent;` 属性声明此事，内核据此跳过软件维护。最省心，但取决于 SoC 设计。

**解法二：一致性映射 `dma_alloc_coherent`**。给这段缓冲区建立**不带 cache 的映射**，CPU 写直达 DDR：

```c
#include <linux/dma-mapping.h>

/* 分配一段 CPU 与设备都可见、无需手工同步的缓冲区
   适合：描述符环、寄存器风格的共享控制块（小、频繁、双向随机访问） */
dma_addr_t dma_handle;             /* 设备视角的总线地址 */
void *cpu_va;                      /* CPU 视角的虚拟地址（uncached 映射） */

cpu_va = dma_alloc_coherent(dev, 4096, &dma_handle, GFP_KERNEL);
if (!cpu_va)
	return -ENOMEM;
/* CPU 直接读写 cpu_va，设备直接用 dma_handle，无需任何 sync */
desc_ring_init(cpu_va);
writel(lower_32_bits(dma_handle), base + RING_BASE_LO); /* 告诉设备环地址 */
...
dma_free_coherent(dev, 4096, cpu_va, dma_handle);
```

代价：CPU 访问它绕过 cache，逐字节操作大块数据非常慢——所以只用于控制结构，不用于大数据搬运。

**解法三：流式映射（显式刷 cache）`dma_map_single`**。数据仍走 cache，在 DMA 前后手工同步——本质就是按方向做 clean（回写）或 invalidate（作废）：

```c
/* 发送：CPU 填好 buf 后 map（TO_DEVICE = clean cache，把脏行刷进 DDR） */
dma_addr_t h = dma_map_single(dev, buf, len, DMA_TO_DEVICE);
if (dma_mapping_error(dev, h))
	return -EIO;
start_dma_tx(h, len);              /* 触发外设 DMA */
/* DMA 完成中断后： */
dma_unmap_single(dev, h, len, DMA_TO_DEVICE);

/* 接收：map(FROM_DEVICE = invalidate，作废 cache 旧行) → DMA 写 DDR
   → unmap（再次 invalidate 兜底）→ CPU 读到的必然是 DDR 新数据 */
dma_addr_t h = dma_map_single(dev, buf, len, DMA_FROM_DEVICE);
start_dma_rx(h, len);
/* 完成中断后： */
dma_unmap_single(dev, h, len, DMA_FROM_DEVICE);
process(buf);

/* 铁律：map 与 unmap 之间 CPU 不许碰 buf；
   若必须碰，用 dma_sync_single_for_cpu / for_device 显式交接所有权 */
```

选型口诀：**描述符/控制块用 coherent；大块单向数据用 streaming；SoC 有硬件一致性就都不用愁（框架自动退化为空操作）**。

### 7.4 cache 维护指令与可观测实验

streaming DMA 的 map/unmap 底层就是这些指令（`arch/arm64/mm/cache.S`），裸机/U-Boot 开发也会直接用到：

```asm
dc  cvac,  x0     // Clean by VA to PoC：把该地址所在行的脏数据写回到"一致性点"
dc  ivac,  x0     // Invalidate by VA：作废该行（下次读必到下游取新值）
dc  civac, x0     // Clean+Invalidate：先写回再作废（最保险也最常用）
ic  iallu         // 作废全部 I-cache
// PoC（Point of Coherency）= 所有观察者（含 DMA）都能看到一致数据的层级，通常即 DDR
```

对应关系一目了然：`dma_map_single(TO_DEVICE)` ≈ 对缓冲区逐行 `dc cvac`；`FROM_DEVICE` ≈ 逐行 `dc ivac`。U-Boot 里 `flush_dcache_range()/invalidate_dcache_range()` 也是同一组指令的封装——**bootloader 加载内核后跳转前必须 flush**，否则内核镜像可能有一部分还在 cache 里，而内核入口是关 MMU/cache 取指的，直接从 DDR 读到半旧镜像。

用户态观测 cache 参数与效应：

```c
/* cacheline_probe.c —— 步长实验观察 cache line 大小（跑在目标板上） */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define N (64 * 1024 * 1024)

int main(void)
{
	char *a = malloc(N);
	struct timespec t0, t1;

	for (int stride = 16; stride <= 256; stride *= 2) {
		clock_gettime(CLOCK_MONOTONIC, &t0);
		for (int i = 0; i < N; i += stride)
			a[i]++;                      /* 每 stride 字节碰一次 */
		clock_gettime(CLOCK_MONOTONIC, &t1);
		long us = (t1.tv_sec - t0.tv_sec) * 1000000 +
			  (t1.tv_nsec - t0.tv_nsec) / 1000;
		/* 访问次数减半但耗时几乎不变 → 还在同一 cache line 内
		   跨过 64 后耗时开始随 stride 减半 → line 大小=64 暴露 */
		printf("stride=%3d  耗时 %ld us\n", stride, us);
	}
	return 0;
}
```

```bash
# 更直接的方式：
getconf LEVEL1_DCACHE_LINESIZE          # 一般输出 64
lscpu | grep -i cache                   # 各级容量
```

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| DMA 收包数据偶发前 64 字节是旧值 | 接收 buf 与其他变量共享 cache line，脏行回写覆盖 DMA 数据 | DMA 缓冲区按 cache line 对齐（____cacheline_aligned / kmalloc 天然对齐） |
| dma_map_single 后又改数据再启动 DMA，设备收到旧数据 | map 之后的修改还在 cache 里 | 修改后 dma_sync_single_for_device 再启动 |
| coherent 缓冲区上 memcpy 大数据奇慢 | uncached 映射，每次访存直达 DDR | 大块数据改用 streaming 映射，coherent 只放控制结构 |
| ioremap 后用 memcpy 拷外设 FIFO 出错 | memcpy 可能用乱序/重叠优化指令访问 Device 内存 | 用 readl/writel 或 memcpy_fromio/toio |
| 用户态 mmap 外设寄存器读到怪值 | mmap 默认 Normal 属性 | 驱动 mmap 回调用 pgprot_noncached 修饰 vma |
| 偶发 SError 且现场离肇事代码很远 | 异步总线错误（如访问了未上电域的寄存器） | 结合总线错误记录/缩小范围二分定位，检查 clk/power domain |
| 多线程共享变量在 ARM 上偶发读到旧值，x86 上没事 | 弱内存序暴露了缺失的屏障/原子操作 | 见第八章：用 READ_ONCE/WRITE_ONCE + smp_* 屏障或原子 API |

---

## 八、内存屏障：dmb / dsb / isb

### 8.1 为什么需要屏障

ARM64 是**弱内存序**架构：CPU 和互连可以对无依赖的访存重排（写缓冲、乱序执行、cache 各级传播延迟）。单核内有依赖保证，程序自己看不出乱；**另一个观察者（别的核、DMA 设备）看到的顺序可能与程序顺序不同**——这就是屏障存在的原因。x86 是强序（TSO），很多在 x86 上"碰巧对"的无锁代码搬到 ARM 就炸，面试官很爱用这一点。

### 8.2 三条指令的准确区别（面试高频）

| 指令 | 语义 | 一句话 |
|------|------|--------|
| `dmb`（Data Memory Barrier） | 屏障前后的**内存访问**不许跨越重排；不拦非访存指令 | 只管访存顺序 |
| `dsb`（Data Synchronization Barrier） | 屏障前所有访存（及 cache/TLB 维护操作）**全部完成**后，后续任何指令才能执行 | 等到做完，比 dmb 强 |
| `isb`（Instruction Synchronization Barrier） | 清空流水线，重新取指；使之前对**系统寄存器/页表/代码**的修改对后续取指生效 | 刷新"CPU 对世界的认知" |

带共享域/方向参数：`dmb ish`（内部共享域=核间）、`dmb oshst`（外部共享域、仅约束 store）等。Linux 宏对应：

```c
smp_wmb()  → dmb ishst   /* 核间写序 */
smp_rmb()  → dmb ishld
smp_mb()   → dmb ish
wmb()      → dsb st      /* 含设备/DMA 场景，更重 */
mb()       → dsb sy
```

### 8.3 典型场景各配哪条

**场景 1：核间生产者-消费者（dmb 级别就够）**

```c
/* 核A 生产者 */
buf[0] = data;          /* ① 先写数据 */
smp_wmb();              /* dmb ishst：保证 ① 先于 ② 对其他核可见 */
WRITE_ONCE(ready, 1);   /* ② 再立标志 */

/* 核B 消费者 */
while (!READ_ONCE(ready))
	cpu_relax();
smp_rmb();              /* 配对：保证读 ready 之后才读 buf */
use(buf[0]);
/* 没有这对屏障：核B 可能看到 ready=1 但 buf 还是旧值（写序未保证） */
```

**场景 2：写寄存器后触发副作用（dsb）**

```c
/* 填 DMA 描述符（Normal 内存）之后敲外设门铃（Device 内存）：
   必须确保描述符已真正可被设备看到，才允许门铃写出去 */
desc->addr = dma_handle;
desc->len  = len;
wmb();                          /* dsb st：跨 Normal/Device 的顺序要 dsb */
writel(1, base + DOORBELL);     /* writel 本身也内嵌 wmb，双保险的由来 */
```

**场景 3：改系统寄存器/页表后（dsb + isb）**

```asm
msr  ttbr0_el1, x0     // 换用户页表
isb                     // 清流水线：让后续取指用新翻译上下文
// 改页表项后的标准三连：
// dc civac / str 新页表项
// dsb ishst            —— 确保页表写入完成
// tlbi vaae1is, x1     —— 广播作废旧 TLB 项
// dsb ish              —— 等 TLB 作废在所有核完成
// isb                  —— 同步取指
```

**场景 4：自修改代码/加载模块**：写完指令 → 清 D-cache（clean）→ 无效 I-cache → `dsb; isb`。内核 `flush_icache_range()` 封装了这套。

记忆法：**dmb 排序、dsb 等待完成、isb 重启取指**；跟核打交道用 dmb ish（smp_*），跟设备打交道用 dsb（wmb/readl/writel 一族），改"CPU 自身配置"追加 isb。

### 8.4 acquire/release：比全屏障更便宜的武器

ARMv8 把单向屏障语义直接做进访存指令，这是 C11 内存模型能在 ARM 上高效落地的硬件基础：

```asm
ldar  w0, [x1]     // load-acquire：本条之后的访存不许上浮到它之前
stlr  w0, [x1]     // store-release：本条之前的访存不许下沉到它之后
```

```c
/* C11/内核风格：生产者-消费者的现代写法（等价于第 8.3 节场景1，但更便宜） */
/* 生产者 */
buf[0] = data;
smp_store_release(&ready, 1);   /* 编译成 stlr：天然包含"数据先于标志"语义 */

/* 消费者 */
while (!smp_load_acquire(&ready))   /* 编译成 ldar */
	cpu_relax();
use(buf[0]);                    /* 保证看到新 buf */
```

为什么便宜：全屏障（dmb ish）双向拦截所有访存；acquire/release 各只拦一个方向，给乱序引擎留了更多余地。**自旋锁的 lock/unlock 正是 acquire/release 语义**——这就是"临界区里的访存不会漂出临界区，但临界区外的访存可以漂进来"这句经典描述的指令级出处。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| x86 上正确的无锁队列在 ARM 上偶发数据错乱 | x86 是 TSO 强序，ARM 弱序暴露缺失屏障 | 补 acquire/release 或 smp_* 屏障；用现成 kfifo |
| 加了 volatile 还是乱序 | volatile 只约束编译器，不约束 CPU | volatile ≠ 屏障；核间同步必须用屏障/原子 API |
| 到处撒 mb() 性能骤降 | 全屏障 dsb sy 代价极高 | 按对象选级别：核间 smp_*、设备 wmb、能用 acquire/release 就不用全屏障 |
| 改完页表没刷 TLB，偶发访问旧映射 | 缺 tlbi + dsb 序列 | 内核用 flush_tlb_* 封装接口，裸机按 8.3 场景 3 序列来 |
| 自修改代码/JIT 第一次执行跑飞 | I-cache 还存着旧指令 | clean D-cache → invalidate I-cache → dsb+isb（flush_icache_range） |
| 单核 MCU 移植代码到多核 A 核后偶发死锁 | 单核上"关中断=临界区"假设失效 | 换 spinlock/atomic；审计所有裸标志位同步 |

---

## 九、原子指令演进：LDREX/STREX → LSE

### 9.1 独占访问（LL/SC）：ARMv7 与早期 ARMv8

`atomic_inc`、自旋锁的底层最初都是"独占加载/条件存储"对：

```asm
// atomic_add(v, 1) 的 LL/SC 实现（AArch64 写法 ldxr/stxr）
retry:
	ldxr  w0, [x1]        // 独占加载：本核对 [x1] 打上"独占监视"标记
	add   w0, w0, #1
	stxr  w2, w0, [x1]    // 条件存储：若监视期间无人写过 [x1] 才成功
	cbnz  w2, retry       // w2!=0 表示被抢，重来
```

原理：每核有 exclusive monitor 监视一段地址。别的核在 ldxr~stxr 窗口内写了该地址，monitor 失效，stxr 返回失败。**无锁但可能重试**——高竞争下多核反复互相打断，缓存行在核间弹跳（cache line bouncing），扩展性差。

### 9.2 LSE（ARMv8.1 Large System Extensions）

ARMv8.1 引入单指令原子操作：

```asm
	mov    w0, #1
	ldadd  w0, w1, [x2]      // 原子加：一条指令完成 读-加-写，w1 返回旧值
	// 家族：ldadd/ldset/ldclr/ldeor、swp（交换）、cas（比较交换）
	casal  w0, w1, [x2]      // 带 acquire+release 语义的 CAS
```

好处：**原子操作可以下推到互连/缓存控制器执行**（near/far atomics），不必把 cache line 独占拉到本核再改——多核高竞争场景（大核数服务器、多簇 SoC）吞吐显著提升，也没有"重试"这个不确定因素。

内核如何选择：编译时 `CONFIG_ARM64_LSE_ATOMICS` + 运行时检测 CPU 特性（`/proc/cpuinfo` 的 Features 里有 `atomics` 即支持 LSE），通过 alternatives 机制在启动时把 LL/SC 指令序列热补丁成 LSE 指令。面试点：**为什么 LL/SC 在高竞争下差**（重试风暴 + cache line 弹跳）、**LSE 为什么好**（单指令、可远端执行、必定前进）。

`ldaxr/stlxr` 中的 a/l 后缀是 acquire/release 内存序语义，自旋锁 lock 用 acquire（临界区不许上浮）、unlock 用 release（临界区不许下沉）——把第八章的屏障语义直接编进访存指令，比全屏障便宜。

### 9.3 用户态视角：C11 原子编译成什么

写应用/中间件时不必手写汇编，但要知道编译器把 C11 原子翻译成了上面哪种指令，才能解释性能差异：

```c
/* atomic_demo.c —— 观察不同 -march 下的代码生成
   aarch64-linux-gnu-gcc -O2 -march=armv8-a   -S atomic_demo.c  → ldxr/stxr 循环
   aarch64-linux-gnu-gcc -O2 -march=armv8.1-a -S atomic_demo.c  → 单条 ldaddal */
#include <stdatomic.h>

atomic_long counter;

void hot_path_inc(void)
{
	/* 高频计数：LSE 下一条指令搞定 */
	atomic_fetch_add_explicit(&counter, 1, memory_order_relaxed);
}

long try_take_token(atomic_long *slot)
{
	long expected = 1;
	/* CAS：LSE 下编译为 casal，LL/SC 下是 ldaxr/stlxr 循环 */
	if (atomic_compare_exchange_strong(slot, &expected, 0))
		return 1;      /* 抢到 */
	return 0;
}
```

工程含义：给 ARMv8.1+ 平台（如 A55/A76 及之后）编译高并发组件时带上 `-march=armv8.1-a`（或 `-moutline-atomics`，运行时自动分发），锁竞争重的场景有可测的收益；`-moutline-atomics` 是 GCC/Clang 的折衷方案——编译两份实现，启动时按 HWCAP 选择，一个二进制通吃新老 CPU。

### 常见坑与排错表

| 现象 | 原因 | 解决 |
|------|------|------|
| 自旋计数器多核下性能远差于预期 | LL/SC 重试 + cache line 弹跳 | per-CPU 计数聚合；或启用 LSE（-march/-moutline-atomics） |
| ldxr/stxr 之间放了函数调用，偶发永不成功 | 独占监视器被中间的访存/异常清掉 | LL/SC 窗口内只放最少指令，禁止调用/循环大体 |
| 两个原子变量共享一个 cache line，互相拖慢 | 伪共享（false sharing） | 按 64 字节对齐隔离（____cacheline_aligned） |
| relaxed 原子计数在读侧当同步标志用出错 | relaxed 只保证原子性不保证顺序 | 发布/订阅关系用 acquire/release 序 |
| 老板子跑 armv8.1 编译的二进制非法指令 | CPU 不支持 LSE 却编了 ldadd | 用 -moutline-atomics 或回退 armv8-a |
| 面试答"atomic 就是关中断" | 混淆 M 核惯用手法与 SMP 原理 | 多核下关中断只影响本核，原子性靠独占监视/LSE 指令 |

---

## 十、与 Cortex-M 对照：从 STM32 迁移的映射表

| 概念 | Cortex-M（STM32） | Cortex-A + Linux（AArch64） |
|------|-------------------|---------------------------|
| 向量表 | 表项=**函数地址数组**，位置由 VTOR 定 | 表项=**128B 指令槽**，位置由 VBAR_ELx 定 |
| 中断控制器 | NVIC（架构内建，寄存器布局统一） | GIC（SoC 外挂 IP，Distributor+CPU IF） |
| 中断入口 | 硬件自动压栈 r0-r3/lr/pc/xPSR，C 函数可直接当 ISR | 硬件只存 ELR/SPSR，其余寄存器**软件保存**（内核入口汇编） |
| 中断嵌套 | NVIC 按优先级自动抢占 | Linux 中断处理期间通常关本核 IRQ，不嵌套（靠短上半部+线程化） |
| 特权级 | Handler/Thread 模式 + 特权/非特权（2 级） | EL0~EL3（4 级）+ 安全/非安全世界 |
| 系统调用 | svc → SVC_Handler | svc → EL1 向量表 sync 入口（机制同源！） |
| 内存保护 | MPU：分区域设权限，**不翻译地址** | MMU：翻译+保护，进程各有独立地址空间 |
| 地址空间 | 单一物理地址空间，链接时定死 | 虚拟地址，ELF 加载 + mmap 动态布局 |
| 外设访问 | 直接解引用宏 `GPIOA->ODR = x` | 必须 ioremap 后 readl/writel（MMU+Device 属性） |
| 启动 | 上电取 0 地址的 MSP 初值+复位向量，直接跑 main | BootROM→SPL→ATF→U-Boot→kernel 多级链 |
| sleep | WFI + 时钟门控，寄存器直接操作 | cpuidle/cpufreq 框架 + PSCI（smc 到 EL3 执行） |
| 实时性 | 中断延迟确定（周期级） | 软实时（PREEMPT_RT 可改善，cache/MMU 决定了不确定性） |

一个具体的"翻译"示例——STM32 上的 LED 翻转如何映射到 Linux 世界：

```c
/* M 核裸机（STM32 HAL 风格）：直接拥有硬件 */
HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);

/* A 核 + Linux 内核驱动：向框架申请资源，地址/编号都来自设备树 */
struct gpio_desc *led;
led = devm_gpiod_get(&pdev->dev, "status", GPIOD_OUT_LOW);
	/* dts: status-gpios = <&gpio0 RK_PC13 GPIO_ACTIVE_HIGH>; */
gpiod_set_value(led, 1);      /* 框架内部才去 writel 控制器寄存器 */

/* A 核 + 用户态（调试/简单应用）：走内核暴露的字符设备接口 */
/* gpioset gpiochip0 13=1   （libgpiod 工具，背后是 /dev/gpiochipN ioctl） */
```

同一次"拉高引脚"，三个世界的抽象层级完全不同：裸机是终点，Linux 里它只是设备模型里一次被仲裁过的资源操作（引脚可能被 pinctrl 占用、可能属于别的驱动、可能在另一个电源域）。

迁移者最需要重建的三个观念：

1. **你不再直接拥有硬件**：STM32 上你是唯一主人；Linux 下驱动是内核框架里的一个客人，寄存器要 ioremap、中断要 request_irq、时钟电源要向框架申请（见 U-Boot 与设备树进阶篇第七章）。
2. **地址不再是所见即所得**：调试打印的指针是虚拟地址，DMA 要的是总线地址，`/proc/iomem` 里的是物理地址，三者靠 MMU/dma API 关联。
3. **并发无处不在**：M 核上"关总中断"就是临界区；Linux 下多核+抢占+中断三面夹击，必须用对 spinlock/mutex/atomic/屏障。

### 常见坑与排错表（迁移期高发）

| 现象/习惯 | M 核思维根源 | A 核 + Linux 的正确姿势 |
|-----------|-------------|------------------------|
| 想在驱动里 `*(volatile u32*)0xFE660000 = x` | 裸机直接访问物理地址 | ioremap 得到虚拟地址 + writel |
| 在中断里 delay 等外设完成 | NVIC 嵌套兜底 + 单任务系统 | 上半部速回，等待放线程化下半部/等待队列 |
| 全局变量 + 关中断做同步 | 单核关中断即全局临界区 | 多核下无效，用 spinlock_irqsave/atomic |
| 手动查询中断挂起位轮询外设 | 裸机主循环轮询习惯 | request_irq + 等待队列/poll 机制 |
| 把栈开小（几 KB）担心内存 | MCU RAM 以 KB 计 | 内核线程栈固定 16KB，用户线程默认 8MB，别用 alloca 大数组即可 |
| 用绝对地址链接脚本布局程序 | 裸机固定内存图 | ELF+MMU 动态布局；driver 里"地址"只能来自设备树/资源 API |

---

## 十一、面试高频问答

**Q1：为什么 Cortex-M 跑不了标准 Linux？**
没有 MMU。Linux 的进程隔离、fork/COW、按需分页、mmap 都依赖虚拟地址翻译。MPU 只能设权限不能翻译。

**Q2：用户态到内核态切换到底发生了什么？开销在哪？**
svc 触发同步异常：硬件存 SPSR/ELR、跳 VBAR_EL1 向量表、切 SP_EL1；软件保存通用寄存器形成 pt_regs，按 x8 查系统调用表。开销 = 模式切换 + 上下文保存恢复 + 缓存/分支预测扰动；进程间切换额外换 TTBR0（有 ASID 所以不用清 TLB）。

**Q3：spinlock 在 ARM64 上怎么实现的？**
基于原子指令（早期 ldaxr/stlxr 重试，LSE 后用原子指令），lock 带 acquire 语义、unlock 带 release 语义防止临界区内存访问漂出临界区；内核用 qspinlock（MCS 变体）减少 cache line 弹跳；持锁期间禁抢占，_irqsave 版本再关本核中断。

**Q4：驱动里 readl 和直接指针解引用差在哪？**
readl 作用于 ioremap 的 Device 映射（不缓存不合并不乱序不预取），并内嵌屏障保证与 DMA/Normal 内存操作的顺序；裸指针解引用物理地址在开 MMU 后根本非法，即使映射了也可能被编译器/CPU 优化破坏访问语义。

**Q5：DMA 拿到的数据错乱，排查思路？**
先确认平台是否硬件一致（dts 有无 dma-coherent）；再查映射类型用得对不对（控制块 coherent、数据 streaming）；然后查 streaming 的三条铁律：方向参数正确、map/unmap 之间 CPU 不碰缓冲区、缓冲区 cache line 对齐不与其他数据共线。

**Q6：smp_wmb 和 wmb 有什么区别，什么时候必须用后者？**
smp_wmb 是 dmb ishst，只保证核间可见顺序，单核内核编译时甚至退化为编译屏障；wmb 是 dsb st，还约束对设备（Device 内存、DMA）的可见性。与外设/DMA 交互必须用 wmb 级别（writel 已内嵌）。

**Q7：BL31 是什么？内核跑起来之后它还有用吗？**
ATF 的 EL3 常驻运行时固件，提供 PSCI（CPU 上下线、suspend、reset）和安全世界切换。内核每次开关核、休眠、重启都会 smc 陷入 EL3 请它办事，全程在役。

**Q8：中断上半部为什么必须快？**
处理期间该中断线在 GIC 处于 active 且本核 IRQ 关闭，长时间占用会拉高整机中断延迟、丢失后续事件。耗时工作交给 threaded irq/workqueue，让 EOI 尽早发生。

**Q9：ARM64 的 cache 是 VIPT 还是 PIPT？别名问题是什么？**
D-cache 架构上表现为 PIPT（或无别名的 VIPT 实现，索引位不超页内偏移）；I-cache 部分实现为 VIPT。别名 = 同一物理页经两个虚拟地址映射后落在不同 cache 组，出现两份不一致副本。

**Q10：LDREX/STREX 为什么在高核数下性能差？**
条件存储失败即重试，高竞争下重试风暴；且每次操作要把 cache line 以独占态拉到本核，多核间来回弹跳。LSE 原子指令单条完成且可下推到互连执行，无重试、少迁移。

**Q11：为什么 arm64 内核要用 TTBR0/TTBR1 两张页表？**
虚拟地址高 16 位全 0 走 TTBR0（用户），全 1 走 TTBR1（内核）。好处：进程切换只换 TTBR0，内核映射永远不动（还标记为 global 免 TLB 刷新）；内核/用户地址一眼可辨（0xffff... vs 0x0000...），排错时看地址前缀就知道崩在哪个世界。Meltdown 缓解（KPTI）正是靠在用户态几乎清空 TTBR1 可见内容实现的。

**Q12：WFI 和 WFE 有什么区别？各用在哪？**
WFI（Wait For Interrupt）：核停摆直到中断到来——cpuidle 的浅睡眠态，M 核裸机主循环省电也用它。WFE（Wait For Event）：除中断外还能被其他核的 SEV 指令或独占监视器失效唤醒——自旋锁等锁时用 `wfe` 代替空转（持锁者释放时对锁地址的写会自动产生事件唤醒等待者），既省电又减少总线风暴。ARM64 内核 spinlock 慢路径就是 ldaxr + wfe 的组合。

---

## 十二、自测题

1. 面试官问"Cortex-A53 和 Cortex-M4 最本质的区别"，用三句话回答（提示：内存管理、中断模型、特权模型）。
2. AArch64 中 EL0 的程序想让 EL1 内核干活，唯一的合法途径是什么？内核干完活怎么回去？
3. 写出 read() 系统调用在用户态最后一条指令前，x0/x1/x2/x8 各放什么。
4. oops 显示 `pc: foo+0x30/0xa0`、`x0: 0`、出错地址 0x10，给出最可能的代码级猜测。
5. BL31 常驻内存的两个理由。
6. 设备树里 `interrupts = <GIC_SPI 45 IRQ_TYPE_EDGE_RISING>`，该中断在 GIC 里的实际中断号是多少？SGI/PPI/SPI 各是什么？
7. 48 位 VA、4KB granule 时，一次完整页表走查要访问几级表？为什么 2MB 块映射能少一级？
8. 列出 Normal 内存允许而 Device 内存禁止的四种优化，并各给一个"用错会出的事故"。
9. 网卡驱动发包：填 skb 数据 → dma_map_single(TO_DEVICE) → 写门铃寄存器。解释这条链上 clean cache 和 wmb 各自防的是什么事故。
10. dmb、dsb、isb 各一句话，并给出"修改页表项后"的标准指令序列。
11. 用 ldxr/stxr 写出 atomic_fetch_or（返回旧值）的汇编骨架。
12. STM32 工程师问："Linux 里我的中断处理函数为什么不能像 M4 那样直接 delay_ms(10) 等外设？"给出两层原因（中断模型层面 + 系统层面）。
13. U-Boot 把内核 Image 加载到 DDR 之后、跳转之前，为什么必须 flush D-cache？不做会出现什么现象？
14. 解释 spinlock 慢路径里 `wfe` 的作用：等待者靠什么被唤醒？相比纯自旋好在哪里？

---

## 参考答案

**1.** A53 有 MMU 支持虚拟内存所以能跑 Linux，M4 只有可选 MPU 只能跑 RTOS/裸机；A53 用外部 GIC、中断入口保存现场靠软件，M4 用内建 NVIC、硬件自动压栈允许 C 函数直接当 ISR；A53 有 EL0~EL3 四级特权加安全世界，M4 只有特权/非特权两级。

**2.** 唯一途径是触发异常：主动的 svc 指令（系统调用），或被动的缺页/中断等。返回靠内核执行 eret，硬件从 SPSR_EL1 恢复 PSTATE、跳回 ELR_EL1 指向的下一条指令。

**3.** x0=fd，x1=buf 指针，x2=count，x8=63（__NR_read 的系统调用号），然后执行 `svc #0`。

**4.** x0 按 AAPCS64 是第一个参数；出错地址 0x10 = NULL + 0x10。最可能是调用者传入了 NULL 对象指针，foo 在偏移 0x30 的指令处访问了该对象位于偏移 0x10 的成员（如 `p->field` 且 field 偏移 16 字节）。用 objdump/faddr2line 对 foo+0x30 定位到源码行验证。

**5.** 其一：PSCI 服务必须有人常驻 EL3 提供——内核开关核、suspend、reboot 都要 smc 请求它操作电源寄存器；其二：安全/非安全世界切换（TEE 调用）需要 EL3 的 Secure Monitor 做上下文换乘。

**6.** SPI 空间从 32 号开始，实际 GIC INTID = 32 + 45 = 77。SGI（0~15）软件生成的核间中断；PPI（16~31）每核私有外设中断（如各核的 arch timer）；SPI（32 起）多核共享的外设中断。

**7.** 四级：L0→L1→L2→L3，再加最终数据访问。2MB 块映射是把 L2 表项直接标记为块描述符，输出 2MB 物理块基址，走查到 L2 为止不再查 L3——少一次内存访问，也少占 TLB 项（一项覆盖 2MB）。

**8.** 缓存：写不落总线，外设收不到命令/读到陈旧状态；写合并：对 FIFO 寄存器的连续多次写被并成一次，数据丢失；乱序：配置寄存器与使能寄存器的写入顺序颠倒，外设按错误配置启动；投机预取：读清零/读有副作用的寄存器被投机读取，状态位意外清除或触发动作。

**9.** clean cache（dma_map_single 的 TO_DEVICE 语义）防"数据还在 CPU cache 未落 DDR，DMA 搬走旧数据"；wmb（writel 内嵌）防"门铃写被重排到描述符/数据写完成之前，设备被提前触发去读未就绪的内存"。两者针对的分别是数据可见性和操作顺序。

**10.** dmb：约束前后内存访问的相对顺序；dsb：等待之前所有访存及 cache/TLB 维护操作完成才继续；isb：清流水线重新取指，让系统寄存器/页表/代码修改对取指生效。改页表项序列：写页表项 → `dsb ishst` → `tlbi`（作废旧翻译，is 后缀广播各核）→ `dsb ish` → `isb`。

**11.**
```asm
retry:
	ldxr  w0, [x2]        // 独占加载旧值（w0 即返回的旧值）
	orr   w1, w0, w3      // 新值 = 旧值 | mask
	stxr  w4, w1, [x2]    // 条件存储
	cbnz  w4, retry       // 失败重试
	// 成功后 w0 = 旧值
```

**12.** 中断模型层面：Linux 上半部执行期间本核 IRQ 关闭、该中断线在 GIC 处于 active，delay 10ms 意味着整核 10ms 不响应任何中断，系统级延迟灾难（M4 上 NVIC 有硬件嵌套，低优先级 ISR 里 delay 至少不挡高优先级）。系统层面：中断上下文不可睡眠、不可调度，忙等浪费的是所有进程的 CPU 时间；正确做法是上半部记录事件立即返回，耗时等待放 threaded irq/workqueue，或用外设中断/定时器代替轮询等待。

**13.** U-Boot 是开着 D-cache 搬运镜像的，部分内核数据可能只在 cache 里没落到 DDR；而 arm64 boot 协议要求内核在 MMU/cache 关闭状态下入场，取指和早期数据访问直达 DDR。不 flush 就可能执行到"半旧"的镜像，现象是 Starting kernel 后随机跑飞或校验失败，且概率性出现（取决于 cache 驱逐时序），极难排查。U-Boot 的 booti 路径里会调用 flush 例程完成这一契约。

**14.** 等待者执行 ldaxr（对锁地址建立独占监视）后 wfe 进入低功耗等待。持锁者 stlr 释放锁时，对被监视地址的写会使监视器失效并自动产生事件（等效隐式 SEV），唤醒等待核再次尝试拿锁。相比纯自旋：不占发射带宽、省电、并把对锁 cache line 的反复读请求压到最低，减少一致性流量风暴。

---

## 结语

本文的每个主题都能在你已有的实践里找到"接口"：oops 现场对应第四章、驱动 request_irq 对应第五章、ioremap 对应第六章、DMA API 对应第七章、无锁/自旋锁对应八九章、U-Boot 启动流程对应二三章。建议的消化方式不是通读背诵，而是下次遇到崩溃日志/中断异常/DMA 数据错乱时，回到对应章节把"现象→机制"的链条走一遍——体系结构知识只有挂在具体问题上才真正长在自己身上。配套的 U-Boot/设备树侧深化见同目录《UBoot与设备树进阶.md》。
