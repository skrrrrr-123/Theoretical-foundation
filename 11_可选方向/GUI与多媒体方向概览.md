# GUI 与多媒体方向概览

> **本文定位**:这是一份【方向选型概览 + 最小上手】文档,不是完整教程。它承接 README 中"建议学习路线"主线之后的可选分支:当你走完 `06_Linux系统编程`(epoll/信号/daemon)、`05_Linux基础与工具链/CMake与单元测试.md`、`04_通信协议/RS485_ModbusRTU_MQTT.md` 之后,下一步是否要投入 GUI 或多媒体方向?本文帮你做这个判断——三条候选路线各给一个最小可跑示例,让你用最低成本"摸一下再决定"。**选定方向后,可以要求把对应方向展开成完整教程**(见第七章)。
>
> 读者假设:C 熟练、系统编程扎实(文件 IO/epoll/mmap/termios 都写过)、会 CMake 与交叉编译,在 Windows + WSL2 环境学习,未来部署到 aarch64 板子。本文不从零讲起。

## 目录

- [一、为什么有这份文档:先选型,再投入](#一为什么有这份文档先选型再投入)
- [二、嵌入式 GUI 三方案深度对比](#二嵌入式-gui-三方案深度对比)
- [三、Qt 最小上手(WSL2)](#三qt-最小上手wsl2)
- [四、LVGL 最小上手(PC 模拟器)](#四lvgl-最小上手pc-模拟器)
- [五、多媒体方向概览:V4L2 / ALSA / GStreamer](#五多媒体方向概览v4l2--alsa--gstreamer)
- [六、方向选择建议与学习路线草案](#六方向选择建议与学习路线草案)
- [七、本文之后:如何展开](#七本文之后如何展开)
- [八、自测题(附参考答案)](#八自测题附参考答案)

---

## 一、为什么有这份文档:先选型,再投入

### 1.1 岗位现实:应用岗 JD 里 GUI 出现频率非常高

翻嵌入式 Linux **应用开发**岗的 JD,会发现一个规律:纯"系统编程 + 协议接入"的岗位(也就是本仓库主线覆盖的能力)存在,但数量更大的一类是**带人机界面(HMI)的设备应用开发**:

| 行业 | 典型产品 | JD 里的关键词 |
|---|---|---|
| 车载 | 中控/仪表/HUD(车机) | Qt/QML、Android Automotive、Wayland、CAN 信号上屏 |
| 医疗 | 监护仪、超声、体外诊断设备 | Qt Widgets/QML、医疗软件流程(IEC 62304)、串口/网络采集 + 界面 |
| 工控 | 触摸屏 HMI、工业网关带屏版 | Qt、LVGL、Modbus/CAN 数据可视化、组态 |
| 消费/家电 | 智能面板、储能屏、充电桩 | LVGL、Qt for MCU、串口屏 |
| 安防/视觉 | IPC 摄像机、NVR、门禁人脸终端 | V4L2、GStreamer/FFmpeg、RTSP、编解码、ISP |

也就是说:**你主线练出来的能力(epoll 服务、MQTT 上云、systemd 服务化)是这些岗位的"里子",而 GUI/多媒体是很多岗位明写在 JD 第一条的"面子"**。两者组合(界面 + 数据通路)恰好就是车机、医疗、工控 HMI 的完整形态。

### 1.2 为什么不直接开学,而要先"选型"

因为这个方向的**学习成本显著高于主线的任何一站**:

1. **Qt 是一个王国不是一个库**。全量文档几千页,Widgets/QML 两套体系,元对象系统、模型视图、状态机……认真学 2~3 个月只算入门。如果你学完发现目标公司用的是 LVGL,沉没成本很高。
2. **LVGL 与 Qt 的岗位画像几乎不重叠**。LVGL 主打资源受限设备(几 MB 内存的 Linux 小板或直接 MCU),Qt 主打有 GPU、跑完整 Linux 的中大屏。简历上写哪个,决定你被哪类公司捞。
3. **多媒体是另一条独立赛道**。V4L2/GStreamer 和 GUI 框架没有依赖关系,安防/视觉类公司甚至可能完全不考 GUI。
4. **三条线都"可以不选"**。应用岗不带屏的岗位同样大量存在(网关、边缘计算、机器人中间件),主线能力 + 项目实战已经可以投递。GUI/多媒体是**放大器**,不是**必修课**。

所以正确姿势是:每条线花半天跑通一个最小示例(本文提供),对照第六章的选择建议表做决定,然后再投入 4~6 周深入一条线。

### 1.3 本章小结:三条线一句话画像

- **Qt**:岗位最多、薪资上限高、学习周期最长;适合目标是车载/医疗/大厂 HMI 的人。
- **LVGL**:上手最快、与 STM32 背景无缝衔接;适合目标是工控小屏/消费面板、想快速出作品的人。
- **多媒体(V4L2/GStreamer)**:与 GUI 独立、最贴近"系统编程"本行(ioctl/mmap/零拷贝);适合目标是安防/视觉/音频、喜欢底层数据通路的人。

---

## 二、嵌入式 GUI 三方案深度对比

### 2.1 先补一块地基:Linux 显示栈,GUI 框架到底画在哪

不理解显示栈,对比 GUI 框架就是背参数。嵌入式 Linux 上,一个像素从应用到屏幕有四条常见通路:

```
应用(Qt/LVGL/GTK)
   │
   ├─(a) 直写 framebuffer:  open("/dev/fb0") → mmap → memcpy 像素
   │       最老最简单。无 GPU 加速、无多窗口、无垂直同步控制(易撕裂)
   │
   ├─(b) DRM/KMS:           open("/dev/dri/card0") → 申请 dumb buffer / GEM
   │       现代内核标准显示接口。支持多 plane 叠加、原子提交、vsync;
   │       GPU 加速(EGL/OpenGL ES)也从这里走。fb 其实是它的兼容模拟层
   │
   ├─(c) Wayland:            应用作为 client 连 compositor(如 Weston)
   │       多窗口/多应用共屏时才需要。compositor 底下还是 DRM/KMS
   │
   └─(d) X11:                桌面遗产,嵌入式新项目基本不再选;WSLg 里你会遇到它
```

**面试高频**:"你们的界面跑在什么显示后端上?"标准回答思路——单应用全屏(绝大多数嵌入式 HMI)不需要窗口系统,Qt 用 `eglfs`(有 GPU)或 `linuxfb`(无 GPU)插件直接压在 DRM/framebuffer 上;LVGL 自带 fbdev/DRM 驱动;只有"多个独立应用要同屏"(如车机同时跑导航 + 空调面板)才引入 Wayland。

### 2.2 深度对比表

| 维度 | Qt Widgets | Qt Quick(QML) | LVGL | GTK | Flutter-embedded |
|---|---|---|---|---|---|
| 语言 | C++ | QML(声明式)+ JS 逻辑 + C++ 后端 | C(C99) | C(GObject) | Dart |
| 典型 RAM 需求 | 64MB+ 起步舒适 | 128MB+(QML 引擎 + scenegraph) | **数百 KB~几 MB** | 128MB+ | 256MB+ |
| 存储占用(库) | 几十 MB | 几十~上百 MB | **几百 KB(静态编进应用)** | 几十 MB | 上百 MB |
| GPU 要求 | 不需要(CPU 光栅化) | 强烈建议 OpenGL ES 2.0+ | 不需要(可选 GPU 加速) | 不需要 | 必须(Skia/Impeller) |
| 渲染方式 | 即时式,CPU 画控件 | 保留式 scenegraph,GPU 合成 | 自绘引擎,软件渲染为主 | CPU/GPU | GPU |
| 显示后端 | eglfs/linuxfb/wayland/xcb | eglfs/wayland(需 GPU 后端) | fbdev/DRM/SDL/自定义 flush 回调 | wayland/x11(fb 支持弱) | 自写 embedder 对接 DRM/wayland |
| 许可证 | LGPLv3 / 商业双授权 | 同左(部分模块 GPLv3) | **MIT** | LGPLv2.1 | BSD(引擎) |
| 学习曲线 | 中(C++ 基础好则平滑) | 中偏高(两种语言混合) | **低(纯 C,API 直白)** | 中偏高(GObject 独特) | 高(新语言 + 自搭 embedder) |
| 国内岗位分布 | **最多**(车载/医疗/工控存量巨大) | 增长最快(新车机项目主流) | 多(工控小屏/消费/储能) | 极少(嵌入式方向) | 少但新兴(部分新势力车机) |
| 动画/现代感 UI | 弱(做现代感很费劲) | **强**(为此而生) | 中(内置动画,风格偏"单片机精致") | 中 | 强 |
| 与 MCU 的关系 | Qt for MCU 需商业授权 | 同左 | **同一套代码 MCU/Linux 通用** | 无 | 无 |

三个决策要点展开:

1. **资源线**:板子 RAM < 64MB 或没有 GPU → 基本告别 QML,在 Qt Widgets(linuxfb)和 LVGL 里选;RAM 只有个位数 MB → 只剩 LVGL。反过来,i.MX8/RK3568 这类带 GPU 的主流 HMI 平台,QML 是发挥硬件的正解。
2. **岗位线**:搜索岗位量大致是 Qt >> LVGL > GTK ≈ Flutter-embedded。GTK 在嵌入式几乎只活在车载 IVI 的少数项目和树莓派桌面应用里,Flutter-embedded 在部分新势力车企试水——两者**了解即可,不建议作为主攻方向**。
3. **迁移线**:你有 STM32 背景,LVGL 的 MCU 版和 Linux 版是**同一份源码**,只换底层显示/输入驱动——这是三个方案里唯一能"复用过去"的。

### 2.3 Qt 的 LGPL/商业双授权:对公司选型的实际影响(面试高频)

这是 Qt 面试的高频考点,因为它直接决定"公司要不要花钱",答错显得没有工程视野。

**基本盘**:Qt 主体模块以 **LGPLv3** 和**商业许可**双授权发布(另有少数模块如 Qt Charts、Qt Data Visualization 仅 GPLv3/商业——用了 GPL 模块整个应用要开源,选型时要逐模块查)。

**LGPLv3 免费商用的三个前提**(逐条都是坑):

1. **动态链接** Qt 库,你的应用代码可以闭源;**静态链接**则需向用户提供可重新链接的目标文件(.o),实践中几乎等于放弃闭源,所以 LGPL 用法默认动态链接。
2. **允许用户替换 Qt 库**:LGPLv3 相比 v2.1 增加了"Installation Information"条款(反 Tivoization)——如果设备刷了签名固件、用户无法替换其中的 Qt 动态库,就**不满足 LGPLv3**。这正是医疗、车载设备的死穴:安全法规要求固件签名锁定,与 LGPLv3 冲突,于是**只能买商业授权**。这就是"为什么医疗/车载公司普遍买 Qt 商业版"的真正原因,而不是"开源版功能不够"。
3. **保留告知义务**:提供 Qt 源码获取方式、许可文本,修改过 Qt 本身则必须公开修改部分。

**对求职者的意义**:面试官问"你们能免费用 Qt 吗?"——标准回答是"看产品形态:消费类可 OTA 替换库的设备,动态链接 LGPL 合规可行;固件签名锁死的医疗/车载设备,LGPLv3 的反 Tivoization 条款绕不过去,商业授权是常规选择;另外 Qt for MCU 没有开源版,纯商业"。能说到"反 Tivoization"这个词,这道题就是满分。

**对比**:LVGL 是 **MIT** 许可——商用、闭源、静态链接、锁固件,全部随意,只需保留版权声明。这也是资源受限产品线偏爱 LVGL 的隐性原因之一:法务成本为零。

### 2.4 常见坑与排错表(选型阶段)

| 坑 | 现象/后果 | 正解 |
|---|---|---|
| 用桌面 PC 的流畅度推断板上表现 | PC 上 QML 丝滑,板上 10fps | 选型必须在目标板(或同 SoC 的开发板)跑 Qt 的 `qmlbench`/自建 demo 实测;确认 GPU 驱动(如 Vivante/Mali 的 EGL)在 BSP 里真的可用 |
| 以为"Qt 开源版不能商用" | 白花授权费,或错误排除 Qt | LGPL 动态链接 + 用户可替换库即可闭源商用;锁固件才必须买商业版(见 2.3) |
| 只看核心库内存,忘了字库和图 | LVGL "几百 KB" 上板后爆 Flash | 中文字库是大头:一套 GB2312 常用字 16px 位图字体就要几 MB,需按需裁剪字符集或用文件系统外挂 |
| 板子 BSP 只提供 fbdev,却选了重度依赖 GPU 的方案 | QML 跑在软件渲染上,卡成幻灯片 | 选型前先查 BSP:`ls /dev/dri`(有无 DRM/GPU 节点)、厂商 SDK 是否带 EGL/GLES 库 |
| 用了 Qt Charts 画曲线才发现它是 GPLv3 | 整个应用被传染开源义务 | 选型时逐模块查许可证;LGPL 替代方案:自绘或第三方 QCustomPlot(GPL/商业)也要查 |
| 把 GTK/Flutter 当主攻方向 | 学完发现嵌入式岗位极少 | 两者作知识广度即可;主攻在 Qt 与 LVGL 里二选一 |

---

## 三、Qt 最小上手(WSL2)

目标:半天之内,在 WSL2 里装好 Qt6,跑通一个"温度显示"小界面(呼应 `10_应用项目实战` 的 temperature_monitor——将来它就是这个界面的真实数据源),并理解信号槽、moc、QML/Widgets 选型、交叉编译现实四个核心问题。

### 3.1 安装 Qt6 与图形环境确认

Windows 11 的 WSL2 自带 **WSLg**,Linux GUI 程序直接弹窗显示,无需装 X Server:

```bash
# 确认 WSLg 就绪:应输出类似 :0(没有则升级 WSL: 在 PowerShell 执行 wsl --update)
echo $DISPLAY

# 安装 Qt6 开发包(Ubuntu 22.04 仓库版本为 6.2.x,学习足够)
sudo apt update
sudo apt install -y qt6-base-dev qt6-base-dev-tools cmake g++ ninja-build
# 想尝试 QML 再加:
sudo apt install -y qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-window
```

### 3.2 温度显示小界面:完整可跑代码

工程结构(两个文件):

```
temp_gui/
├── CMakeLists.txt
└── main.cpp
```

`main.cpp`:

```cpp
// temp_gui/main.cpp —— QLabel + QTimer 模拟温度刷新
// 界面每 500ms 更新一次读数,超过 28°C 变红
#include <QApplication>
#include <QWidget>
#include <QLabel>
#include <QVBoxLayout>
#include <QTimer>
#include <QDateTime>
#include <QRandomGenerator>

// 温度窗口:将来把"随机数"换成 MQTT 订阅/串口读取,
// 就是 temperature_monitor 项目的 GUI 前端
class TempWindow : public QWidget {
    Q_OBJECT   // 关键宏:让 moc 为该类生成元对象代码,信号槽依赖它
public:
    explicit TempWindow(QWidget *parent = nullptr) : QWidget(parent) {
        auto *title  = new QLabel(QString::fromUtf8("当前温度"), this);
        valueLabel_  = new QLabel("--.-", this);
        timeLabel_   = new QLabel(this);

        // 读数用大号粗体
        QFont f = valueLabel_->font();
        f.setPointSize(40);
        f.setBold(true);
        valueLabel_->setFont(f);

        // 布局管理器:窗口缩放时自动重排,永远不要手写坐标
        auto *layout = new QVBoxLayout(this);
        layout->addWidget(title);
        layout->addWidget(valueLabel_);
        layout->addWidget(timeLabel_);

        // QTimer 挂在事件循环上,到点发出 timeout() 信号
        auto *timer = new QTimer(this);  // 传 this 作 parent:父对象析构时自动 delete 子对象
        connect(timer, &QTimer::timeout, this, &TempWindow::refresh);
        timer->start(500);               // 500ms 周期
        refresh();                       // 启动先刷一次,避免界面空白半秒
    }

private slots:                            // 槽:能被信号触发的普通成员函数
    void refresh() {
        // 模拟传感器:在 25°C 附近随机游走 ±0.5
        temp_ += QRandomGenerator::global()->generateDouble() - 0.5;
        valueLabel_->setText(QString::asprintf("%.1f °C", temp_));
        timeLabel_->setText(QString::fromUtf8("更新于 ") +
                            QDateTime::currentDateTime().toString("hh:mm:ss"));
        // 样式表:类似网页 CSS,是 Widgets 做视觉定制的主要手段
        valueLabel_->setStyleSheet(temp_ > 28.0 ? "color: red;" : "");
    }

private:
    QLabel *valueLabel_;
    QLabel *timeLabel_;
    double  temp_ = 25.0;
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);        // 初始化平台插件、字体、事件循环等
    TempWindow w;
    w.setWindowTitle("temperature monitor");
    w.resize(320, 200);
    w.show();
    return app.exec();                   // 进入事件循环:GUI 版的"epoll_wait 死循环"
}

// Q_OBJECT 类定义写在 .cpp 里时,必须手动包含 moc 生成的文件
// (类在 .h 里则 AUTOMOC 自动处理,无需这行)。漏掉会报 vtable 链接错误
#include "main.moc"
```

`CMakeLists.txt`(接得上 `05_Linux基础与工具链/CMake与单元测试.md` 的知识,只多两行 Qt 特有配置):

```cmake
cmake_minimum_required(VERSION 3.16)
project(temp_gui LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)   # 自动对含 Q_OBJECT 的源文件运行 moc,Qt 工程必开

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(temp_gui main.cpp)
target_link_libraries(temp_gui PRIVATE Qt6::Widgets)  # 头文件路径/链接/编译选项全跟着来
```

构建运行:

```bash
cmake -B build -G Ninja && cmake --build build
./build/temp_gui        # WSLg 下直接弹出窗口
```

### 3.3 信号槽机制是什么(面试高频)

一句话:**信号槽是 Qt 提供的类型安全、支持跨线程的观察者模式**,替代 C 里手写的"函数指针 + void\* 上下文"回调。

```cpp
connect(sender, &QTimer::timeout,        // 信号:事件源声明"我会发生什么"
        receiver, &TempWindow::refresh); // 槽:接收方声明"发生了我干什么"
```

和你在 C 里写回调的对比:

| | C 函数指针回调 | Qt 信号槽 |
|---|---|---|
| 类型检查 | void\* 上下文,错了运行期炸 | 编译期检查参数兼容性(新语法 &Class::func) |
| 多播 | 自己维护回调链表 | 一个信号可连任意多个槽,自动管理 |
| 生命周期 | 对象销毁后回调悬空,经典 UAF | receiver 析构时连接自动断开 |
| 跨线程 | 自己加锁/队列 | 自动切换为队列投递(见下) |

**跨线程是必考点**:`connect` 第五个参数是连接类型,默认 `Qt::AutoConnection`——发射信号的线程与接收对象所属线程相同则**直接调用**(DirectConnection,等于同步函数调用);不同则**队列投递**(QueuedConnection,把调用打包成事件放进接收方线程的事件循环,由那个线程稍后执行)。这就是"**子线程不能直接碰 UI,要发信号让主线程改**"的机制根源——串口/MQTT 收数据的工作线程 emit 一个信号,UI 刷新自动被安排到主线程,不需要你碰一行锁。

**moc 是什么**:C++ 没有反射,信号槽的运行期机制(按名字/索引找方法、排队参数)需要额外元信息。moc(Meta-Object Compiler)扫描含 `Q_OBJECT` 的类,**生成一份普通 C++ 代码**(元对象表、信号的发射函数实现),和你的代码一起编译。所以信号槽不是"语言扩展魔法",是"代码生成器 + 库"——面试答到这一层就够了。CMake 里 `CMAKE_AUTOMOC ON` 就是自动帮每个文件跑 moc。

### 3.4 QML 与 Widgets 怎么选(面试高频)

QML 长这样(声明式描述"界面是什么",逻辑绑定自动更新):

```qml
// 等价温度界面的 QML 味道:属性绑定代替手动 setText
import QtQuick

Window {
    width: 320; height: 200; visible: true
    property real temp: 25.0

    Timer { interval: 500; running: true; repeat: true
            onTriggered: temp += Math.random() - 0.5 }

    Text {
        anchors.centerIn: parent
        text: temp.toFixed(1) + " °C"
        font.pointSize: 40
        color: temp > 28 ? "red" : "black"   // 绑定:temp 一变颜色自动变
    }
}
```

选型准则(实践共识,可直接用于回答面试):

| 场景 | 选择 | 理由 |
|---|---|---|
| 无 GPU / RAM 紧张的板子 | Widgets(linuxfb) | QML 的 scenegraph 靠 GPU,软件渲染下性能反而差 |
| 车机/消费类,重动画重视觉 | QML | 声明式 + GPU 合成,做动效的成本是 Widgets 的十分之一 |
| 桌面风格工具界面(表格、表单、菜单) | Widgets | 成熟控件全,QML 反而要自己造轮子 |
| 团队全是 C 转 C++ 的嵌入式工程师 | Widgets 起步 | 少学一门 QML/JS;后续可局部混用 |
| 新项目 + 有 GPU + 招得到人 | QML | Qt 官方投入的主方向 |

架构惯例:**QML 只写界面,C++ 写数据与业务**,两者通过"C++ 类型注册 + 属性暴露"连接——这是 QML 项目的标准分层,深入教程会展开。

### 3.5 嵌入式上交叉编译 Qt 的现实

结论先行:**产品开发中几乎没有人徒手交叉编译 Qt,都用厂商 SDK/构建系统里现成的**。原因:

1. Qt6 交叉编译要求**先编译一份同版本的宿主机 Qt**(提供 moc/rcc 等 host tools),再用 `-DQT_HOST_PATH` 指过去编 target 版;依赖(OpenGL ES/EGL/xkbcommon/fontconfig...)要在 sysroot 里全部就位,任何一个 pkg-config 找不到就是一轮排错。
2. 配置项上百个,eglfs 能不能启用取决于 GPU 供应商(Vivante/Mali/PowerVR)的私有 EGL 库怎么集成,这属于 BSP 厂商的活。

实际工程的三条正路(与 `08_UBoot与系统构建/Yocto_systemd_udev_OTA.md` 衔接):

```bash
# 路 1:Yocto —— 加 meta-qt6 layer,镜像里直接长出 Qt 运行库 + SDK
#   bitbake 生成的 SDK 里自带交叉工具链 + 目标板 Qt + CMake toolchain 文件,
#   应用开发者 source 一下环境脚本,cmake 照常跑,和第 3.2 节没区别
# 路 2:Buildroot —— 勾选 BR2_PACKAGE_QT6*,同理
# 路 3:芯片原厂 SDK —— NXP/瑞芯微/全志的 Linux SDK 通常预集成 Qt,拿来即用
```

板上运行还有一个必知参数——**平台插件选择**:

```bash
# 板上没有窗口系统时,指定 Qt 直接输出到 EGL/DRM(有 GPU)或 framebuffer(无 GPU)
./temp_gui -platform eglfs      # 或环境变量 QT_QPA_PLATFORM=eglfs
./temp_gui -platform linuxfb    # 软件渲染直写 /dev/fb0
```

对你的行动指令:**学习期在 WSL 里用 apt 的 Qt 专心练 API;需要上板时,拿板卡厂商的 SDK,不要自己编 Qt**。

### 3.6 常见坑与排错表(Qt)

| 坑 | 现象 | 正解 |
|---|---|---|
| Q_OBJECT 类写在 .cpp 却没 `#include "main.moc"` | 链接错误 `undefined reference to vtable for TempWindow` | 文件末尾加 include;或把类挪到 .h(AUTOMOC 自动处理)。看到 vtable 错误第一反应查 moc |
| 忘开 `CMAKE_AUTOMOC` | 同上 vtable 错误 | CMakeLists 里 `set(CMAKE_AUTOMOC ON)`;改完删 build 目录重配 |
| 用老式 `SIGNAL()/SLOT()` 字符串宏拼错名字 | 编译通过,运行时才在终端打 warning,槽不触发 | 一律用新语法 `&Class::method`,错误提前到编译期 |
| WSL 里报 `could not connect to display` / `xcb plugin` 加载失败 | 程序秒退 | `echo $DISPLAY` 检查 WSLg;PowerShell 里 `wsl --update` 后重启 WSL;官网安装版 Qt≥6.5 还需 `sudo apt install libxcb-cursor0` |
| 子线程直接调用 `label->setText()` | 随机崩溃或界面错乱,难复现 | UI 只能主线程碰:子线程 emit 信号,靠 AutoConnection 队列投递到主线程 |
| 手动 delete 有 parent 的对象,parent 析构时二次释放 | double free 崩溃 | 记住父子所有权:交给 parent 就别再手动 delete;跨线程对象用 `deleteLater()` |
| 中文乱码 | 界面显示问号/方块 | 源码存 UTF-8(本仓库默认);字符串常量走 `QString::fromUtf8`;板上要确认部署了中文字体并配置 fontconfig |

---

## 四、LVGL 最小上手(PC 模拟器)

### 4.1 LVGL 是什么,以及它和你 STM32 经历的关系

LVGL(Light and Versatile Graphics Library)是纯 C 写的自绘 GUI 库:不依赖操作系统、不依赖 GPU,你只要给它两样东西——**一块显存(draw buffer)和一个"把缓冲刷到屏幕"的回调**——它就能在任何设备上跑,从 64KB RAM 的 STM32 到 aarch64 Linux 板。

对有 STM32 背景的你,这是**平滑迁移**:MCU 上的 LVGL 和 Linux 上的 LVGL 是**同一份源码、同一套 API**,差异只在最底层:

| | STM32(裸机/FreeRTOS) | 嵌入式 Linux |
|---|---|---|
| 显示输出 | flush 回调里写 LTDC/SPI 屏 | flush 进 /dev/fb0 或 DRM(官方现成驱动) |
| 输入 | 触摸 IC 驱动(I2C 读坐标) | evdev(/dev/input/event*,官方现成驱动) |
| 心跳 lv_tick | SysTick 里 `lv_tick_inc(1)` | 内部用 clock_gettime,通常无需手动喂 |
| 任务调度 | 主循环/RTOS 任务里调 `lv_timer_handler()` | 同样,一个普通进程的 while 循环 |
| 界面代码 | **完全相同** | **完全相同** |

也就是说:你如果以前在 STM32 上碰过 LVGL,Linux 版只是"换了个驱动壳";反过来,现在学的界面代码将来也能下沉回 MCU 项目。这是 LVGL 独有的简历叙事:"一套 GUI 技能覆盖 MCU 与 Linux 两级产品"。

### 4.2 用官方 PC 模拟器(SDL)跑起来

LVGL 官方维护了 PC 模拟器工程,用 SDL2 弹窗模拟屏幕,在 WSLg 里可直接显示——**开发界面根本不需要板子**,这是 LVGL 工作流的最大甜点(界面逻辑在 PC 上调好,原样拷到板子/MCU 工程)。

```bash
# 1. 依赖:编译器 + CMake + SDL2
sudo apt install -y build-essential cmake libsdl2-dev

# 2. 克隆官方模拟器工程(--recursive 必须带:lvgl 本体是它的子模块)
git clone --recursive https://github.com/lvgl/lv_port_pc_vscode
cd lv_port_pc_vscode

# 3. 构建并运行(具体产物路径以该仓库当时的 README 为准)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/bin/main        # 弹出一个模拟屏,默认跑官方 demo
```

> 说明:官方模拟器仓库结构随版本演进(早年是 Eclipse 工程 lv_port_pc_eclipse,现在主推 VSCode/CMake 工程),命令细节以仓库 README 为准;不变的是"SDL2 + 子模块 lvgl + 一个 main 调 demo"这个骨架。

### 4.3 界面示例:同款温度界面(LVGL v9 API)

把模拟器工程 `main.c` 里调用 demo 的那行换成调用下面的 `create_temp_ui()` 即可(放同一文件或单独 .c 都行):

```c
// LVGL 版温度界面:圆弧仪表 + 数值标签,lv_timer 周期刷新
// 与第三章 Qt 版功能对齐,方便你对比两种框架的"手感"
#include "lvgl/lvgl.h"
#include <stdio.h>
#include <stdlib.h>

static lv_obj_t *arc;        // 圆弧仪表
static lv_obj_t *value_lbl;  // 温度读数
static double temp = 25.0;

// 定时器回调:每 500ms 被 lv_timer 机制调用一次(单线程,无需加锁)
static void refresh_cb(lv_timer_t *t) {
    (void)t;
    temp += (rand() % 100 - 50) / 100.0;    // ±0.5 随机游走

    char buf[32];
    // 注意:用 libc 的 snprintf 格式化浮点,再交给 LVGL
    // (lv_label_set_text_fmt 的 %f 依赖 lv_conf.h 配置,默认可能不输出)
    snprintf(buf, sizeof(buf), "%.1f C", temp);
    lv_label_set_text(value_lbl, buf);

    lv_arc_set_value(arc, (int)(temp * 10));            // 圆弧随温度走
    lv_obj_set_style_text_color(value_lbl,
        temp > 28.0 ? lv_palette_main(LV_PALETTE_RED) : lv_color_black(), 0);
}

void create_temp_ui(void) {
    // v9 叫 lv_screen_active(),v8 叫 lv_scr_act()——版本差异见坑表
    lv_obj_t *scr = lv_screen_active();

    arc = lv_arc_create(scr);
    lv_obj_set_size(arc, 200, 200);
    lv_obj_center(arc);
    lv_arc_set_range(arc, 150, 350);        // 15.0°C ~ 35.0°C,内部用整数(x10)
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);  // 纯显示,禁掉触摸拖动

    value_lbl = lv_label_create(scr);
    lv_obj_center(value_lbl);
    lv_obj_set_style_text_font(value_lbl, &lv_font_montserrat_28, 0);

    lv_timer_create(refresh_cb, 500, NULL); // LVGL 内建软定时器,类比 QTimer
}
```

注意与 Qt 的心智差异:LVGL **单线程**——所有 UI 操作和定时器回调都发生在调用 `lv_timer_handler()` 的那个线程里,天然无锁;代价是回调里不能阻塞(和你写 epoll 回调的纪律一样)。多线程程序要碰 UI,标准做法是自己加互斥锁包住 `lv_timer_handler()` 和所有 lv_ 调用,或用消息队列把数据递进 UI 线程。

### 4.4 LVGL 在 Linux 上怎么落地(framebuffer/DRM 后端)

官方提供 `lv_port_linux` 工程(前身叫 lv_port_linux_frame_buffer),集成了 fbdev/DRM/SDL 多种后端,选一个编译即可上板:

```bash
git clone --recursive https://github.com/lvgl/lv_port_linux
# 交叉编译:套用 05_Linux基础与工具链/CMake与单元测试.md 的 toolchain 文件即可,
# LVGL 无外部依赖(fbdev 后端连 SDL 都不要),是三个 GUI 方案里交叉编译最省心的
cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu.cmake
cmake --build build -j
scp build/bin/lvglsim root@<板子IP>:/root/   # 拷上板直接跑,输出到 /dev/fb0
```

原理上它做的事你全都学过(`06_Linux系统编程`):

```c
// fbdev 后端内部大意(伪码)——就是标准的 open+ioctl+mmap 三板斧
fd = open("/dev/fb0", O_RDWR);
ioctl(fd, FBIOGET_VSCREENINFO, &vinfo);          // 拿分辨率/色深
fbmem = mmap(NULL, size, PROT_WRITE, MAP_SHARED, fd, 0);
// LVGL 的 flush 回调:把渲染好的区域 memcpy 进 fbmem
```

DRM 后端则走 `/dev/dri/card0` 的 dumb buffer + 原子提交,支持 vsync 不撕裂——新板子(BSP 基于主线内核)优先选 DRM,老平台或极简系统用 fbdev。输入设备直接用官方 evdev 驱动读 `/dev/input/eventX`(触摸/鼠标/按键通吃)。

### 4.5 常见坑与排错表(LVGL)

| 坑 | 现象 | 正解 |
|---|---|---|
| 教程代码是 v8,库是 v9(或反之) | 编译报 `lv_scr_act`/`lv_disp_drv_t` 未定义 | v9 大改名:`lv_scr_act→lv_screen_active`、驱动注册从 `lv_disp_drv_register` 换成 `lv_display_create` 系列。看文档先确认版本,混用必炸 |
| 标签 `%f` 打印不出浮点 | 界面显示空或 `%f` 原样 | LVGL 内置 printf 默认可能未开浮点(lv_conf.h 配置);稳妥做法:libc snprintf 格式化后 `lv_label_set_text` |
| 忘周期调用 `lv_timer_handler()` 或把它放进会阻塞的循环 | 界面完全不动/卡死 | 主循环里每 5~10ms 调一次;Linux 版模板已带,自己集成时别漏 |
| MCU 上忘喂 `lv_tick_inc()` | 动画/超时全部不走 | SysTick 中断里 `lv_tick_inc(1)`;Linux 官方端口内部自取时间,通常不用管 |
| 板上跑 fbdev 版,界面被闪烁的光标/内核打印花屏 | 屏幕上有乱字符、光标块 | fbcon 在抢屏:内核 cmdline 加 `vt.global_cursor_default=0`,或 `echo 0 > /sys/class/graphics/fbcon/cursor_blink`,生产系统直接关掉 fbcon 绑定 |
| 普通用户跑不了 /dev/fb0 或 /dev/input | open 返回 EACCES | 把用户加进 `video`/`input` 组,或上 udev 规则(参考 `08_UBoot与系统构建/Yocto_systemd_udev_OTA.md` 的 udev 章节) |
| 中文显示为方块 | 缺字形 | 内置 montserrat 字体无中文;用官方在线字体转换器把所需汉字集转成 C 数组,或启用 FreeType + 外挂 ttf |

---

## 五、多媒体方向概览:V4L2 / ALSA / GStreamer

这条线和 GUI 相互独立,而且是三条线里**最贴近你已有能力**的:V4L2 的全部操作就是 `open/ioctl/mmap/select`——你在 `06_Linux系统编程` 里练过的每一件兵器都直接复用。

### 5.1 V4L2:内核的视频采集统一接口

V4L2(Video for Linux 2)是内核为摄像头/采集卡/解码器暴露的统一接口,设备节点 `/dev/videoN`。用户态采集的标准流程就五步(**面试高频**,能白板画出来是加分项):

```
① open("/dev/video0")                      打开设备
② ioctl(VIDIOC_QUERYCAP)                   查询能力:是不是采集设备?支持流式?
③ ioctl(VIDIOC_S_FMT)                      设置格式:分辨率 + 像素格式(YUYV/MJPEG...)
④ ioctl(VIDIOC_REQBUFS) → QUERYBUF → mmap → QBUF → STREAMON
                                           申请内核缓冲,mmap 映射到用户态,入队,开流
⑤ select/poll 等可读 → ioctl(VIDIOC_DQBUF) 出队一个装满帧的缓冲 → 用完 QBUF 还回去
```

第④步为什么用 mmap 而不是 read?——**零拷贝**(面试高频):read 方式内核要把帧从驱动缓冲拷到用户 buffer,1080p YUYV 一帧 4MB、30fps 就是 120MB/s 的纯拷贝浪费;mmap 把内核缓冲直接映射进用户地址空间,DQBUF 只是"告诉你哪块缓冲就绪",数据零拷贝。缓冲循环(QBUF 入队 ↔ DQBUF 出队)本质是生产者消费者环形队列——驱动生产,你消费。

### 5.2 最小抓一帧:完整代码

```c
// grab_one.c —— V4L2 五步流程最小实现:抓一帧存文件
// 编译: gcc -Wall -O2 grab_one.c -o grab_one
// 运行: ./grab_one /dev/video0 frame.yuv
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <linux/videodev2.h>

#define BUF_COUNT 4   // 多缓冲:驱动填一块时你处理另一块,防丢帧

// ioctl 可能被信号打断(EINTR),统一封装重试——termios/epoll 笔记里的老规矩
static int xioctl(int fd, unsigned long req, void *arg) {
    int r;
    do { r = ioctl(fd, req, arg); } while (r == -1 && errno == EINTR);
    return r;
}

int main(int argc, char **argv) {
    const char *dev = argc > 1 ? argv[1] : "/dev/video0";
    const char *out = argc > 2 ? argv[2] : "frame.yuv";

    /* ---------- ① 打开设备 ---------- */
    int fd = open(dev, O_RDWR);
    if (fd < 0) { perror("open"); return 1; }

    /* ---------- ② 查询能力 ---------- */
    struct v4l2_capability cap;
    if (xioctl(fd, VIDIOC_QUERYCAP, &cap) < 0) { perror("QUERYCAP"); return 1; }
    printf("driver=%s card=%s\n", cap.driver, cap.card);
    if (!(cap.capabilities & V4L2_CAP_VIDEO_CAPTURE) ||
        !(cap.capabilities & V4L2_CAP_STREAMING)) {
        fprintf(stderr, "设备不支持流式视频采集\n"); return 1;
    }

    /* ---------- ③ 设置格式 ---------- */
    struct v4l2_format fmt = {0};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width       = 640;
    fmt.fmt.pix.height      = 480;
    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;   // 未压缩 YUV 4:2:2
    fmt.fmt.pix.field       = V4L2_FIELD_ANY;
    if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0) { perror("S_FMT"); return 1; }
    // 关键:驱动可能不支持你要的参数,会改成最接近的写回 fmt——必须以返回值为准
    printf("实际格式: %ux%u fourcc=%.4s 每帧=%u字节\n",
           fmt.fmt.pix.width, fmt.fmt.pix.height,
           (char *)&fmt.fmt.pix.pixelformat, fmt.fmt.pix.sizeimage);

    /* ---------- ④ 申请缓冲 + mmap + 入队 + 开流 ---------- */
    struct v4l2_requestbuffers req = {0};
    req.count  = BUF_COUNT;
    req.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;                 // 零拷贝的关键选择
    if (xioctl(fd, VIDIOC_REQBUFS, &req) < 0) { perror("REQBUFS"); return 1; }

    void  *bufs[BUF_COUNT];
    size_t lens[BUF_COUNT];
    for (unsigned i = 0; i < req.count; i++) {
        struct v4l2_buffer b = {0};
        b.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.memory = V4L2_MEMORY_MMAP;
        b.index  = i;
        if (xioctl(fd, VIDIOC_QUERYBUF, &b) < 0) { perror("QUERYBUF"); return 1; }
        // 注意:mmap 的不是普通文件,offset 是驱动给的"缓冲身份证"
        bufs[i] = mmap(NULL, b.length, PROT_READ | PROT_WRITE,
                       MAP_SHARED, fd, b.m.offset);
        if (bufs[i] == MAP_FAILED) { perror("mmap"); return 1; }
        lens[i] = b.length;
        if (xioctl(fd, VIDIOC_QBUF, &b) < 0) { perror("QBUF"); return 1; }
    }
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (xioctl(fd, VIDIOC_STREAMON, &type) < 0) { perror("STREAMON"); return 1; }

    /* ---------- ⑤ 等帧 → 出队 → 存文件 ---------- */
    fd_set fds; FD_ZERO(&fds); FD_SET(fd, &fds);
    struct timeval tv = { .tv_sec = 2, .tv_usec = 0 };  // 2 秒等不到帧就是链路有问题
    if (select(fd + 1, &fds, NULL, NULL, &tv) <= 0) {
        fprintf(stderr, "等帧超时:检查摄像头/驱动/格式\n"); return 1;
    }
    struct v4l2_buffer b = {0};
    b.type   = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    b.memory = V4L2_MEMORY_MMAP;
    if (xioctl(fd, VIDIOC_DQBUF, &b) < 0) { perror("DQBUF"); return 1; }

    FILE *fp = fopen(out, "wb");
    fwrite(bufs[b.index], 1, b.bytesused, fp);  // bytesused 才是本帧有效长度
    fclose(fp);
    printf("已保存 %u 字节到 %s (缓冲 #%u)\n", b.bytesused, out, b.index);

    /* 连续采集的话:处理完 QBUF 还回去,回到 select 继续循环;这里直接收尾 */
    xioctl(fd, VIDIOC_STREAMOFF, &type);
    for (unsigned i = 0; i < req.count; i++) munmap(bufs[i], lens[i]);
    close(fd);
    return 0;
}
```

抓到的是裸 YUYV 数据,普通看图软件打不开,用 ffmpeg 转成 PNG 验证:

```bash
ffmpeg -f rawvideo -pixel_format yuyv422 -video_size 640x480 -i frame.yuv frame.png
```

**在哪测**(对照 `00_环境与测试指南/WSL与虚拟机测试指南.md` 的思路):WSL2 默认没有 `/dev/video0`。三个选择——(a) 用 `usbipd-win` 把 USB 摄像头直通进 WSL(需 WSL 内核带 UVC,可能要自编内核,折腾);(b) Ubuntu 虚拟机接 USB 摄像头,最省事;(c) 虚拟机里 `sudo modprobe vivid` 加载内核自带的虚拟摄像头驱动,无硬件也能生成测试图像。辅助工具:`sudo apt install v4l-utils` 后用 `v4l2-ctl --list-devices`、`v4l2-ctl -d /dev/video0 --list-formats-ext` 查设备与支持格式。

### 5.3 ALSA:音频播放的概念流程

ALSA 是内核音频子系统 + 用户态库 libasound。播放的概念流程(录音对称,把 writei 换 readi):

```
snd_pcm_open("default", PLAYBACK)      打开 PCM 设备(类比 open 串口)
→ 设置硬件参数                          采样率/位宽/声道/访问方式(类比 termios 配波特率)
→ snd_pcm_writei(pcm, buf, frames)     按"帧"写入交错采样(1帧 = 各声道各1采样)
→ snd_pcm_drain / close                排空缓冲再关闭,否则尾音被截断
```

最小可跑示例(WSLg 的音频由 PulseAudio 桥到 Windows,能直接出声):

```c
// sine_play.c —— 播 1 秒 440Hz 正弦音
// 编译: gcc sine_play.c -o sine_play -lasound -lm  (需 sudo apt install libasound2-dev)
#include <alsa/asoundlib.h>
#include <math.h>

int main(void) {
    snd_pcm_t *pcm;
    if (snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0) {
        fprintf(stderr, "打不开音频设备\n"); return 1;
    }
    // 一步设参:S16 小端/交错/单声道/44100Hz/允许软件重采样/缓冲 500ms
    if (snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE,
                           SND_PCM_ACCESS_RW_INTERLEAVED,
                           1, 44100, 1, 500000) < 0) {
        fprintf(stderr, "设参失败\n"); return 1;
    }
    static short buf[44100];                       // 1 秒的采样
    for (int i = 0; i < 44100; i++)
        buf[i] = (short)(8000 * sin(2 * M_PI * 440 * i / 44100.0));

    snd_pcm_sframes_t n = snd_pcm_writei(pcm, buf, 44100);  // 阻塞写
    if (n < 0) snd_pcm_recover(pcm, (int)n, 0);   // underrun(-EPIPE)标准恢复手段
    snd_pcm_drain(pcm);                           // 等播完
    snd_pcm_close(pcm);
    return 0;
}
```

概念上要记住的只有两件事:**underrun**(应用喂数据不及时,声卡饿了,报 -EPIPE,需 recover 后重喂——音频版的"实时性约束")和 **period/buffer** 两级缓冲(period 是声卡每次搬运的粒度,决定延迟;buffer 是总容量,决定抗抖动)。命令行工具 `aplay -l` 列设备、`aplay test.wav` 放音、`arecord` 录音,排错先用它们隔离"是设备问题还是代码问题"。

### 5.4 GStreamer:管道思想与一条实用命令

工程里很少有人从 V4L2/ALSA 裸写整条多媒体链路——采集、转格式、编码、封装、推流,每一环都是深坑。GStreamer 把每一环做成**插件元素(element)**,你用"管道"把它们拼起来,数据自动流动:

```
v4l2src → videoconvert → x264enc → h264parse → mp4mux → filesink
(采集)    (像素格式转换)  (H.264编码) (码流整理)  (MP4封装)  (写文件)
```

元素之间通过 pad 连接,连接时自动做 **caps 协商**(双方商定像素格式/分辨率/帧率,谈不拢就报 not-negotiated——GStreamer 排错第一定律:先查 caps)。这个模型和你写的"epoll 服务器里模块间用环形缓冲传数据"是同构的,只是框架替你管理了线程、缓冲与格式协商。

先用命令行工具体验(不写代码就能验证整条链路,这也是工程中的标准调试手段):

```bash
sudo apt install -y gstreamer1.0-tools gstreamer1.0-plugins-good \
                    gstreamer1.0-plugins-base gstreamer1.0-plugins-ugly

# 无摄像头也能跑:测试源出彩条,弹窗显示(WSLg 可用)
gst-launch-1.0 videotestsrc ! videoconvert ! autovideosink

# 实用管道:摄像头采集 → H.264 编码 → 存 MP4
# 注意结尾的 -e:Ctrl+C 时发送 EOS 让 mp4mux 写完索引,否则文件损坏打不开
gst-launch-1.0 -e v4l2src device=/dev/video0 \
    ! video/x-raw,width=640,height=480 \
    ! videoconvert ! x264enc tune=zerolatency \
    ! h264parse ! mp4mux ! filesink location=out.mp4
```

**面试高频**:嵌入式上 GStreamer 的核心价值是**硬件加速的透明接入**——把 `x264enc`(CPU 软编,板上根本跑不动 1080p)换成厂商插件(如 V4L2 M2M 硬件编码器的 `v4l2h264enc`,或 RK 平台的 `mpph264enc`),管道其余部分一行不改,编码就交给了 SoC 里的硬编单元。安防岗 JD 里的"熟悉 GStreamer/编解码"指的就是这套玩法,配合 RTSP(`rtspsrc`/rtsp-server)就是 IPC 摄像机的软件骨架。

### 5.5 这个方向的岗位画像

| 细分 | 代表公司类型 | 核心技术栈 | 与本仓库主线的衔接 |
|---|---|---|---|
| 安防/视频 | 海康、大华、宇视及供应链 | V4L2、ISP 调参、H.264/265 编解码、RTSP/GB28181 推流、GStreamer/FFmpeg | epoll 网络编程直接复用(流媒体服务本质是并发 socket);systemd 服务化同样必备 |
| 机器视觉/工业相机 | 检测设备、读码器厂商 | V4L2/GenICam 采集、图像预处理、和算法团队的接口(共享内存传帧) | mmap/共享内存 IPC 是日常;`06` 的 shm 练习就是雏形 |
| 音频设备 | 会议系统、对讲、声学厂商 | ALSA、回声消除/降噪 pipeline、蓝牙音频 | 实时性思维与 RTOS 经验加分 |
| 车载影像 | 环视/行车记录/DMS | 多路 V4L2、ISP、GPU 合成上屏(与 GUI 线交叉) | 唯一和 GUI 线交叉的细分:采集完还要渲染 |

画像总结:这条线**代码形态最像系统编程**(fd、ioctl、mmap、零拷贝、时间戳同步),数学/视觉算法由算法岗负责,应用岗负责把数据通路搭稳、跑满帧率不丢帧。喜欢主线那种"和内核打交道"手感的人,选这条最顺。

### 5.6 常见坑与排错表(多媒体)

| 坑 | 现象 | 正解 |
|---|---|---|
| S_FMT 请求的格式没被驱动接受,代码却按请求值算帧大小 | 图像花屏/错位 | S_FMT 会把实际生效值写回结构体,一切以返回的 width/height/sizeimage 为准 |
| 开流前没把缓冲 QBUF 入队 | DQBUF 永远阻塞/select 超时 | 第④步顺序固定:REQBUFS→每块 QUERYBUF+mmap+QBUF→STREAMON,漏一步都取不到帧 |
| 连续采集时 DQBUF 后忘了 QBUF 还回去 | 采几帧后再也等不到新帧 | 缓冲是循环使用的:处理完立刻还队;缓冲不够还会加剧丢帧 |
| 抓下来的 .yuv 用看图软件打不开就以为失败 | 误判程序有 bug | 裸数据没有文件头,用 5.2 节的 ffmpeg 命令转 PNG 验证 |
| WSL2 里找不到 /dev/video0 | open 报 ENOENT | WSL 默认无摄像头直通:用虚拟机 + USB 摄像头,或虚拟机里 `modprobe vivid` 造虚拟设备 |
| ALSA 播放断续有咔哒声 | writei 返回 -EPIPE | underrun:喂数据线程被阻塞了;加大 buffer、提高喂数优先级、用 snd_pcm_recover 恢复 |
| gst-launch 录 MP4 后文件打不开 | 播放器报文件损坏 | 忘加 `-e`:Ctrl+C 没发 EOS,mp4mux 没写 moov 索引。录制管道必带 -e |
| GStreamer 报 not-negotiated | 管道起不来 | caps 谈崩:相邻元素格式对不上,中间插 videoconvert/audioconvert,或用 caps filter 显式指定;`GST_DEBUG=3` 看协商日志 |

---

## 六、方向选择建议与学习路线草案

### 6.1 选择建议表

| 你的情况 | 建议方向 | 理由 |
|---|---|---|
| 目标车载/医疗大厂,能接受 2~3 个月学习投入,C++ 底子好(读过 `01` 的两篇 C++ 进阶) | **Qt(Widgets 起步,补 QML)** | 岗位量最大、天花板最高;C++ 能力直接变现;许可证与架构问题都是面试展示点 |
| 有 STM32/LVGL 经历,目标工控/消费小屏,想 2~4 周内让作品集里有 GUI | **LVGL** | 迁移成本最低,PC 模拟器开发体验好,MIT 许可证无负担;"MCU+Linux 一套 GUI 技能"是差异化叙事 |
| 喜欢底层数据通路,目标安防/视觉/音频,对界面美感无执念 | **多媒体(V4L2→GStreamer)** | 技能形态与主线系统编程同构,学习曲线平缓;安防行业需求稳定 |
| 目标岗位不带屏(网关/边缘计算/机器人) | **暂不选,回主线** | 把 `10` 的项目做深(MQTT+systemd+OTA)比广撒网更有效;GUI 可入职后按需补 |
| 拿不准,三个都想碰 | 先 LVGL(1 周)再决定 | LVGL 半天出界面,快速获得"我喜不喜欢写 GUI"的真实体感,再决定是否上 Qt 这条大船 |

一个诚实的提醒:**方向选择的最大变量是目标公司池,不是技术优劣**。投递前去招聘网站搜目标城市的"嵌入式 Qt"、"LVGL"、"V4L2/GStreamer"各有多少岗位,比任何对比表都有说服力。

### 6.2 各方向 4~6 周学习路线草案

**Qt 线(6 周,C++ 先修:`01` 的智能指针/移动语义要熟)**

| 周 | 内容 | 产出 |
|---|---|---|
| 1 | Widgets 基础:布局、常用控件、信号槽吃透(含跨线程连接) | 本文 3.2 示例扩展成多页面 |
| 2 | 模型视图(QAbstractItemModel/QTableView)、样式表 | 温度历史数据表格 + 曲线(自绘) |
| 3 | 事件循环深入、QThread 正确用法、网络(QTcpSocket)或复用你的 epoll 线程 + 信号上报 | 后台线程采集 + UI 展示的完整架构 |
| 4 | QML 入门:元素、布局、属性绑定、状态与动画 | 把第 1 周界面用 QML 重写对比 |
| 5 | QML 与 C++ 混合:上下文属性、注册类型、信号互通 | QML 前端 + C++ MQTT 后端(接 `04` 的 MQTT 客户端) |
| 6 | 上板:厂商 SDK 交叉编译、eglfs 部署、字体/触摸配置、性能观察 | 板上跑通的完整 HMI,写部署记录 |

**LVGL 线(4 周)**

| 周 | 内容 | 产出 |
|---|---|---|
| 1 | 模拟器环境 + 核心概念:对象树、样式、布局(flex/grid)、事件 | 本文 4.3 示例扩展成多屏切换 |
| 2 | 常用控件全过一遍、中文字体制作、图片资源 | 一个像样的仪表盘界面 |
| 3 | Linux 落地:fbdev/DRM 后端交叉编译上板、evdev 触摸、开机自启(systemd,接 `06` 的 daemon 篇) | 板上全屏 HMI 服务 |
| 4 | 数据接入:UI 线程与采集线程的队列设计、接 MQTT/Modbus 真数据(接 `04`) | 端到端作品:传感器→协议→界面 |

**多媒体线(5 周)**

| 周 | 内容 | 产出 |
|---|---|---|
| 1 | V4L2 吃透:本文 5.2 扩展成连续采集、帧率统计、多格式协商 | 命令行采集工具(类 v4l2-ctl 简版) |
| 2 | 采集 + 网络:把帧通过你写过的 epoll TCP 服务器推给多个客户端(接 `06`) | 局域网"土法监控"原型 |
| 3 | GStreamer:命令行玩熟 → appsrc/appsink C API,理解 caps/状态机 | 用 GStreamer 重写第 2 周原型 |
| 4 | 编码与封装:H.264 概念(I/P/B 帧、码率控制)、板上硬编插件、RTSP 出流 | 板上 RTSP 摄像头服务 |
| 5 | ALSA + 音视频同步概念、时间戳;整理项目文档 | 完整作品 + 面试叙事 |

三条线共同的收尾动作:把成果并入 `10_应用项目实战` 的 temperature_monitor 生态(GUI 线做它的前端,多媒体线做它的"视频传感器"),让作品集是**一个有机系统**而不是三个孤立 demo。

---

## 七、本文之后:如何展开

再次明确:**本文是概览,深度刻意止步于"最小可跑 + 选型判断"**。每一节背后都省略了一整本书的内容——Qt 的模型视图与 QML 引擎、LVGL 的样式系统与显示驱动移植、V4L2 的多平面缓冲(MPLANE)与 subdev、GStreamer 的 appsrc/appsink 编程……这些属于"选定方向后"的教程。

当你按第六章做完选择,可以要求把对应方向展开成完整教程,建议的展开粒度:

- **Qt 完整教程**:按 6.2 的六周路线展开,风格对齐 `06_Linux系统编程/epoll并发服务器与TCP分帧.md`(每章完整可编译工程 + 面试题)。
- **LVGL 完整教程**:含 lv_conf.h 逐项解读、显示/输入驱动移植实录、与 FreeRTOS 版差异对照。
- **多媒体完整教程**:V4L2 连续采集/多缓冲/MPLANE、GStreamer C API 实战、RTSP 服务、音视频同步。

在此之前,请至少把本文三个最小示例都亲手跑通——半天时间,换一个不后悔的方向决定,值。

---

## 八、自测题(附参考答案)

**1. 一块 RAM 32MB、无 GPU、SPI 接口 320x240 小屏的 Linux 板要做 HMI,Qt QML、Qt Widgets、LVGL 怎么选?为什么?**

答:选 LVGL。QML 首先出局:scenegraph 依赖 GPU,软件渲染下 32MB RAM 也非常吃紧;Qt Widgets 用 linuxfb 理论可行,但几十 MB 的库对该配置太重,且 SPI 屏刷新带宽低,Qt 全屏重绘代价大;LVGL 核心几百 KB、支持局部刷新(只重绘脏区域,对 SPI 屏是刚需)、可静态编进单个可执行文件,是该资源档位的标准答案。

**2.(面试高频)你们公司做固件签名锁定的医疗设备,能免费用 LGPL 版 Qt 吗?为什么?**

答:不能。LGPLv3 包含"Installation Information"(反 Tivoization)条款:必须保证最终用户能够替换设备中的 LGPL 库并让替换后的库运行。固件签名锁定使用户无法替换 Qt 动态库,不满足该条款,因此只能购买商业授权。这也是医疗/车载行业普遍购买 Qt 商业版的真正原因;而 LVGL 是 MIT 许可,无此问题。

**3.(面试高频)Qt 的信号槽在发射线程与接收对象线程不同时如何工作?这解决了什么经典问题?**

答:默认 Qt::AutoConnection 下,若发射线程不是接收对象的所属线程,连接自动按 QueuedConnection 工作:信号参数被拷贝打包成事件,投递到接收对象所属线程的事件循环,由该线程在处理事件时调用槽。这解决了"工作线程不能直接操作 UI"的问题——采集线程 emit 信号,UI 更新自动被调度到主线程执行,应用代码无需加锁。

**4. moc 是什么?为什么 C++ 需要它才能实现信号槽?没有它会看到什么典型报错?**

答:moc(Meta-Object Compiler)是 Qt 的代码生成器,扫描含 Q_OBJECT 宏的类,生成元对象信息(类名、信号槽表)和信号的发射函数实现——因为标准 C++ 缺少反射机制,无法在运行期按索引/名字调度方法。moc 输出是普通 C++ 代码,与工程一起编译。若 Q_OBJECT 类的 moc 产物没被编译进来(忘开 AUTOMOC,或类定义在 .cpp 却没 `#include "xxx.moc"`),链接期报 `undefined reference to vtable for XXX`。

**5.(面试高频)framebuffer、DRM/KMS、Wayland 三者是什么关系?单应用全屏的嵌入式 HMI 应该用哪个?**

答:framebuffer(/dev/fb0)是最老的显示接口,mmap 直写像素,无 GPU、无 vsync 保证;DRM/KMS 是现代内核标准显示接口,支持多 plane、原子提交、vsync,GPU(EGL/GLES)渲染也经它输出,fbdev 现在只是其兼容层;Wayland 是窗口系统协议,compositor 负责合成多个应用的窗口,底层仍靠 DRM。单应用全屏 HMI 不需要窗口系统:有 GPU 用 Qt eglfs(直压 EGL/DRM)或 LVGL 的 DRM 后端,无 GPU 用 linuxfb/LVGL fbdev;只有多个独立应用需同屏时才引入 Wayland。

**6. LVGL 应用从 STM32 移植到嵌入式 Linux,哪些代码要改,哪些不用?**

答:界面代码(控件创建、样式、事件回调、lv_timer)完全不用改——两端是同一份 LVGL 源码。要换的只有移植层:显示 flush 回调从写 LTDC/SPI 屏换成官方 fbdev/DRM 驱动;输入从触摸 IC 驱动换成 evdev;lv_tick 在 Linux 端口内部取系统时钟,无需 SysTick 喂;主循环从裸机 while/RTOS 任务变成普通进程循环调 lv_timer_handler()。

**7.(面试高频)V4L2 采集为什么用 mmap 缓冲而不是 read?请描述缓冲队列的循环过程。**

答:read 方式每帧都要从内核缓冲拷贝到用户缓冲,1080p 30fps 未压缩流意味着上百 MB/s 的无谓拷贝;V4L2_MEMORY_MMAP 把驱动分配的缓冲直接映射进用户地址空间,取帧零拷贝。循环过程:REQBUFS 申请 N 块缓冲 → 每块 QUERYBUF 拿到 offset 后 mmap → 全部 QBUF 入队 → STREAMON 后驱动依次往队列中的缓冲填帧 → 应用 select/poll 等可读后 DQBUF 出队一块就绪缓冲处理 → 处理完 QBUF 还回队列,如此往复;缓冲在"驱动待填队列"和"应用处理中"两个状态间流转,构成生产者-消费者环。

**8. VIDIOC_S_FMT 之后为什么必须检查结构体的返回内容,而不是直接用自己请求的宽高?**

答:S_FMT 是"协商"而非"命令":驱动不支持请求的分辨率/像素格式时,不会报错,而是修改为最接近的支持值并写回结构体。若应用仍按请求值计算帧大小、解释数据布局,会得到花屏、错位或越界。正确做法:以 ioctl 返回后的 width/height/pixelformat/bytesperline/sizeimage 为准。

**9. ALSA 播放中 underrun 是什么?怎么发生、怎么恢复、怎么预防?**

答:underrun 指声卡消耗数据的速度超过应用写入速度,环形缓冲被抽干,播放中断出现爆音,writei 返回 -EPIPE。成因:喂数线程被调度延迟或阻塞(磁盘 IO、锁)。恢复:snd_pcm_recover()(内部 snd_pcm_prepare)后重新写入。预防:加大 buffer(牺牲延迟换稳)、独立高优先级喂数线程、避免在音频线程做阻塞操作——与实时系统"deadline 思维"一致。

**10.(面试高频)GStreamer 的"管道"模型是什么?嵌入式上它相比自己用 V4L2 + libx264 手写链路的核心优势?**

答:GStreamer 把采集/转换/编解码/封装/输出各环节做成插件元素,元素以 pad 相连组成 pipeline,连接时自动 caps 协商(商定格式),框架统一管理数据流动、线程与缓冲。嵌入式核心优势:硬件加速透明接入——把软编元素(x264enc)换成厂商硬编元素(如 v4l2h264enc),管道其余部分不变,即可把编码卸载到 SoC 硬件单元;另有现成 RTSP/RTP 组件,快速搭出流媒体服务。手写链路则每换一个平台都要重做编码器对接。

**11. `gst-launch-1.0 ... ! mp4mux ! filesink location=out.mp4` 录制后 Ctrl+C,文件打不开,为什么?**

答:没加 `-e` 选项。MP4 的 moov 索引在收到 EOS(end-of-stream)后才写入文件;直接 Ctrl+C 杀掉管道,mp4mux 来不及写索引,文件缺关键结构无法播放。`-e` 让 gst-launch 在收到中断时向管道发送 EOS、等待各元素完成收尾后再退出。

**12. 应用岗简历上,GUI/多媒体方向的项目怎么和本仓库主线能力串成一个故事?**

答:以 temperature_monitor 为骨架讲"端到端":底层用 termios/Modbus 采传感器(04)、服务用 epoll + systemd 常驻(06)、数据经 MQTT 上云(04)、本地 LVGL/Qt HMI 展示并报警(本文 GUI 线)或加一路 V4L2 摄像头做现场画面(本文多媒体线)、CMake 交叉编译部署到 aarch64 板(05)。一个项目覆盖"采集-服务-协议-展示-部署"完整链路,每一环都能被面试官往深处追问而不露怯——这比罗列五个孤立 demo 有说服力得多。
