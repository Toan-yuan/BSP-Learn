# Android 系统开发知识库总览

本知识库面向 **Android / AOSP 系统层** 学习与工程实践，覆盖从架构分层、启动链路、Init/Zygote/SystemServer，到 HAL、Treble、HIDL/AIDL、SELinux 与编译输出的完整脉络。文档以简体中文撰写，强调「分层—进程—IPC—镜像—策略」五维对照，便于与厂商 BSP、多媒体栈（Camera/Display/Codec）知识库交叉阅读。

---

## 概述：Android 系统开发全面知识体系

Android 不是「单体式应用框架」，而是运行在 Linux 内核之上的 **分层操作系统**：应用通过 Framework API 访问系统服务；系统服务经 Binder 与 Native 守护进程、HAL、内核驱动协作；Treble/GKI 将 **厂商代码与 Google 平台边界** 固化，使 OTA 与 GSI 验证成为可能。系统开发者的核心能力包括：读懂 AOSP 目录与 Soong 构建、跟启动与 init 属性、理解 Zygote/SystemServer 服务拓扑、能写/集成 HAL 与 sepolicy、能分析 SurfaceFlinger/MediaCodec 等与图形、编解码相关的跨进程数据通路。

---

## 完整目录树（13 模块）

下列 13 个模块构成推荐的知识地图；其中 **01～03 模块（系统架构、启动流程、HAL 开发）** 已按 **2000～3000 字规模** 习作完成；同仓库下若另有 **Framework、图形、多媒体、电源、安全、性能、OTA** 等扩展目录，可与本 README **术语表与学习路径** 交叉阅读。

```
android/
├── README.md                          # 本文件：总览与术语表
├── 01-系统架构总览/
│   ├── 01-Android系统架构.md
│   ├── 02-AOSP源码结构.md
│   └── 03-进程模型与通信.md
├── 02-启动流程/
│   ├── 01-完整启动流程.md
│   ├── 02-Init进程详解.md
│   └── 03-Zygote与SystemServer.md
├── 03-HAL层开发/
│   ├── 01-HAL架构与Treble.md
│   ├── 02-HIDL开发详解.md
│   ├── 03-AIDL-HAL开发详解.md
│   └── 04-HAL实战案例.md
├── 04-Framework与系统服务/            # 【规划】AMS/WMS/PMS/Input 等
├── 05-Native运行时与Bionic/            # 【规划】ART、JNI、linker、libc
├── 06-Linux内核与驱动模型/            # 【规划】GKI、模块、设备树
├── 07-图形显示与合成/                 # 【规划】SF、HWC、Gralloc、BQ
├── 08-多媒体与Codec/                  # 【规划】MediaCodec、OMX、C2
├── 09-安全与SELinux/                  # 【规划】sepolicy、AVB、密钥存储
├── 10-OTA分区与更新/                  # 【规划】A/B、动态分区、VABC
├── 11-构建设备移植与Vendor/           # 【规划】BoardConfig、overlay
├── 12-性能调试与稳定性/               # 【规划】systrace、bugreport
└── 13-参考资料与规范/                 # 【规划】CDD、VTS、链接汇总
```

---

## 学习路径

### 入门（建立心智模型）

1. 阅读 `01-系统架构总览/01-Android系统架构.md`，画出 **应用 → Framework → Native → HAL → 内核** 调用方向。  
2. 跟随 `02-启动流程/01-完整启动流程.md`，用时间轴串起 **Bootloader → kernel → init → zygote → system_server → Launcher**。  
3. 在真机或模拟器上执行 `adb shell getprop`、`dumpsys activity`、`ps -A | head`，对照文档中的进程角色。

### 进阶（能改能编）

1. 完成 `02-AOSP源码结构.md` 中的 **repo 同步、lunch、编译单模块** 练习。  
2. 精读 `03-进程模型与通信.md` 与 `03-HAL层开发/`，实现最小 HAL 或修改 `init.rc` 与 sepolicy 片段。  
3. 会用 `logcat`、`dmesg`、`tombstone` 将崩溃与权限拒绝（avc denied）关联到具体服务与策略。

### 高级（平台与厂商边界）

1. 掌握 Treble：VINTF manifest、compatibility matrix、VNDK 符号约束与 GSI 刷机验证。  
2. 理解 GKI：内核接口稳定面、Vendor DLKM、`modules.load` 与 OTA 回滚。  
3. 能设计 **AIDL HAL 迁移**、Mainline/APEX 模块交互，以及 A/B OTA + dm-verity/AVB 下的镜像布局。

---

## 关键概念速查表（30+）

| 术语 | 一句话说明 |
|------|------------|
| **Android** | 基于 Linux 的移动与嵌入式操作系统软件栈与生态。 |
| **AOSP** | Android Open Source Project，可构建的开放源代码基线。 |
| **Treble** | 将 Framework 与 Vendor 解耦的项目化架构，含 VNDK/VINTF/GSI 等。 |
| **HAL** | Hardware Abstraction Layer，硬件能力对 Framework 的稳定接口实现。 |
| **HIDL** | HAL Interface Definition Language，.hal 定义、hidl-gen 生成 Binder 化 HAL。 |
| **AIDL** | Android Interface Definition Language，系统与 HAL 侧接口定义语言。 |
| **Binder** | Android 主要 IPC 机制：内核驱动 + 用户态代理/存根 + ServiceManager。 |
| **Zygote** | 预加载 ART/资源的模板进程，fork 出应用与 system_server。 |
| **SystemServer** | 承载 ActivityManager、WindowManager、PackageManager 等系统服务的进程。 |
| **AMS** | ActivityManagerService，四大组件生命周期与任务栈管理。 |
| **WMS** | WindowManagerService，窗口层级、布局与输入分发协作。 |
| **PMS** | PackageManagerService，包扫描、权限、安装与组件解析。 |
| **SurfaceFlinger** | 系统合成器，消费 BufferQueue 输出屏幕帧。 |
| **HWComposer** | HWC，硬件合成抽象，减轻 GPU/CPU 合成负担。 |
| **Gralloc** | Graphic Allocator，分配图形缓冲区（及元数据），与 Ion/dmabuf 等衔接。 |
| **BufferQueue** | 生产者-消费者队列，连接解码器/Camera 与 Surface/SurfaceFlinger。 |
| **MediaCodec** | Java/Native API，经 MediaCodecService 与 HAL Codec2/OMX 交互。 |
| **SELinux** | 强制访问控制，sepolicy 定义域与类型，限制进程与文件访问。 |
| **dm-verity** | 块设备完整性校验，常与 AVB 配合防篡改。 |
| **A/B OTA** | 双分区无缝更新，降低更新失败变砖风险。 |
| **GKI** | Generic Kernel Image，通用内核镜像与稳定 KMI 思路。 |
| **Vendor DLKM** | 厂商以可加载模块形式交付的内核驱动（与 GKI 内核分离）。 |
| **init.rc** | init 解释的配置脚本：服务、动作、触发器与命令。 |
| **sepolicy** | SELinux 策略源文件（.te、file_contexts 等），编译进镜像。 |
| **VNDK** | Vendor NDK，供 vendor 进程使用的受限系统库快照。 |
| **GSI** | Generic System Image，通用系统镜像，用于 Treble 兼容性验证。 |
| **VINTF** | Vendor Interface，manifest 描述设备提供的 HAL/内核版本等事实。 |
| **ServiceManager** | Binder 服务注册与查找的上下文管理器（`sm`）。 |
| **HwBinder** | HIDL 使用的 Binder 域，与设备侧 HAL 进程通信。 |
| **VndBinder** | vendor 进程间通信使用的 Binder 域。 |
| **APEX** | 可更新的组件打包格式，Mainline 以此交付系统模块。 |
| **Mainline** | Google Play 系统更新机制，部分模块独立于完整 OTA。 |

---

## ASCII：分层与 IPC 总览

```
+------------------+     Binder      +-------------------+
|   Applications   | <-------------> | Framework (Java)   |
+------------------+                 +-------------------+
        |                                      |
        | JNI / NDK                            | Binder / HIDL / AIDL
        v                                      v
+------------------+                 +-------------------+
| Native Daemons   | <-------------> | HAL Implementations|
| (audioserver...) |    HwBinder     | (vendor/bin/hw/*)  |
+------------------+                 +-------------------+
        |                                      |
        +------------------+-------------------+
                           |
                     Linux Kernel
              (Binder driver, drivers, LSM/SELinux)
```

---

## 使用建议

- 单篇文档篇幅控制在 **约 2000～3000 字**（汉字），适合一次专注阅读；更深内容请结合 AOSP 源码与官方 CDD/VTS 文档。  
- 修改系统镜像前务必备份，并在可恢复环境（工程机、GSI、fastboot）验证 **boot/system/vendor** 三者版本匹配与 AVB 状态。

---

## 与仓库内其它章节的衔接说明

本目录除上述 **01～03 核心模块** 外，还可与 **Framework 层、图形显示、多媒体、电源管理、调试工具、OTA、定制开发** 等扩展章节交叉阅读：例如 **SurfaceFlinger / HWComposer** 对应图形栈；**MediaCodec** 对应编解码服务与 Codec HAL；**OTA 与动态分区** 对应 **super 分区、虚拟 A/B（VABC）** 等现代升级形态。阅读时建议始终回到 **「进程边界 + 镜像分区 + SELinux 域」** 三要素，避免只改 Java 或只改内核却忽略 **vendor manifest** 与 **策略一致性**。

---

## 学习方法与常见误区

**误区一：只记名词不画数据流。** 正确做法是对每个子系统画出 **从 App 到 HAL 再到驱动** 的箭头，并标出 **Binder 调用点** 与 **共享 buffer 传递点**。**误区二：在 user 构建上调试却套用 userdebug 行为。** 权限、优化与日志开关不同，结论可能相反。**误区三：忽略版本冻结。** Treble 下 **接口版本、VINTF、matrix** 与 **SDK 级别** 强相关，跨版本 cherry-pick 必须做 **兼容性矩阵** 与 **开机冒烟**。

---

## 术语补充（工程现场高频）

| 术语 | 补充说明 |
|------|----------|
| **CDD** | Compatibility Definition Document，兼容性定义，约束设备行为。 |
| **CTS / VTS** | 兼容性测试与厂商接口测试，发布前常用门禁。 |
| **AVB** | Android Verified Boot，验证启动链与 vbmeta。 |
| **Dynamic Partition** | 逻辑分区，运行时由 **LP** 管理映射。 |
| **Vendor Interface Object** | VINTF 运行时对象，供系统查询设备能力。 |
| **Compat Matrix** | Framework 对设备能力与 HAL 版本的要求集合。 |

---

## 推荐阅读顺序（二周速成示例）

第 1～3 天：**系统架构总览三篇** + 真机 `adb shell` 命令对照；第 4～6 天：**启动流程三篇** + 抓取一次完整开机 `logcat`；第 7～10 天：**HAL 四篇** + 阅读同机型一个 **现成 HAL** 的 `Android.bp` 与 `init.rc`；第 11～14 天：任选 **图形或多媒体** 扩展章节，完成 **一次跨层 trace**（perfetto）并写半页笔记。该节奏强调 **动手验证**，与纯阅读 AOSP 文档互补。

---

## 分层记忆法：从「问题现象」反查

遇到 **黑屏** 优先怀疑 **SurfaceFlinger / HWComposer / 显示 HAL / 电源背光**；遇到 **无声音** 走 **audioserver / Audio HAL / 策略路由**；遇到 **相机打不开** 查 **cameraserver / Camera Provider / Camera HAL / 权限**；遇到 **开机卡 Logo** 先分 **内核是否起来、init 是否进二阶段、zygote 是否 fork、system_server 是否注册关键服务**。把现象映射到 **层**，再映射到 **进程与日志 tag**，可显著缩短 **漫无目的 grep** 的时间。

---

## 现场工具箱（速记）

`adb shell getprop`、`dumpsys SurfaceFlinger`、`dumpsys activity`、`dumpsys package`、`logcat -b events`、`dmesg`、`tombstone`、`perfetto`、`simpleperf`、`lshal`、`service list` 构成 **九成日常排障组合**。牢记：**Java 异常栈不等于根因**，很多根因在 **Native 崩溃、Binder 超时、SELinux avc**。

---

## 版本与分支提示

Android **大版本** 间 **init、Treble、GKI、分区方案** 差异显著；本文描述以 **通用概念** 为主，落地时请 **以目标分支官方文档与设备 BoardConfig 为准**。引用 AOSP 路径时注意 **tag 与 master** 可能不一致。

---

## 场景化索引：问题 → 文档

**刷机后无法开机**：先看 **启动流程三篇** 与 **OTA/AVB** 扩展；**HAL 服务找不到**：看 **HAL 架构 + manifest**；**权限拒绝无 Java 栈**：看 **进程通信 + SELinux** 扩展；**多媒体花屏卡顿**：看 **图形/多媒体** 扩展并与 **BufferQueue、Gralloc** 术语对照本 README。

---

## 协作与评审建议

团队内可约定 **「任何 Framework 提交必须注明是否影响 HIDL/AIDL 声明」**、**「任何 vendor 提交必须附 lshal 与开机 log 片段」**。评审者用本 README **术语表** 快速对齐 **语言与边界**，减少 **跨组沟通成本**。

---

## 持续更新说明

Android 平台仍在演进：**AIDL HAL、GKI、虚拟分区** 等会持续迭代；本知识库条目应 **随项目基线升级** 复核一次 **路径名、命令与属性**。若你发现 **与当前 AOSP 不一致** 之处，应以 **官方文档与设备源码** 为准并在笔记中记录 **版本号**。
