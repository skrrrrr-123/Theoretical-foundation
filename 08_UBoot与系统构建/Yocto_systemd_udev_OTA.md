# Yocto、systemd/udev 与 OTA 升级

> **本文定位**：承接 `08_UBoot与系统构建/rootfs_build.md`。那篇笔记已经讲清楚了 BusyBox 手工 rootfs（inittab/rcS/设备节点/NFS 调试）、ext4 镜像制作和 Buildroot 的基本工作流，并在结尾把"squashfs 只读 rootfs、systemd、OTA、A/B 分区"列为产品阶段的待办概念。本文只讲它没讲的部分：**Yocto 的完整工程化打法（含把仓库里 `10_应用项目实战/01_temperature_monitor` 打包进镜像的真实 recipe）、systemd/udev 的原理层深挖、initramfs，以及能落地的 A/B 分区 OTA 方案设计**。BusyBox init、rcS、NFS rootfs 等内容不再重复。

读者前提：C 熟练、写过文件 IO/进程/epoll/termios 小程序、会 Makefile 和交叉编译、读过字符设备驱动框架。以下直接进入深水区。

---

## 一、Yocto 核心概念地图

### 1.1 一句话定义每个名词（面试第一关）

面试官问"你用过 Yocto 吗"，紧接着一定是"Poky 和 Yocto 什么关系？BitBake 是什么？"。这些名词必须能一句话说清：

| 名词 | 它是什么 | 类比 |
|------|---------|------|
| **Yocto Project** | 一个开源协作项目（Linux 基金会旗下），提供构建嵌入式 Linux 发行版的**工具集和方法论**，本身不是一个发行版 | 类似"CNCF"是项目群不是软件 |
| **OpenEmbedded (OE)** | 构建框架本身，核心元数据仓库叫 **OE-Core**（`meta` 目录） | 构建系统的"标准库" |
| **BitBake** | 任务执行引擎（Python 写的），解析元数据、生成任务依赖图、并行调度执行 | 类比 make，但调度的是"任务"而非"文件" |
| **Poky** | Yocto 提供的**参考发行版**，= BitBake + OE-Core + meta-poky + meta-yocto-bsp 打包在一个 git 仓库里 | 官方"样板间"，实际项目通常基于它扩展 |
| **元数据 (metadata)** | recipe/class/conf 等描述"怎么构建"的文件的统称 | 构建的"源代码" |

所以标准回答是：**"Yocto 是项目，OpenEmbedded 是构建框架，BitBake 是执行引擎，Poky 是把这三者打包好的参考发行版。我们平时 `git clone poky` 得到的就是这个组合。"**

### 1.2 元数据四件套：layer / recipe / class / conf

```text
poky/
├── bitbake/                  # 执行引擎
├── meta/                     # OE-Core 层（最核心的 layer）
│   ├── conf/
│   ├── classes/              # *.bbclass 通用逻辑
│   └── recipes-core/         # busybox、glibc、systemd 等 recipe
├── meta-poky/                # Poky 发行版策略层（distro conf）
├── meta-yocto-bsp/           # 参考板级支持层（machine conf）
└── build/                    # 你的构建目录（oe-init-build-env 生成）
    └── conf/
        ├── bblayers.conf     # 声明启用哪些 layer
        └── local.conf        # 本地构建配置
```

四者的关系（自顶向下）：

1. **layer（`meta-*` 目录）**：元数据的组织单位。一个 layer 聚焦一类关注点——BSP 层（meta-ti、meta-rockchip）、功能层（meta-openembedded 里的 meta-networking）、发行版层、公司私有层。`bblayers.conf` 决定哪些 layer 参与构建。**layer 之间靠 bbappend 协作而不是互相改文件**（见第四章）。
2. **recipe（`.bb` 文件）**：描述**一个软件包**怎么获取、配置、编译、安装、打包。文件名约定 `<包名>_<版本>.bb`，例如 `busybox_1.36.1.bb`。
3. **class（`.bbclass` 文件）**：可复用的构建逻辑。recipe 里 `inherit cmake` 一句话就获得了 CMake 项目的标准 do_configure/do_compile 实现；`inherit systemd` 获得 service 安装/使能逻辑。类比面向对象里的"继承基类"。
4. **conf（`.conf` 文件）**：纯变量赋值，无任务。分四级：`local.conf`（本地）、machine conf（板子：内核版本、串口、镜像格式）、distro conf（发行版策略：init 系统、libc 选型）、`layer.conf`（layer 自描述）。

**BitBake 的工作方式（面试高频）**：解析所有 conf 和 recipe → 每个 recipe 展开为一串任务（`do_fetch → do_unpack → do_patch → do_configure → do_compile → do_install → do_package → do_package_write_rpm`）→ 根据 `DEPENDS`（编译期依赖）和 `RDEPENDS`（运行期依赖）构建**任务级依赖图** → 多任务并行执行。每个任务的输入做哈希（taskhash），结果缓存在 **sstate-cache**：输入没变就直接复用二进制产物，这是 Yocto 增量构建快的根本原因，也是它和 Buildroot 的本质区别之一。

### 1.3 变量赋值与 override 语法（读懂别人 recipe 的钥匙）

```bitbake
VAR = "value"           # 立即可被后面覆盖的普通赋值（解析期展开在使用时）
VAR ?= "value"          # 弱赋值：没人赋过值才生效（machine conf 常用）
VAR ??= "value"         # 更弱的默认值
VAR := "value"          # 立即展开（解析到这行时就展开右侧变量）
VAR:append = " extra"   # 追加（注意自己带空格！）
VAR:prepend = "extra "  # 前插
VAR:remove = "item"     # 删除某项
VAR:qemuarm64 = "v"     # 仅在 MACHINE=qemuarm64 时生效（override）
VAR:append:qemuarm64 = " v"   # override 可组合
```

注意：**Yocto 3.4（Honister）之后 override 分隔符从下划线 `_` 改成了冒号 `:`**。老代码里的 `VAR_append`、`VAR_qemuarm64` 是同一个意思，读旧 layer 时会大量遇到——面试中提一句这个演进能体现你真用过。

`+=` 与 `:append` 的区别：`+=` 在解析到该行时立即生效，`:append` 在**所有解析结束后**统一追加，因此 `:append` 永远赢。改别人的变量（尤其在 bbappend 里）用 `:append`，避免被解析顺序坑。

### 1.4 Yocto vs Buildroot 选型（面试高频）

`rootfs_build.md` 已经会用 Buildroot 了，这里给出能在面试中展开的对比：

| 维度 | Buildroot | Yocto |
|------|-----------|-------|
| 定位 | 生成一个 rootfs 镜像的**工具** | 构建一个**发行版**的框架 |
| 配置方式 | Kconfig（menuconfig），单一 .config | 分层元数据（layer/recipe/conf） |
| 增量构建 | 弱：改工具链/关键选项后基本要 `make clean` 全量重编，无每包重编概念 | 强：sstate-cache 任务级缓存，改一个包只重编该包及反向依赖 |
| 二进制包管理 | 无，产物就是镜像 | 生成 rpm/deb/ipk 包，可搭建 package feed 在线装包 |
| 多机型/多产品线复用 | 靠多份 defconfig，复用性差 | 一套 layer 服务多 MACHINE/DISTRO，天然多产品线 |
| 芯片原厂支持 | 部分提供 | NXP/TI/Rockchip/瑞萨等主流原厂官方 BSP 全部是 Yocto layer |
| 许可证合规 | 基本清单 | 自动生成 license manifest、可剔除 GPLv3（`INCOMPATIBLE_LICENSE`），商业量产刚需 |
| SDK 交付 | 可导出工具链 | `populate_sdk` 生成完整可分发 SDK（见第五章） |
| 学习曲线 / 构建资源 | 半天上手，构建快、占盘小 | 数周入门，首次全量构建数十 GB、数小时 |

**选型口径**：单一产品、团队小、包需求简单 → Buildroot；多产品线共享 BSP、需要长期维护/在线更新/许可证审计、或芯片原厂只给 Yocto BSP → Yocto。实际工作里后者往往不是"选"出来的，而是被原厂 BSP 绑定的。

### 1.5 常见坑与排错表

| 坑 | 现象 | 原因与解法 |
|----|------|-----------|
| 混淆 DEPENDS 和 RDEPENDS | 目标板上运行时报缺库，但构建通过 | `DEPENDS` 只保证编译期 sysroot 里有头文件/库；运行期依赖要写 `RDEPENDS:${PN}` |
| `:append` 忘加前导空格 | 变量值粘连，如 `packageAmypackage` | `IMAGE_INSTALL:append = " mypkg"`，引号内第一个字符必须是空格 |
| 用 `+=` 追加 IMAGE_INSTALL 到 local.conf | 有时不生效 | local.conf 解析早，后续 `?=`/distro 配置可能覆盖；local.conf 里改镜像内容统一用 `:append` |
| 老仓库 `VAR_append` 语法在新版本报错 | 解析失败 ExpansionError | 3.4+ 必须用冒号语法，`scripts/contrib/convert-overrides.py` 可批量转换 |
| 把 layer 路径写错到 bblayers.conf | `ERROR: Layer directory does not exist` | 用 `bitbake-layers add-layer` 添加，别手改 |

---

## 二、Yocto 标准工作流：从克隆到 QEMU 启动

### 2.1 获取源码并初始化环境

```bash
# 选 LTS 分支（scarthgap = 5.0 LTS，维护到 2028；kirkstone = 4.0 LTS 也仍常见）
git clone -b scarthgap git://git.yoctoproject.org/poky
cd poky

# 关键一步：source 环境脚本。它做三件事：
# 1) 把 bitbake、脚本目录加入 PATH
# 2) 创建（或进入）build 目录并生成默认 conf/local.conf、conf/bblayers.conf
# 3) cd 进 build 目录
source oe-init-build-env build
# 注意：每开一个新终端都要重新 source，环境变量不持久
```

### 2.2 local.conf 关键变量

`build/conf/local.conf` 是你的"本地开关面板"，量产配置最终应沉淀到自己的 distro/machine conf，但开发期都在这里改：

```bitbake
# 目标机器：决定内核、设备树、串口参数、镜像格式等一整套板级配置
MACHINE ?= "qemuarm64"          # 无板子先用 QEMU；真实板子如 "raspberrypi4-64"

# 发行版策略（默认 poky）。产品化时会换成自己的 distro
DISTRO ?= "poky"

# 往镜像里加包（注意前导空格）
IMAGE_INSTALL:append = " temperature-monitor dropbear i2c-tools"

# 开发期便利特性：免密 root 登录、带调试工具、包管理器
EXTRA_IMAGE_FEATURES ?= "debug-tweaks tools-debug package-management"

# 用 systemd 替换默认的 sysvinit（第六章的前提！）
INIT_MANAGER = "systemd"        # 新版本一行搞定
# 老版本等价写法：
# DISTRO_FEATURES:append = " systemd"
# VIRTUAL-RUNTIME_init_manager = "systemd"

# 下载缓存和 sstate 缓存放到构建目录外面，删 build 目录不丢缓存，多项目共享
DL_DIR ?= "${TOPDIR}/../downloads"
SSTATE_DIR ?= "${TOPDIR}/../sstate-cache"

# 并行度（默认取 CPU 核数，机器内存小要手动调低，否则 OOM）
BB_NUMBER_THREADS = "8"     # 同时跑多少个 bitbake 任务
PARALLEL_MAKE = "-j 8"      # 每个任务内部 make 的并行度
```

### 2.3 构建与产物

```bash
bitbake core-image-minimal        # 最小可启动镜像（首次构建 1~3 小时）
# 其他常用镜像：core-image-base（多驱动）、core-image-full-cmdline

# 产物目录（面试常问"编出来的东西在哪"）：
# tmp/deploy/images/<MACHINE>/
#   ├── Image / zImage            内核
#   ├── *.dtb                     设备树
#   ├── core-image-minimal-<machine>.rootfs.ext4 / .tar.bz2 / .wic
#   └── modules-*.tgz             内核模块
ls tmp/deploy/images/qemuarm64/

runqemu qemuarm64 nographic       # QEMU 直接启动验证，root 免密登录
```

`.wic` 是可直接 dd 到 SD 卡的**完整磁盘镜像**（含分区表），由 wic 工具按 `.wks` 分区描述文件生成——A/B 分区布局就在 `.wks` 里定义（第九章用到）。

### 2.4 高频调试命令（必背）

```bash
bitbake -e temperature-monitor | grep '^S='     # 打印 recipe 展开后的所有变量，查变量最终值的唯一权威手段
bitbake -c listtasks temperature-monitor        # 列出该 recipe 的所有任务
bitbake -c compile -f temperature-monitor       # 强制重跑某个任务
bitbake -c devshell temperature-monitor         # 进入带交叉编译环境的 shell，在 ${S} 里手动 make 调试
bitbake -c cleansstate temperature-monitor      # 清掉该包的 sstate（"我改了但没重编"时的大杀器）
bitbake-layers show-layers                      # 看当前启用了哪些 layer
bitbake-layers show-recipes busybox             # 这个包由哪个 layer 的哪个版本提供
oe-pkgdata-util find-path /usr/bin/ls           # 目标系统里某文件来自哪个包（反查利器）
```

工作目录结构（排错时必须会找）：

```text
tmp/work/<arch>/<包名>/<版本>/
├── temp/log.do_compile        # 每个任务的完整日志（报错先看这里！）
├── temp/run.do_compile        # 任务实际执行的脚本（可以直接看它干了什么）
├── <源码目录>                  # ${S}
├── image/                     # ${D}，do_install 的安装目标
└── packages-split/            # 分包后的内容，查"文件进没进包"看这里
```

### 2.5 常见坑与排错表

| 坑 | 现象 | 原因与解法 |
|----|------|-----------|
| 磁盘爆满 | 构建中途 No space left | 全量构建 tmp+sstate+downloads 轻松 100GB+；`INHERIT += "rm_work"` 可在打包后删除工作目录 |
| do_fetch 失败 | 下载超时 | 配公司代理或设 `PREMIRRORS` 指向内网镜像；`DL_DIR` 全组共享 |
| 改了源码但没重编 | 二进制还是旧的 | bitbake 只看 SRC_URI 哈希，本地目录改动感知依赖具体 fetcher；开发期用 `devtool modify`（第五章）或 `-c cleansstate` |
| runqemu 起不来 | 找不到镜像 | MACHINE 和镜像名不匹配；确认 `tmp/deploy/images/` 下有对应产物 |
| OOM 杀掉编译 | rust/chromium 等大包编译时死机 | 调低 `PARALLEL_MAKE` 与 `BB_NUMBER_THREADS`，两者是乘法关系 |

---

## 三、写一个自己的 recipe：打包 temperature_monitor

目标：把仓库 `10_应用项目实战/01_temperature_monitor`（Makefile 工程，源文件 `src/main.c`、`src/app_config.c`、`src/sensor.c`、`src/logger.c`，配置 `config/app.conf`，install 目标支持 `DESTDIR`/`PREFIX`）打进镜像，并注册为 systemd 服务开机自启。

### 3.1 recipe 目录结构

在自己的 layer（第四章创建）里：

```text
meta-mycompany/recipes-apps/temperature-monitor/
├── temperature-monitor_1.0.bb
└── files/                             # SRC_URI file:// 的默认搜索目录
    ├── Makefile                       # 直接拷贝自 01_temperature_monitor/
    ├── src/                           # main.c app_config.c sensor.c logger.c
    ├── include/
    ├── config/app.conf
    ├── LICENSE                        # MIT 许可证文本
    └── temperature-monitor.service    # 新增的 systemd unit
```

`file://` fetcher 按 `FILESPATH` 搜索，默认包含 recipe 同级的 `files/`、`${PN}/`、`${PN}-${PV}/` 目录。

### 3.2 完整 .bb 文件（可直接使用）

```bitbake
# temperature-monitor_1.0.bb
# 文件名约定 <PN>_<PV>.bb：PN=temperature-monitor, PV=1.0，无需显式赋值

SUMMARY = "温度采集守护进程（epoll + 定时采样 + 日志）"
DESCRIPTION = "读取传感器温度，按配置周期采样并写日志，作为 systemd 服务运行"
HOMEPAGE = "https://internal.example.com/temperature-monitor"
LICENSE = "MIT"
# 许可证文件校验：文件内容变了（=许可证可能变了）构建会报错，强制人工确认
# md5 值先随便填，构建报错信息里会给出正确值，抄回来即可
LIC_FILES_CHKSUM = "file://LICENSE;md5=0835ade698e0bcf8506ecda2f7b4f302"
# 内部闭源代码可以偷懒：LICENSE = "CLOSED"，则无需 LIC_FILES_CHKSUM

# 本地文件作为源：目录也可以整个列出（会递归复制）
SRC_URI = " \
    file://Makefile \
    file://src \
    file://include \
    file://config \
    file://LICENSE \
    file://temperature-monitor.service \
"

# file:// 的内容被解压到 ${WORKDIR}，所以源码根目录就是 WORKDIR
# 注意：5.1(styhead) 之后推荐 S = "${UNPACKDIR}"，WORKDIR 写法会告警
S = "${WORKDIR}"

# inherit systemd：引入 systemd.bbclass，
# 它负责在 do_install 后处理 service 的 enable（生成 .wants 符号链接）
inherit systemd

# 声明本包提供哪个 service；镜像构建时会自动 enable（等效 systemctl enable）
SYSTEMD_SERVICE:${PN} = "temperature-monitor.service"
SYSTEMD_AUTO_ENABLE:${PN} = "enable"      # 默认就是 enable，可改 disable

# 传给 make 的变量：
# CC/CFLAGS 用 Yocto 的交叉编译器和优化参数（Makefile 里是 ?= 和 +=，能被覆盖）
# 把 LDFLAGS 并进 CFLAGS 是因为该 Makefile 链接命令只用了 $(CC) $(CFLAGS)，
# 不传 LDFLAGS 会触发 QA 错误 "No GNU_HASH in the ELF binary"（见排错表）
EXTRA_OEMAKE = 'CC="${CC}" CFLAGS="${CFLAGS} ${LDFLAGS} -Iinclude -D_POSIX_C_SOURCE=200809L"'

do_compile() {
    # oe_runmake = make + EXTRA_OEMAKE + 并行参数，失败自动 die
    oe_runmake
}

do_install() {
    # ${D} 是打包用的假根目录（DESTDIR），绝对不能安装到真实 /usr！
    # 复用工程 Makefile 的 install 目标，把 PREFIX 从默认 /opt 改到 /usr
    oe_runmake install DESTDIR=${D} PREFIX=${prefix}

    # Makefile 把配置装在 ${prefix}/etc 下，产品习惯放 /etc，挪一下：
    install -d ${D}${sysconfdir}
    mv ${D}${prefix}/etc/temperature_monitor.conf ${D}${sysconfdir}/
    rmdir ${D}${prefix}/etc

    # 安装 systemd unit 到 /usr/lib/systemd/system（变量展开结果）
    install -d ${D}${systemd_system_unitdir}
    install -m 0644 ${WORKDIR}/temperature-monitor.service \
        ${D}${systemd_system_unitdir}/
}

# 打包清单：声明哪些文件属于本包。
# 标准路径（${bindir}、${sysconfdir}、unitdir）已被默认 FILES 覆盖，
# 这里显式写出是为了可读性；若安装了非标准路径（如 /opt/xxx）则必须写
FILES:${PN} += "${systemd_system_unitdir}/temperature-monitor.service"

# 标记 /etc 下的文件为配置文件：OTA/升级包时不覆盖用户已修改的配置
CONFFILES:${PN} = "${sysconfdir}/temperature_monitor.conf"

# 运行期依赖举例（本程序纯 libc 无额外依赖，此行仅示范）：
# RDEPENDS:${PN} += "libgpiod"
```

### 3.3 配套的 service 文件

```ini
# files/temperature-monitor.service
[Unit]
Description=Temperature Monitor Daemon
# 需要写日志到 /data 时，等文件系统就绪；网络上报则改 network-online.target
After=local-fs.target

[Service]
Type=simple
ExecStart=/usr/bin/temperature_monitor /etc/temperature_monitor.conf
Restart=on-failure
RestartSec=2
# 资源与权限收紧（量产建议）：
# User=monitor
# ProtectSystem=strict
# ReadWritePaths=/data

[Install]
WantedBy=multi-user.target
```

### 3.4 构建验证

```bash
bitbake temperature-monitor                 # 单独构建这个包
# 检查打包结果：
ls tmp/work/*/temperature-monitor/1.0/packages-split/temperature-monitor/
# 应看到 usr/bin/temperature_monitor、etc/…、usr/lib/systemd/system/…

# 加进镜像（local.conf）：IMAGE_INSTALL:append = " temperature-monitor"
bitbake core-image-minimal
runqemu qemuarm64 nographic
# 板上验证：
systemctl status temperature-monitor
journalctl -u temperature-monitor -f
```

**原理点（面试可讲）**：`inherit systemd` 后，`SYSTEMD_SERVICE` 的 enable 并不是在目标板上执行 `systemctl enable`，而是构建期由 `pkg_postinst` 脚本调用 `systemctl --root=${D} enable`（离线模式），本质就是在 rootfs 里预创建 `/etc/systemd/system/multi-user.target.wants/temperature-monitor.service` 符号链接。理解这一点，"enable 到底做了什么"（6.3 节）就通了。

### 3.5 常见坑与排错表

| 坑 | 现象 | 原因与解法 |
|----|------|-----------|
| `No GNU_HASH in the ELF binary` | do_package_qa 报错 | 链接时没吃到 Yocto 的 `LDFLAGS`（含 `-Wl,--hash-style=gnu`）；像上面那样把 LDFLAGS 传进链接命令 |
| `Files/directories were installed but not shipped` | QA 报错 installed-vs-shipped | do_install 装了文件但 FILES 没声明；补 `FILES:${PN} +=` 或删除多余安装 |
| service 没被 enable | 开机不自启 | 忘了 `inherit systemd`，或 `SYSTEMD_SERVICE` 文件名与实际安装的不一致；另确认镜像 DISTRO_FEATURES 含 systemd |
| host 污染 | 报 `-Werror=implicit-function-declaration` 或链到主机库 | do_compile 里绕过了 `${CC}` 直接用 gcc；一切编译器/工具从环境变量取 |
| do_install 用 cp 不用 install | 目标上权限/属主错乱 | 统一用 `install -m` 明确权限；rootfs 打包时属主会规范为 root |
| 改了 files/ 下源码不重编 | 旧二进制 | 本地文件哈希会重算，但若只改了目录内文件且用旧版 fetcher 可能漏检；`bitbake -c cleansstate` 兜底 |

---

## 四、自建 layer 与 bbappend 机制

### 4.1 创建并启用自己的 layer

原则：**公司/项目的所有定制永远放自己的 layer，绝不改 poky 和第三方 layer 的文件**——否则升级 Yocto 版本时寸步难行。

```bash
# 在 build 目录里执行（工具会自动生成骨架）
bitbake-layers create-layer ../meta-mycompany
bitbake-layers add-layer    ../meta-mycompany   # 写入 conf/bblayers.conf
bitbake-layers show-layers                      # 确认优先级
```

生成的骨架与 `layer.conf` 逐行解读：

```text
meta-mycompany/
├── conf/layer.conf
├── COPYING.MIT
├── README
└── recipes-example/example/example_0.1.bb
```

```bitbake
# conf/layer.conf —— layer 的"自我介绍"
BBPATH .= ":${LAYERDIR}"                  # 让 bitbake 能找到本层的 conf/classes
BBFILES += "${LAYERDIR}/recipes-*/*/*.bb \
            ${LAYERDIR}/recipes-*/*/*.bbappend"   # 本层提供哪些 recipe（glob）
BBFILE_COLLECTIONS += "mycompany"         # 层的标识名
BBFILE_PATTERN_mycompany = "^${LAYERDIR}/" # 哪些文件属于本层
BBFILE_PRIORITY_mycompany = "6"           # 优先级：同名 recipe 冲突时数字大的赢
LAYERSERIES_COMPAT_mycompany = "scarthgap" # 声明兼容的 Yocto 版本，不匹配直接报错
```

### 4.2 bbappend：不动别人的源文件改别人的 recipe（面试高频）

`.bbappend` 文件与目标 recipe **同名同版本**（版本可用 `%` 通配），放在自己 layer 里，bitbake 解析完原 `.bb` 后**把 bbappend 的内容追加解析**，效果等于"打补丁式继承"。

典型场景一：给 busybox 加一个自己的配置片段：

```text
meta-mycompany/recipes-core/busybox/
├── busybox_%.bbappend          # % 匹配任意版本，Yocto 升级不用改文件名
└── files/mycompany.cfg         # defconfig 片段：CONFIG_TELNETD=y 之类
```

```bitbake
# busybox_%.bbappend
# 关键行：把"本 bbappend 所在目录/files"插到文件搜索路径最前面。
# 必须用 := 立即展开（THISDIR 在解析本文件时才正确），必须 prepend（优先命中我的文件）
FILESEXTRAPATHS:prepend := "${THISDIR}/files:"

# busybox 的 recipe 会自动合并 SRC_URI 里的 .cfg 片段
SRC_URI += "file://mycompany.cfg"
```

典型场景二：给第三方包打补丁：

```bitbake
# dropbear_%.bbappend
FILESEXTRAPATHS:prepend := "${THISDIR}/files:"
SRC_URI += "file://0001-fix-port-config.patch"   # do_patch 自动应用
```

**原理**：`FILESEXTRAPATHS` 影响 `file://` 的搜索链 `FILESPATH`。同名文件先搜到谁用谁，所以你甚至可以**用同名文件覆盖**原 recipe 的某个源文件（比如替换默认配置文件），完全不碰原 layer。

其他常见 bbappend 用途：改 `EXTRA_OECONF` 编译选项、内核 recipe 的 `linux-yocto_%.bbappend` 加 defconfig 片段和 dts、改 `SYSTEMD_AUTO_ENABLE`。

### 4.3 常见坑与排错表

| 坑 | 现象 | 原因与解法 |
|----|------|-----------|
| bbappend 没生效 | 构建无变化、无报错 | 文件名/版本与目标 recipe 对不上（宁可用 `%`）；`bitbake-layers show-appends` 确认挂上了 |
| FILESEXTRAPATHS 用了 `+=` | 补丁/文件找不到 | 必须 `:prepend :=`，`+=` 追加到搜索链尾部且 THISDIR 展开时机不对 |
| LAYERSERIES_COMPAT 不匹配 | 升级 Yocto 后层被拒载 | 确认层真的兼容后更新该变量；第三方层升级到对应分支 |
| 两个 layer 提供同名 recipe | 用了预期外的版本 | 看 `BBFILE_PRIORITY`；用 `PREFERRED_VERSION_<pkg>` 显式指定 |
| 在 local.conf 堆产品配置 | 换机器构建结果不一致 | local.conf 只放个人偏好；产品配置进自己 layer 的 distro/machine conf |

---

## 五、devtool 快速迭代与 SDK 交付

### 5.1 devtool：解决"改一行代码等十分钟"的问题

直接 bitbake 迭代应用代码太慢（fetch/unpack/sstate 全链路）。`devtool` 把源码抽到独立 **workspace**，用 git 管理改动，编译产物可直接推到板子：

```bash
# 把已有 recipe 的源码抽出来（会自动创建 workspace layer 并生成临时 bbappend）
devtool modify temperature-monitor
# 源码出现在 build/workspace/sources/temperature-monitor/，是个 git 仓库

vim workspace/sources/temperature-monitor/src/main.c    # 随便改
devtool build temperature-monitor                       # 增量编译，秒级~分钟级

# 直接部署到正在运行的板子（scp 机制，板上要有 ssh）
devtool deploy-target temperature-monitor root@192.168.1.100
# 撤销部署：devtool undeploy-target

# 改完收尾：把改动固化成补丁写回自己的 layer，并清理 workspace
devtool finish temperature-monitor ../meta-mycompany
```

从零创建 recipe 也可以 `devtool add <name> <源码路径或git URL>`，它会猜构建系统（Makefile/CMake/autotools）生成 recipe 草稿，再 `devtool edit-recipe` 修。

### 5.2 SDK：把交叉开发环境交付给应用同事

应用开发同事不需要跑 Yocto，只需要一个**和目标系统完全一致的交叉工具链 + sysroot**：

```bash
bitbake core-image-minimal -c populate_sdk
# 产物：tmp/deploy/sdk/poky-glibc-x86_64-core-image-minimal-cortexa57-*.sh
# 这是个自解压安装包，发给同事即可
```

同事机器上：

```bash
sh poky-glibc-x86_64-core-image-minimal-*.sh    # 默认装到 /opt/poky/<version>
source /opt/poky/5.0/environment-setup-cortexa57-poky-linux
# 之后 $CC/$CFLAGS/$SYSROOT 全部就位：
$CC hello.c -o hello        # 交叉编译，自动带 --sysroot
echo $CC   # aarch64-poky-linux-gcc -mcpu=cortex-a57 --sysroot=/opt/poky/...
```

关键理解：**SDK 的 sysroot 是按镜像内容生成的**——镜像里装了哪些库（含开发头文件包），SDK 里就有什么。想让 SDK 带某库的头文件：`TOOLCHAIN_TARGET_TASK:append = " libgpiod-dev"`。另有**扩展 SDK（eSDK，`populate_sdk_ext`）**，内嵌 devtool，可让应用同事自己把程序做成 recipe，体积大得多，按需选用。

### 5.3 常见坑与排错表

| 坑 | 现象 | 原因与解法 |
|----|------|-----------|
| devtool modify 后忘了 finish | 正式构建一直用 workspace 里的旧改动 | workspace 的 bbappend 优先级极高；用 `devtool status` 检查，收尾必 finish 或 reset |
| deploy-target 后 systemd 服务没换 | 行为没变化 | 二进制被替换但进程还是旧的：`systemctl restart` 一下 |
| SDK 里缺头文件 | 同事编译报 header not found | 镜像里没装对应 `-dev` 包；`TOOLCHAIN_TARGET_TASK` 补 |
| 用 SDK 编译的程序在板上崩 | GLIBC 版本不匹配 | SDK 和镜像必须同一次构建/同一版本发布，不能混用不同版本 |

---

## 六、systemd 深入

前置：`rootfs_build.md` 讲过 BusyBox init 的 inittab 模型。systemd 的差异是**并行启动 + 依赖图驱动 + 统一管控（cgroup）**。以下只讲面试和实战会深挖的部分。

### 6.1 unit 依赖：After/Requires/Wants 的精确语义（面试高频）

最容易答错的一题：**`Requires` 不隐含启动顺序，`After` 不隐含依赖拉起**。两组概念是正交的：

| 指令 | 类别 | 语义 |
|------|------|------|
| `After=B` / `Before=B` | **顺序** | 仅约束启动先后：B 启动完成后我才启动。**不会**导致 B 被拉起 |
| `Wants=B` | **依赖（弱）** | 启动我时把 B 一起拉起；B 失败/不存在，我照常启动 |
| `Requires=B` | **依赖（强）** | 启动我时拉起 B；B **启动失败**则我不启动；B 后来被显式 stop，我也被 stop |
| `BindsTo=B` | **依赖（更强）** | 在 Requires 基础上：B 任何原因消失（如设备拔出、进程退出）我立即被 stop。常配合 device unit |
| `Conflicts=B` | 互斥 | 我启动时 B 被停止 |

推论（必须能脱口而出）：

- 只写 `Requires=B` 不写 `After=B`：两者**并行启动**，我可能在 B 就绪前就跑起来了——所以实践中 `Requires` 几乎总是和 `After` 成对出现。
- 大多数场景推荐 `Wants= + After=`（弱依赖 + 定序），系统更健壮：依赖挂了不至于连锁瘫痪。`systemctl enable` 生成的 `.wants/` 目录就是 Wants 的文件系统表达。
- `network.target` vs `network-online.target`：前者只表示网络管理栈启动了（**不保证有 IP**）；要等真正联网需 `After=network-online.target` + `Wants=network-online.target`，且系统里要 enable 对应的 wait-online 服务。这是"我的服务开机第一次总是连不上服务器"的头号原因。

### 6.2 Type= 与就绪通知：sd_notify 的裸实现

`Type=` 决定 systemd 认为服务"启动完成"的时刻——影响所有 `After=` 我的单元何时放行：

| Type | 就绪时刻 | 适用 |
|------|---------|------|
| `simple` | fork 出主进程即算就绪（其实还没初始化完！） | 默认，依赖方对我的就绪时机不敏感时 |
| `exec` | exec() 成功执行到新程序才算 | 比 simple 严谨，能发现二进制不存在 |
| `forking` | 父进程退出后（传统守护进程双 fork 模型） | 老式 daemon，需配 `PIDFile=` |
| `notify` | 进程主动发 `READY=1` 通知 | **最精确**，自己写的服务推荐 |
| `oneshot` | 主进程退出后 | 一次性任务，常配 `RemainAfterExit=yes` |

`Type=notify` 的通知协议本质是往 systemd 监听的 unix 数据报 socket 发一行文本，环境变量 `NOTIFY_SOCKET` 给出地址。不想链接 libsystemd 可以 30 行手工实现：

```c
/* notify_demo.c —— 手工实现 sd_notify，不依赖 libsystemd
 * 编译：aarch64-poky-linux-gcc notify_demo.c -o notify_demo
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

/* 向 systemd 发送状态字符串，如 "READY=1"、"WATCHDOG=1"、"STATUS=running" */
static int notify_systemd(const char *state)
{
    const char *path = getenv("NOTIFY_SOCKET");   /* systemd 注入的环境变量 */
    if (!path)
        return 0;   /* 不在 systemd 下（手动调试运行），静默忽略 */

    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;

    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    strncpy(sa.sun_path, path, sizeof(sa.sun_path) - 1);
    if (sa.sun_path[0] == '@')          /* '@' 开头表示抽象命名空间 socket */
        sa.sun_path[0] = '\0';

    ssize_t n = sendto(fd, state, strlen(state), 0,
                       (struct sockaddr *)&sa, sizeof(sa));
    close(fd);
    return (n >= 0) ? 0 : -1;
}

int main(void)
{
    /* ……真实服务在这里完成全部初始化：打开设备、加载配置、bind 端口…… */
    sleep(2);   /* 模拟耗时初始化 */

    notify_systemd("READY=1");          /* 此刻依赖我的单元才被放行 */

    for (;;) {
        notify_systemd("WATCHDOG=1");   /* 配合 WatchdogSec=10 喂软件看门狗：
                                           超时不喂，systemd 按 Restart= 策略处理 */
        sleep(4);
        /* ……业务主循环…… */
    }
    return 0;
}
```

对应 unit 关键行：`Type=notify`、`WatchdogSec=10`、`Restart=on-failure`。这套"就绪通知 + 进程级看门狗"是嵌入式服务高可用的标准做法，比自己写 while+fork 守护脚本干净得多。

### 6.3 target 与 enable 的本质

- **target 不是 runlevel 的换皮，而是"同步点/分组单元"**：本身无进程，只靠依赖把一批 unit 聚在一起。`multi-user.target` ≈ runlevel 3，`graphical.target` ≈ runlevel 5，开机终点由 `default.target` 符号链接决定。
- **`systemctl enable foo` 的本质**：读取 unit 的 `[Install]` 段，在 `WantedBy=` 指向的 target 的 `.wants/` 目录里创建符号链接：

```text
/etc/systemd/system/multi-user.target.wants/foo.service -> /usr/lib/systemd/system/foo.service
```

  没有任何数据库——所以 Yocto 构建期能离线 enable（3.4 节），所以只读 rootfs 上 enable 会失败（链接建不进只读 /etc，需构建期做好）。
- 自定义 target 用于业务分组：比如 `factory-test.target`，产测模式 `systemctl isolate factory-test.target` 一键切换整套服务组合。

### 6.4 模板 unit：一份文件服务 N 个实例

文件名带 `@` 即模板：`sensor@.service` 可实例化为 `sensor@i2c1.service`、`sensor@i2c2.service`，`%i` 展开为实例名：

```ini
# /etc/systemd/system/sensor@.service
[Unit]
Description=Sensor daemon on bus %i        ; %i = 转义后的实例名, %I = 原始串
After=dev-%i.device                        ; 可以按实例挂设备依赖

[Service]
ExecStart=/usr/bin/sensord --bus /dev/%i   ; sensor@i2c-1 → /dev/i2c-1
Restart=on-failure

[Install]
WantedBy=multi-user.target
```

```bash
systemctl start sensor@i2c-1.service sensor@i2c-2.service
systemctl enable sensor@i2c-1.service
```

系统自带的 `serial-getty@ttyS0.service` 就是这个机制——一份 getty 模板服务所有串口。

### 6.5 journald：配置与持久化

journald 收集所有服务的 stdout/stderr + syslog + 内核日志，**二进制索引存储**。嵌入式关键配置 `/etc/systemd/journald.conf`：

```ini
[Journal]
# volatile: 只存 /run/log/journal（内存，掉电丢）—— 默认行为之一
# persistent: 存 /var/log/journal（落盘）
# auto: /var/log/journal 目录存在就落盘，不存在就内存 —— 出厂默认
Storage=persistent
SystemMaxUse=64M          # 落盘日志总量上限（防写爆 flash！）
RuntimeMaxUse=16M         # 内存日志上限
MaxRetentionSec=1month
# 嵌入式常见取舍：eMMC/NAND 寿命敏感的产品保持 volatile，
# 崩溃日志用单独机制（pstore/ramoops 或关键日志另写 /data）
```

`Storage=auto` 时想开持久化只需：`mkdir -p /var/log/journal && systemctl restart systemd-journald`。

高频查询命令：

```bash
journalctl -u temperature-monitor -f        # 跟踪某服务
journalctl -b -1 -p err                     # 上一次启动的所有错误级日志（查重启原因神器）
journalctl --since "10 min ago" -k          # 近 10 分钟内核日志
journalctl --disk-usage && journalctl --vacuum-size=32M   # 查看/收缩占用
```

### 6.6 启动耗时分析：systemd-analyze

```bash
systemd-analyze                 # 总览：firmware + loader + kernel + userspace 各段耗时
systemd-analyze blame           # 每个 unit 的启动耗时排序（注意：并行的，不能直接加总）
systemd-analyze critical-chain  # 关键路径：真正卡住启动终点的依赖链（比 blame 有用）
systemd-analyze plot > boot.svg # 甘特图，拷回 PC 看，一眼看出谁在串行等谁
systemd-analyze verify foo.service   # 语法检查 unit 文件
```

优化套路：critical-chain 找到长尾 → 该服务改 `Type=notify` 提前放行依赖方 / 改 Wants 弱化依赖 / 延后启动（`systemd-analyze` 看到的 device 等待多半是驱动 probe 慢，回到内核侧优化）。

### 6.7 常见坑与排错表

| 坑 | 现象 | 原因与解法 |
|----|------|-----------|
| 只写 Requires 没写 After | 偶发启动竞态，重启几次好一次 | Requires 不定序！配对写 `After=` |
| After=network.target 但网络没好 | 开机首次连接失败 | 换 `network-online.target` + Wants，并确认 wait-online 服务启用 |
| 改了 unit 文件不生效 | 行为照旧 | 忘了 `systemctl daemon-reload`；systemd 缓存了解析结果 |
| Type=forking 无 PIDFile | 启动卡 90 秒超时 | systemd 猜不到主进程；补 `PIDFile=` 或干脆别 fork 用 simple/notify |
| 日志写爆 flash | eMMC 掉寿命/分区满 | `SystemMaxUse=` 限额，或 Storage=volatile + 关键日志另落 /data |
| 服务在 shell 里跑正常，systemd 下失败 | 环境不同 | systemd 无登录 shell 环境：PATH 精简、无 HOME、cwd=/；unit 里显式 `Environment=`、用绝对路径 |
| enable 报 read-only file system | 只读 rootfs | enable 本质是往 /etc 写符号链接；构建期预置（SYSTEMD_AUTO_ENABLE）或把 /etc 放 overlay |

---

## 七、udev 规则

### 7.1 机制回顾（衔接驱动框架知识）

字符设备驱动里 `device_create()` 之后 `/dev` 下"自动"出现节点，链条是：**驱动注册设备 → 内核通过 netlink 广播 uevent（含 ACTION/SUBSYSTEM/MAJOR/MINOR 等键值对）→ 用户态 udevd 收到后查规则库 → devtmpfs 里节点已由内核创建，udev 负责改名/改权限/建符号链接/执行动作**。BusyBox 系统里的 mdev 和 systemd 体系里的 systemd-udevd 是同一角色的不同实现。

规则文件：`/etc/udev/rules.d/`（本地，优先）与 `/usr/lib/udev/rules.d/`（发行版），按文件名字典序解析，习惯用数字前缀控制顺序（如 `99-local.rules`）。**同名文件 /etc 覆盖 /usr/lib**——又是"不改原文件"的覆盖机制。

### 7.2 语法：匹配键与赋值键

一条规则 = 若干匹配条件 + 若干赋值动作，逗号分隔，全部匹配才执行赋值：

```text
匹配运算符：==（等于） !=（不等）        通配：* ? [0-9]
赋值运算符：=（覆盖） +=（追加，用于 SYMLINK/RUN 等列表） :=（终值，禁止后续规则再改）
```

| 常用匹配键 | 含义 |
|-----------|------|
| `ACTION` | "add" / "remove" / "change" |
| `KERNEL` | 内核设备名（如 `ttyUSB*`、`sda1`） |
| `SUBSYSTEM` | 子系统（tty、block、usb、hidraw…） |
| `ATTR{file}` | **本设备** sysfs 属性 |
| `ATTRS{file}` / `KERNELS` / `DRIVERS` | **沿父设备链向上**匹配的属性/设备名/驱动名 |
| `ENV{KEY}` | uevent 环境变量 |

| 常用赋值键 | 含义 |
|-----------|------|
| `NAME` | 设备节点名（现代 udev 仅网卡等少数可改名；devtmpfs 节点名由内核定） |
| `SYMLINK+=` | 追加一个符号链接（固定命名的正解） |
| `MODE` / `GROUP` / `OWNER` | 节点权限/属组/属主 |
| `RUN+=` | 事件处理时执行程序（**短任务**！见 7.4） |
| `ENV{K}="v"` / `TAG+="systemd"` | 设置属性 / 打标签 |

**关键陷阱（面试高频）**：一条规则里的所有 `ATTRS{}`/`KERNELS`/`DRIVERS` 必须能在**同一个父设备**上全部匹配成功——udev 沿父链逐级尝试，每一级要么全中要么换下一级，不能"idVendor 匹配 USB 层、另一个 ATTRS 匹配 PCI 层"混搭。写规则前先用 `udevadm info -a` 看清楚各级父设备各有哪些属性。

### 7.3 任务一：USB 串口固定命名

问题：两个 USB 转串口设备，插入顺序不同 `ttyUSB0/1` 会互换，应用没法写死路径。解法：按 VID/PID/序列号建稳定符号链接：

```bash
# 第一步：侦察。找出可用于区分的属性
udevadm info -a -n /dev/ttyUSB0 | less
#   looking at parent device '...ttyUSB0...':  KERNELS=="ttyUSB0"
#   looking at parent device '...1-1.2 (usb)': ATTRS{idVendor}=="10c4"
#                                             ATTRS{idProduct}=="ea60"
#                                             ATTRS{serial}=="A5001234"
```

```text
# /etc/udev/rules.d/99-serial-names.rules

# 按序列号区分两个同型号 CP2102（推荐：唯一且稳定）
SUBSYSTEM=="tty", ATTRS{idVendor}=="10c4", ATTRS{idProduct}=="ea60", \
    ATTRS{serial}=="A5001234", SYMLINK+="ttySENSOR", MODE="0660", GROUP="dialout"

SUBSYSTEM=="tty", ATTRS{idVendor}=="10c4", ATTRS{idProduct}=="ea60", \
    ATTRS{serial}=="A5005678", SYMLINK+="ttyGPS"

# 没有序列号的廉价芯片（如部分 CH340）：退而求其次用物理插口路径
# KERNELS=="1-1.2" 表示"根 hub 1 号口下的 hub 的 2 号口"，换口就失效但不换口稳定
SUBSYSTEM=="tty", KERNELS=="1-1.2", ATTRS{idVendor}=="1a86", SYMLINK+="ttyDOOR"
```

```bash
udevadm control --reload            # 规则热加载（改规则后必做）
udevadm trigger --subsystem-match=tty   # 对已插着的设备重放事件
ls -l /dev/ttySENSOR                # -> ttyUSB0
```

应用统一打开 `/dev/ttySENSOR`，与插入顺序解耦。

### 7.4 任务二：热插拔执行动作（RUN 的正确姿势）

```text
# U 盘插入自动挂载示意（仅示意——量产更推荐 systemd-mount 或 udisks）
ACTION=="add", SUBSYSTEM=="block", ENV{ID_FS_USAGE}=="filesystem", \
    KERNEL=="sd[a-z][0-9]", RUN+="/usr/bin/systemd-mount --no-block $devnode /media/usb"

ACTION=="remove", SUBSYSTEM=="block", KERNEL=="sd[a-z][0-9]", \
    RUN+="/usr/bin/systemd-umount /media/usb"
```

**RUN 的硬限制（面试点）**：RUN 里的进程运行在 udev 的事件处理上下文，**超时（默认约 180 秒，实际应视为"必须瞬间完成"）会被杀死，且不该做挂载/长任务**——udevd 的私有 mount namespace 里挂载对系统不可见（新版本 systemd-udevd）。长任务的标准做法是**转交 systemd**：

```text
# 设备出现时拉起一个服务，而不是在 RUN 里干活
ACTION=="add", SUBSYSTEM=="tty", ATTRS{idVendor}=="10c4", TAG+="systemd", \
    ENV{SYSTEMD_WANTS}+="sensor-attach@%k.service"
# %k = 内核设备名。配合 6.4 节的模板 unit sensor-attach@.service 完成长逻辑
```

### 7.5 任务三：设备权限（免 root 访问硬件）

```text
# 让 app 组直接读写 GPIO / I2C / hidraw，应用进程不必跑 root
SUBSYSTEM=="gpio",   GROUP="gpio",  MODE="0660"
KERNEL=="i2c-[0-9]*", GROUP="i2c",  MODE="0660"
KERNEL=="hidraw*",   ATTRS{idVendor}=="04d8", GROUP="app", MODE="0660"
```

配合 unit 里 `User=monitor` + `SupplementaryGroups=i2c gpio`，实现最小权限运行——安全审计常见要求。

### 7.6 调试三板斧

```bash
# 1) info：看设备的全部属性和可匹配的父链（写规则前必看）
udevadm info -a -n /dev/ttyUSB0
udevadm info -q all -n /dev/ttyUSB0     # 查看 ENV 键值（ID_SERIAL 等）

# 2) monitor：实时观察热插拔事件流。KERNEL 行=内核 uevent，UDEV 行=udev 处理完成
udevadm monitor --property --subsystem-match=tty

# 3) test：对某设备干跑规则匹配，打印哪条规则命中、SYMLINK/MODE 结果（不真执行 RUN）
udevadm test /sys/class/tty/ttyUSB0 2>&1 | less

udevadm control --log-level=debug       # 临时提高 udevd 日志级别，journalctl -u systemd-udevd 看
```

### 7.7 常见坑与排错表

| 坑 | 现象 | 原因与解法 |
|----|------|-----------|
| ATTR 和 ATTRS 混淆 | 规则死活不匹配 | ATTR 只查本设备，ATTRS 沿父链查；`udevadm info -a` 看属性到底在哪一级 |
| 多个 ATTRS 跨父级混搭 | 不匹配 | 一条规则的所有 ATTRS 必须同一父级满足；拆成 ENV 中转或分两条规则 |
| 改规则后不生效 | 旧行为 | `udevadm control --reload` + `udevadm trigger`；规则只在事件发生时应用 |
| RUN 里做挂载 | 挂载"成功"但系统里看不到 | 新版 udevd 私有 mount namespace；改用 SYSTEMD_WANTS 转交服务 |
| RUN 脚本里用了阻塞/长任务 | 脚本被杀、事件队列堵塞 | RUN 只做毫秒级动作；长逻辑交 systemd 模板服务 |
| 用 NAME= 改串口名 | 不生效并告警 | 现代 udev 不允许改内核节点名（网卡除外）；用 SYMLINK |
| 规则文件权限/扩展名不对 | 被忽略 | 必须 `.rules` 结尾；确认放在 rules.d 目录 |

---

## 八、initramfs

### 8.1 是什么：内核内嵌的"临时用户态"

initramfs 是一个 **cpio 归档**（通常 gzip 压缩），内核启动早期把它解开到一个内存文件系统（ramfs/tmpfs）作为**最初的根**，然后执行其中的 `/init`（注意：不是 `/sbin/init`，路径是硬编码的 `/init`）。它与老的 initrd 的区别：initrd 是一个**块设备镜像**（要文件系统驱动、要 ram 盘），initramfs 直接解包进页缓存，更简单——现代内核只用 initramfs。

与 rootfs 的关系一句话：**initramfs 是"为了挂上真正 rootfs 而存在的过渡根"**。它的 `/init` 完成准备工作后，用 `switch_root` 切换到真实根文件系统，把控制权交给真正的 `/sbin/init`（systemd）。`switch_root` 会删除 ramfs 里的全部文件释放内存、把新根 move-mount 到 `/`、chroot 并 exec 新 init——这也是为什么它必须以 PID 1 运行。

### 8.2 什么时候需要（以及什么时候不需要）

**不需要**：root 设备的驱动（eMMC/SD 控制器、文件系统）都编进内核（`=y`），`root=` 直接指向分区——`rootfs_build.md` 里的做法，内核直接挂根，没 initramfs 什么事。嵌入式量产系统大多数属于这种。

**需要**的典型场景：

1. 挂根之前要跑**用户态逻辑**：解密 rootfs（LUKS）、组装 LVM/RAID、**A/B 槽选择与回滚判断**、rootfs 完整性校验（dm-verity）。
2. root 所需驱动是**模块**不想编进内核（通用发行版内核的做法，嵌入式少见）。
3. **恢复模式**：正常 rootfs 挂不上时，initramfs 里留一个应急 shell / 恢复升级入口。
4. **只读 rootfs + overlayfs**：在切根之前把 overlay 叠好（见 9.5，这是嵌入式最常用的理由）。

### 8.3 手工做一个最小 initramfs（衔接 BusyBox 功底）

```bash
mkdir -p initramfs/{bin,dev,proc,sys,mnt/root}
cp busybox-static initramfs/bin/busybox          # 静态 BusyBox
ln -s busybox initramfs/bin/sh

cat > initramfs/init << 'EOF'
#!/bin/sh
# /init —— initramfs 的入口，PID 1
mount -t proc     none /proc
mount -t sysfs    none /sys
mount -t devtmpfs none /dev

# 等待 root 设备就绪（驱动 probe 是异步的，这里简单轮询）
for i in $(seq 1 50); do
    [ -b /dev/mmcblk0p2 ] && break
    sleep 0.1
done

mount -o ro /dev/mmcblk0p2 /mnt/root || exec sh   # 挂不上就丢一个应急 shell

# 清理并切根：switch_root 删除 ramfs 内容、把新根挪到 /、exec 真正的 init
exec switch_root /mnt/root /sbin/init
EOF
chmod +x initramfs/init

# 打包：newc 格式 cpio + gzip（内核只认 newc）
cd initramfs
find . | cpio -o -H newc | gzip > ../initramfs.cpio.gz
```

交给内核的两种方式：

- **外部**：bootloader 加载到内存，`booti <kernel> <initramfs地址:大小> <dtb>`；
- **内嵌**：内核配置 `CONFIG_INITRAMFS_SOURCE="/path/to/initramfs"` 直接打进 Image（升级内核即升级 initramfs，A/B 方案里常用，见第九章）。

Yocto 里对应 `INITRAMFS_IMAGE = "core-image-minimal-initramfs"` + `INITRAMFS_IMAGE_BUNDLE = "1"`（内嵌）。

### 8.4 常见坑与排错表

| 坑 | 现象 | 原因与解法 |
|----|------|-----------|
| 入口写成 /sbin/init | 内核 panic: no init found（但文件明明在） | initramfs 的入口硬编码为 `/init`；rdinit= 参数可改 |
| cpio 格式不对 | 内核报 "junk in compressed archive" | 必须 `-H newc`；确认打包时在 initramfs 目录内（路径要相对） |
| /init 不是静态或缺解释器 | 立即 panic | BusyBox 用静态编译；脚本首行解释器必须存在 |
| 设备还没 probe 就去挂载 | 偶发挂载失败，加打印又好了 | 驱动异步 probe；轮询等待设备节点或用 `rootwait` 思路 |
| switch_root 报 not the root fs | 切根失败 | switch_root 必须 PID 1 执行（用 exec），且当前根须是 ramfs/tmpfs |
| initramfs 太大启动慢 | 启动时间涨 | 只放 busybox + 必要工具；模块按需拷贝，别整包 |

---

## 九、OTA 与 A/B 分区升级

`rootfs_build.md` 结尾提到"产品阶段考虑 OTA、A/B 分区"。这一章给出完整方案设计——这是嵌入式 Linux 面试的压轴题：**"你们的 OTA 怎么做的？升级到一半断电会怎样？"**

### 9.1 设计目标与总体布局

OTA 的第一性原则：**任何时刻断电，设备都必须能启动到一个可用系统**。推论：不能原地覆写正在运行的系统 → 双份系统分区（A/B），写非活动槽，切换靠 bootloader 的一个"原子标志位"。

```text
eMMC 分区布局：
┌─────────────┬──────────┬────────────┬────────────┬────────────┬──────────┐
│ bootloader  │ U-Boot   │  A 槽       │  B 槽       │   data     │ (recovery│
│ (BL2/ATF等) │ env ×2   │ kernel+dtb  │ kernel+dtb  │  ext4 可写  │  可选)   │
│             │ 冗余双份  │ rootfs(RO)  │ rootfs(RO)  │  用户数据   │          │
└─────────────┴──────────┴────────────┴────────────┴────────────┴──────────┘
```

要点逐条讲清"为什么"：

- **kernel 跟 rootfs 同槽绑定**：内核和用户态版本必须一致回滚，分开升级会出现"新内核+旧 rootfs"的未验证组合。initramfs 内嵌进内核一起走（8.3）。
- **rootfs 用只读 squashfs**：镜像级校验和（升级时全镜像 hash 一次即可）、防篡改、断电不损坏；可写需求全部推到 data 分区（9.5）。
- **data 分区独立且不参与 A/B**：用户配置、日志、证书跨升级保留。代价是**配置兼容性由应用负责**（新版本要能读旧配置；回滚后旧版本要能容忍新配置——常用"配置带版本号+向前兼容解析"解决）。
- **U-Boot env 冗余双份**（`CONFIG_SYSTEM_REDUNDAND_ENVIRONMENT`）：env 写入本身也要断电安全——env 是整个方案里唯一被"原地改写"的数据，双副本+计数器保证至少一份有效。

### 9.2 升级与回滚状态机

```text
正常运行(A)                     
   │ 收到升级包
   ▼
下载+校验签名 ──失败──► 丢弃，仍在 A（下载区在 data，写坏无影响）
   │ 通过
   ▼
写入 B 槽（dd/流式写 squashfs + kernel）
   │ 写完后回读校验 hash ──失败──► 重写或放弃，仍在 A
   ▼
设置 env：boot_order=B A；upgrade_available=1；bootcount=0
   │ reboot
   ▼
U-Boot：bootcount++ ；bootcount ≤ bootlimit ? 启动 B : 切回 A（回滚！）
   │ B 启动成功
   ▼
应用层健康检查（服务全起、能连云、自检通过）
   │ 通过                                 │ 不通过 / 挂死
   ▼                                     ▼
标记成功：upgrade_available=0            不标记 → 重启后 bootcount 超限
（bootcount 停用，B 成为正式系统）          → U-Boot 自动回滚到 A
```

两个关键设计（面试必答）：

1. **"成功"必须由应用层确认，而不是"能起来就算成功"**——内核能启动但业务连不上云也是失败，所以确认点放在健康检查之后，由应用调用（如 `fw_setenv upgrade_available 0`）。
2. **回滚是 bootloader 自动的，不依赖坏系统配合**——坏系统可能根本起不来，所以计数和判断必须在 U-Boot 里做（`CONFIG_BOOTCOUNT_LIMIT`，计数器存在 RTC 寄存器/env/专用存储）。

U-Boot 侧核心逻辑（env 脚本示意）：

```bash
# U-Boot 环境变量（简化示意，RAUC/SWUpdate 有各自现成脚本）
setenv bootlimit 3
setenv bootcmd '
  if test "${upgrade_available}" = 1 && test ${bootcount} -gt ${bootlimit}; then
      echo "!!! new slot failed ${bootcount} times, rolling back";
      run swap_slots; setenv upgrade_available 0; saveenv;
  fi;
  run boot_current_slot'
# boot_current_slot 按 slot 变量选择分区加载 kernel，并拼 bootargs：
#   root=/dev/mmcblk0p2(A) 或 p3(B) rootfstype=squashfs ro
```

升级客户端（设备端 agent）职责：下载（支持断点续传）、验签（x.509/RSA，公钥固化在 rootfs）、写槽、操作 env（`libubootenv` 的 `fw_setenv/fw_printenv`）、健康上报。这部分自研工作量不小——所以有 RAUC/SWUpdate。

### 9.3 RAUC vs SWUpdate（两大主流开源方案）

两者都解决"9.2 的状态机别自己造轮子"，理念有差异：

| 维度 | RAUC | SWUpdate |
|------|------|----------|
| 更新包格式 | **bundle**：squashfs 容器 + manifest + **强制 x.509 签名**（无签名玩不转，安全是硬约束） | **.swu**：cpio 包 + `sw-description` 描述文件（libconfig/JSON），签名可选配置 |
| 系统模型 | `system.conf` 显式声明 **slot** 拓扑（A/B 槽、槽类型、设备路径），框架强约束 | handler 机制：raw/ubivol/rdiff/lua 等处理器，怎么写盘自己描述，更自由 |
| bootloader 对接 | 内置 backend：U-Boot/GRUB/Barebox/EFI，槽状态管理是框架核心 | 提供 U-Boot/GRUB 集成，切换逻辑更多留给集成者 |
| 部署服务端 | 常配 hawkBit；D-Bus API 给自研 agent | **内置 Web 界面**（本地浏览器推包）+ suricatta 模块对接 hawkBit |
| 流式安装 | 支持（新版本，含自适应差分 casync/desync） | 支持流式写入，不落盘中转（对小 flash 友好） |
| 单/双拷贝 | 以 A/B 双拷贝为中心 | 双拷贝、单拷贝+recovery 内核、UBI 等模式都常见 |
| Yocto 集成 | meta-rauc | meta-swupdate |
| 气质 | "约束多但安全默认值好"，德系严谨（Pengutronix） | "工具箱"，场景适配面广（Denx） |

选型口径：标准 A/B + 强签名合规诉求 → RAUC 更省心；异构介质（NAND/UBI）、需要本地网页升级入口、非典型分区方案 → SWUpdate 更灵活。**两者都只做"安装与切换"，下载调度/灰度发布要配 hawkBit 之类的服务端。**

RAUC 最小配置感受一下（体会"声明式槽模型"）：

```ini
# /etc/rauc/system.conf（设备端）
[system]
compatible=myboard-v1          ; 与 bundle 匹配校验，防刷错机型
bootloader=uboot               ; 槽切换走 U-Boot env 脚本

[slot.rootfs.0]
device=/dev/mmcblk0p2
type=ext4                      ; squashfs 用 type=raw 整镜像写入
bootname=A                     ; 对应 U-Boot 里的槽名

[slot.rootfs.1]
device=/dev/mmcblk0p3
type=ext4
bootname=B
```

```bash
# 打 bundle（开发机）与升级（设备端）
rauc bundle --cert=cert.pem --key=key.pem bundle-dir/ update.raucb
rauc install update.raucb && reboot
rauc status --detailed        # 看槽状态：booted/good/bad
```

### 9.4 差分升级一句话

全量包大（几百 MB），蜂窝网设备伤不起。思路：块级差分（rdiff/casync 按内容分块，只传目标槽缺的块）。RAUC 的 adaptive 模式、SWUpdate 的 rdiff handler 都是现成的。代价：服务端要为"每个历史版本→新版本"生成差分或维护块存储，构建流水线复杂度上升。

### 9.5 只读 rootfs + overlayfs 可写层（完整实现）

A/B 方案的配套件：rootfs 必须只读，但总有程序想写 `/etc`（如动态生成的 machine-id、抓包工具的临时配置）。全部改造成写 /data 工作量大，**overlayfs 把"看起来可写"和"实际存哪"解耦**：

```text
overlay 挂载 = lowerdir（squashfs 只读底层）
             + upperdir（data 分区上的可写目录，存"差异"）
             + workdir （overlay 内部工作目录，必须与 upper 同文件系统）
读：upper 有就读 upper，否则读 lower
写：copy-up 到 upper 再写；删除：upper 里放 whiteout 标记文件
```

在 initramfs 的 `/init` 里叠好再切根（这就是 8.2 说的嵌入式最常用 initramfs 理由）：

```sh
#!/bin/sh
# initramfs /init —— 只读 rootfs + overlay 可写层 + 切根
mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev

# 从内核 cmdline 拿本次启动的槽（U-Boot 拼进来的 root=）
ROOTDEV=$(sed -n 's/.*root=\([^ ]*\).*/\1/p' /proc/cmdline)

mkdir -p /mnt/lower /mnt/data /mnt/newroot
mount -o ro -t squashfs ${ROOTDEV} /mnt/lower          # 只读底层
mount -t ext4 /dev/mmcblk0p4 /mnt/data                 # 共享 data 分区

# upper/work 按槽隔离也可以（回滚后不吃到新系统写的 /etc 差异）；
# 这里演示共享一份的简单形态
mkdir -p /mnt/data/overlay/upper /mnt/data/overlay/work
mount -t overlay overlay \
    -o lowerdir=/mnt/lower,upperdir=/mnt/data/overlay/upper,workdir=/mnt/data/overlay/work \
    /mnt/newroot

# 把 data 分区本体也移进新根，应用通过 /data 直接访问
mkdir -p /mnt/newroot/data
mount --move /mnt/data /mnt/newroot/data

umount /proc /sys
exec switch_root /mnt/newroot /sbin/init
```

工程取舍（面试可展开）：

- **全根 overlay**（上例）：改造成本零，但风险是"什么都写得进去"，升级后 upper 里的旧差异可能遮蔽新 rootfs 的文件（经典事故：upper 里残留旧版 `/etc/foo.conf` 盖住新版）。缓解：升级成功后清空 upper 中系统目录差异，或 upper 按槽各一份。
- **定向 overlay**：只对 `/etc`、`/var` 做 overlay（systemd 亦有 `systemd-volatile`/`OverlayFS=` 相关机制），根保持纯只读，可控性最好，量产推荐。
- squashfs 天然只读免疫断电；data 分区（ext4）开 `data=journal` 或至少默认 ordered + 应用层 fsync 纪律。

### 9.6 常见坑与排错表

| 坑 | 现象 | 原因与解法 |
|----|------|-----------|
| 升级"成功"标志打太早 | 新版本业务不可用却无法回滚 | good 标记必须在应用健康检查后由应用打，不在安装完成时 |
| env 单副本 | 小概率变砖：saveenv 时断电 env 全毁 | U-Boot 开冗余 env（双份+计数器）；fw_setenv 配置同步 |
| 内核与 rootfs 分开升级 | 回滚后组合错乱起不来 | kernel+dtb+initramfs+rootfs 作为一个槽整体升级 |
| overlay upper 残留旧文件 | 升级后行为像旧版（配置被遮蔽） | 升级成功钩子里清理 upper 的系统目录；或 upper 按槽隔离 |
| workdir 和 upperdir 不同文件系统 | overlay 挂载 EINVAL | 两者必须同一文件系统同一挂载 |
| 下载区放在 rootfs | 只读写不进/空间不够 | 下载与解包统一放 data 分区 |
| A/B 槽大小不等 | 新版本镜像写不进小槽 | 分区规划期就按"未来最大镜像×1.2"预留，双槽等大 |
| 忘做防降级 | 攻击者刷回有漏洞的旧版本 | manifest 里带版本号+单调计数器校验（anti-rollback） |

---

## 十、面试高频问答

**Q1：Poky、Yocto、OpenEmbedded、BitBake 的关系？**
Yocto 是项目，OE 是构建框架（核心元数据 OE-Core），BitBake 是任务调度引擎，Poky = BitBake + OE-Core + 参考配置打包成的参考发行版。日常 `git clone poky` 拿到的是组合体。

**Q2：bitbake 一个包时经历哪些任务？改了代码为什么有时不重编？**
fetch → unpack → patch → configure → compile → install → package → package_write。每个任务对输入做签名（taskhash），命中 sstate-cache 直接复用产物。本地源码改动如果没反映进签名就不会重编——开发期用 devtool modify，或 `-c cleansstate` 强制。

**Q3：DEPENDS 和 RDEPENDS 的区别？**
DEPENDS 是构建期依赖（把对方的 do_populate_sysroot 产物放进我的编译 sysroot，管头文件和链接库）；RDEPENDS:${PN} 是运行期依赖（装我这个包时把对方包一起装进 rootfs/feed）。只写 DEPENDS 会出现"编译过、上板缺 so"。

**Q4：bbappend 是什么机制？为什么不直接改原 recipe？**
同名 bbappend 在原 .bb 解析后追加解析，配合 FILESEXTRAPATHS:prepend 可以加补丁/换文件/改变量，原 layer 一个字节不动。直接改原文件会导致 Yocto/BSP 升级时无法合并，且违反 layer 边界。

**Q5：Requires、Wants、After 的区别？只写 Requires 不写 After 会怎样？**
After/Before 只管顺序不拉起依赖；Wants 弱拉起（失败不影响我）；Requires 强拉起（对方启动失败我不启动）。只写 Requires 两者会**并行**启动，存在依赖未就绪的竞态，所以 Requires 几乎总要配 After。

**Q6：systemctl enable 到底做了什么？只读 rootfs 上怎么办？**
读 [Install] 段，在 WantedBy 目标的 `.wants/` 目录创建符号链接，没有数据库。只读系统在构建期预置链接（Yocto 的 SYSTEMD_AUTO_ENABLE 走 `systemctl --root` 离线模式），或把 /etc 放进 overlay 可写层。

**Q7：udev 怎么实现 USB 串口固定命名？规则为什么匹配不上？**
按 idVendor/idProduct/serial 用 SYMLINK+= 建稳定链接（无 serial 的芯片用 KERNELS 物理端口路径）。匹配不上最常见原因：ATTR/ATTRS 混用，或一条规则里多个 ATTRS 不在同一父设备层级——用 `udevadm info -a` 核对，`udevadm test` 干跑验证。

**Q8：initramfs 和 rootfs 什么关系？你们为什么用/不用？**
initramfs 是解包进内存的过渡根，跑 /init 做挂根前的用户态准备（overlay 叠层、A/B 判断、解密校验），再 switch_root 到真实 rootfs。驱动全内建、根直接可挂的简单系统可以不用。

**Q9：OTA 升级到一半断电，设备会怎样？**
写的是非活动槽，活动槽未动，重启仍从旧系统起，升级失败但设备可用——这正是 A/B 的意义。唯一要额外保护的是 bootloader env 的写入（冗余双份）。追问"新系统起来了但业务坏了"：bootcount/bootlimit 自动回滚 + 应用层健康检查后才标记 good。

**Q10：只读 rootfs 下应用要写 /etc 怎么办？**
overlayfs：squashfs 做 lower，data 分区目录做 upper/work，initramfs 里叠好再切根。注意 upper 差异遮蔽新版本文件的问题，升级成功后要清理或按槽隔离 upper。

**Q11：RAUC 和 SWUpdate 怎么选？**
都覆盖"安装+槽切换+bootloader 对接"。RAUC：强制签名、声明式 slot 模型、标准 A/B 最省心；SWUpdate：handler 自由度高、内置网页升级、适合 UBI/单拷贝等非典型方案。服务端调度都常配 hawkBit。

**Q12：Yocto 和 Buildroot 你会怎么选？**
见 1.4 表。一句话版本：快速出活的单一小系统用 Buildroot；多产品线、原厂 BSP 绑定、要 license 合规和在线包管理的量产平台用 Yocto。

---

## 十一、自测题

1. `IMAGE_INSTALL:append = "temperature-monitor"`（注意没有前导空格）会造成什么后果？为什么 local.conf 里推荐 `:append` 而不是 `+=`？
2. 你的 recipe 里只写了 `DEPENDS = "openssl"`，构建通过，但程序在板上运行报 `libssl.so.3: not found`。解释原因并给出修复。
3. 写出 bbappend 里 `FILESEXTRAPATHS:prepend := "${THISDIR}/files:"` 这一行中 `:prepend`、`:=`、末尾 `:` 三个细节各自的作用，任一写错会发生什么？
4. 一个 unit 写了 `Requires=b.service` 但没写 `After=b.service`，描述一种它会出问题的具体时序；为什么 systemd 不把 Requires 设计成隐含 After（提示：想想双向依赖场景）？
5. `Type=simple` 和 `Type=notify` 各在什么时刻被认为"启动完成"？这对 `After=` 依赖它的单元意味着什么？写出手工发送 READY=1 的核心系统调用序列。
6. 板上有两个完全相同型号、都没有序列号的 USB 转串口模块，如何用 udev 规则稳定区分？这个方案的失效条件是什么？
7. udev 规则里用 `RUN+="/usr/bin/mount /dev/sda1 /media/usb"` 挂载 U 盘，在较新的 systemd-udevd 上为什么系统里看不到这个挂载？正确做法是什么？
8. initramfs 的入口为什么是 `/init` 而不是 `/sbin/init`？`switch_root` 相比直接 `chroot + exec` 多做了哪两件关键的事？
9. 画出（或文字描述）一次成功 OTA 和一次失败自动回滚的完整状态流转，明确指出"标记升级成功"这个动作由谁、在什么时刻执行，为什么不能提前。
10. A/B 方案中为什么强调 U-Boot env 要冗余双份？整个升级流程里还有哪个环节是"原地改写"因而需要类似保护？
11. 只读 squashfs + 全根 overlay 方案升级到新版本后，用户反馈"配置文件还是旧的、新功能开关不见了"，解释根因和两种工程上的解法。
12. `bitbake -c populate_sdk` 生成的 SDK，其 sysroot 内容由什么决定？应用同事反馈缺 `gpiod.h`，你在 Yocto 侧改哪个变量？

---

## 十二、自测题参考答案

**1.** `:append` 不自动加分隔符，会把值拼接成 `...上一个包temperature-monitor`，导致两个包名都无法解析（找不到 recipe 报错，或更隐蔽地拼成一个不存在的包名）。推荐 `:append` 是因为它在全部解析结束后统一生效，不会被后续的 `?=`/distro 层赋值覆盖；`+=` 立即生效，受解析顺序影响。

**2.** `DEPENDS` 只把 openssl 的头文件和 .so 放进**编译 sysroot**，保证能编译链接；它不把 libssl 运行库装进目标 rootfs。修复：`RDEPENDS:${PN} += "libssl"`（很多时候 Yocto 的 shlibs 机制会自动推导运行依赖，但当依赖是 dlopen 或脚本调用时必须手写）。

**3.** `:prepend`：把我的 files 目录插到搜索链**最前**，保证同名文件优先命中我的（用 append 会排在原 recipe 目录之后，覆盖失效）。`:=`：立即展开 `${THISDIR}`——它只在解析本 bbappend 文件期间指向正确目录，延迟展开会拿到别的文件的目录。末尾 `:`：FILESEXTRAPATHS 是冒号分隔列表，prepend 不自动加分隔符，漏写会和原有第一项粘连成非法路径。三者任一错，症状都是"补丁/文件找不到"或悄悄用了错误来源的文件。

**4.** 时序：systemctl start a 时 a、b 并行启动，a 的 ExecStart 先跑起来，去连 b 还没 bind 的 socket，连接被拒；若 a 因此退出且 Restart 次数耗尽，启动失败——且现象随机（取决于调度），"重启一次又好了"。不隐含的原因：依赖与顺序解耦才能表达"a 需要 b 存活但谁先起无所谓"（如对等服务、socket activation 场景下顺序由 socket unit 解决），以及避免 Requires 环自动变成无解的顺序环。

**5.** simple：fork 出主进程那一刻（ExecStart 的程序甚至可能还没 exec 成功）；notify：进程通过 NOTIFY_SOCKET 发出 `READY=1` 时。对依赖方：`After=` 一个 simple 服务几乎没有"等它就绪"的效果，After 一个 notify 服务才能等到真正初始化完成。调用序列：`getenv("NOTIFY_SOCKET")` → `socket(AF_UNIX, SOCK_DGRAM, 0)` → 填 `sockaddr_un`（`@` 开头替换为 `\0` 抽象名）→ `sendto(fd, "READY=1", 7, ...)` → `close`。

**6.** 用物理拓扑：`KERNELS=="1-1.2"` 匹配"插在哪个 hub 的哪个口"，两条规则分别绑定两个端口给 SYMLINK。失效条件：设备换插到别的 USB 口、中间增删 hub、或换了一块 USB 拓扑不同的板子——路径字符串随物理拓扑变化。（这也是为什么优先选序列号，其次才是端口路径。）

**7.** 新版 systemd-udevd 的 worker 运行在**私有 mount namespace**里，RUN 里的挂载只存在于该 namespace，事件处理完就消失，主系统看不到；且 RUN 有超时会杀长任务。正确做法：规则里 `TAG+="systemd"`、`ENV{SYSTEMD_WANTS}+="usb-mount@%k.service"`，由 systemd 服务（或 systemd-mount）在系统 namespace 里完成挂载。

**8.** 内核对 initramfs 的处理逻辑是：解包后若存在 `/init` 就执行它并且**不再尝试挂载 root=**（rdinit= 可改路径）；`/sbin/init` 是"直接挂真实根"路径下的约定。switch_root 额外做的两件事：(a) 递归删除 ramfs 上的全部文件——否则这部分内存永远不会释放（ramfs 无法被卸载回收，旧根的引用还在）；(b) 把新根 move-mount 到 `/` 再 chroot，使新根成为真正的全局根而不是一个 chroot 牢笼（且必须以 PID 1 exec，保证 init 的进程号语义）。

**9.** 成功：运行于 A → 下载到 data 分区并验签 → 写 B 槽 → 回读校验 → env 置 `boot_order=B A, upgrade_available=1, bootcount=0` → 重启 → U-Boot bootcount=1 ≤ limit 启动 B → systemd 起服务 → **应用健康检查全部通过后，由升级 agent（应用层）执行 `fw_setenv upgrade_available 0`** → B 转正。失败：B 起不来或健康检查不过 → 无人清 upgrade_available → 每次重启 bootcount++ → 超过 bootlimit → U-Boot 执行 altbootcmd/交换 boot_order 回 A。不能提前标记的原因：安装完成、甚至内核成功启动都不等于业务可用；一旦提前标 good，bootcount 机制停用，坏系统将永久占据启动位，设备失联变砖。

**10.** saveenv 是对 env 存储区的原地改写，写到一半断电 = CRC 坏 = U-Boot 回退编译内默认 env，槽选择信息全丢，可能直接变砖。冗余双份（A/B env + 更新计数器）保证任意时刻至少一份 CRC 有效，写入交替进行。另一个原地改写环节：bootloader 自身的升级（如果 OTA 覆盖 bootloader）——同样需要双份 bootloader 或芯片 ROM 的多副本引导支持，很多方案干脆不 OTA bootloader。

**11.** 根因：overlay 的 upper 层残留了旧版本运行期 copy-up 上去的文件（如整份 `/etc/app.conf`），overlay 读取时 upper 优先，遮蔽了新 rootfs（lower）里的新版文件——升级只换了 lower。解法一：升级成功的钩子里清理 upper 中系统路径的差异（保留明确属于用户数据的白名单）；解法二：upper 目录按槽隔离（`/data/overlay-A/`、`/data/overlay-B/`），切槽即切 upper，用户配置改放独立的 `/data` 路径由应用直接读写，不走 overlay。（更彻底的是定向 overlay：只 overlay /var，/etc 走配置管理。）

**12.** SDK 的 target sysroot 由**该镜像的包集合**决定（镜像里每个包及其依赖的 -dev 内容），外加 `TOOLCHAIN_TARGET_TASK` 显式追加的包；host 侧工具由 `TOOLCHAIN_HOST_TASK` 决定。缺 `gpiod.h`：`TOOLCHAIN_TARGET_TASK:append = " libgpiod-dev"`（或把 libgpiod 装进镜像并确保 dev 包纳入），重新 `bitbake <image> -c populate_sdk` 分发新 SDK。
