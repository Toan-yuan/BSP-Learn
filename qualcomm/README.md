# 高通 Qualcomm Snapdragon BSP / 驱动开发知识库

## 概述

本知识库面向在 **Qualcomm Snapdragon** 平台上从事 **BSP（Board Support Package）**、**Linux/Android 内核驱动**、**子系统固件与 IPC**、**启动与刷机**、**设备树与板级配置** 等工作的工程师与学习者。内容以 **Android 开源工程（AOSP）与高通 vendor 树** 为主线，覆盖从 SoC 架构、多处理器子系统、启动链、Fastboot/EDL，到 QSSI/vendor 分离、Code Aurora（CLO）代码获取与典型编译命令的实践要点。

知识库强调：**可检索的概念速查**、**可复现的命令示例**、**与源码路径对应的导航**，便于在 SM8xxx 等主流平台上快速建立“从硬件框图到镜像产物”的整体认知。

---

## 完整目录树（十三个模块）

```
qualcomm/
├── README.md
├── 01-SoC架构总览/
│   ├── 01-Snapdragon平台架构.md
│   ├── 02-BSP与代码结构.md
│   └── 03-子系统与IPC通信.md
├── 02-启动流程/
│   ├── 01-高通启动流程详解.md
│   ├── 02-Fastboot与EDL模式.md
│   └── 03-设备树与板级配置.md
├── 03-内核与驱动体系/
│   ├── 01-MSM内核与驱动分类.md
│   ├── 02-Platform驱动与Device-Tree绑定.md
│   └── 03-调试与崩溃分析入门.md
├── 04-时钟电源与PMIC/
│   ├── 01-时钟子系统与GCC.md
│   ├── 02-RPMh与资源投票.md
│   └── 03-PMIC与Regulator框架.md
├── 05-显示与图形/
│   ├── 01-MDP与DPU架构.md
│   ├── 02-DRM-KMS与高通显示栈.md
│   └── 03-Adreno与图形驱动要点.md
├── 06-多媒体编解码/
│   ├── 01-Venus视频硬件.md
│   ├── 02-Iris与编解码管线.md
│   └── 03-多媒体软件栈与节点.md
├── 07-相机与ISP/
│   ├── 01-Spectra-ISP概述.md
│   ├── 02-CamX与Chi-CDK架构.md
│   └── 03-相机调试与性能.md
├── 08-连接与Modem/
│   ├── 01-MPSS与Modem子系统.md
│   ├── 02-QMI与RIL交互.md
│   └── 03-数据与语音通路概要.md
├── 09-传感器与音频/
│   ├── 01-LPASS与SLPI.md
│   ├── 02-传感器HAL与驱动边界.md
│   └── 03-音频路径与TinyALSA.md
├── 10-安全与TrustZone/
│   ├── 01-TrustZone与QSEE概述.md
│   ├── 02-Secure-Boot与密钥链.md
│   └── 03-TEE应用与HLOS接口.md
├── 11-调试与工具/
│   ├── 01-串口与日志抓取.md
│   ├── 02-性能与启动分析.md
│   └── 03-常用高通调试工具.md
├── 12-构建OTA与定制/
│   ├── 01-全量编译与增量.md
│   ├── 02-OTA与动态分区.md
│   └── 03-OEM定制与overlay.md
└── 13-附录/
    ├── 01-术语对照表.md
    ├── 02-参考链接与文档.md
    └── 03-版本与SoC代号速查.md
```

> 说明：除 `01`、`02` 模块外，其余模块文档为知识库规划条目，可按项目需要逐步补全。

---

## 学习路径

### 入门（建立全局图）

1. 阅读 `01-SoC架构总览` 三篇：弄清 **APPS / ADSP / CDSP / SLPI / Modem** 各自职责与 **NoC、DDR、GIC** 的基本关系。  
2. 阅读 `02-启动流程`：掌握 **PBL → XBL → ABL → Kernel → Init** 与 **Fastboot / EDL** 的差异。  
3. 在 CLO 或厂商镜像环境中，练习 **`adb logcat`、`dmesg`、串口 bootloader 日志** 的抓取。

### 进阶（能改能编）

1. 深入 **设备树层次** 与 **vendor_boot / dtbo** 的对应关系，能定位 `arch/arm64/boot/dts/qcom/` 下 SoC 与板级差异。  
2. 理解 **QSSI + vendor** 分离后，**system 镜像与 vendor 镜像** 的边界及编译产物。  
3. 熟悉 **Remoteproc、Rpmsg、QMI、SMEM、SMP2P、GLINK** 中至少两类的数据路径与典型调试手段。

### 高级（子系统与性能）

1. 针对业务方向深入：**显示（MDP/DPU + DRM）**、**相机（CamX/Chi）**、**多媒体（Venus）**、**音频传感器（LPASS/SLPI）** 或 **Modem（MPSS/QMI）**。  
2. 结合 **SMMU、IOMMU、缓存一致性** 理解 DMA 与硬件加速器访存。  
3. 掌握 **安全启动、防回滚** 对 OTA 与工厂刷机流程的约束。

---

## 关键概念速查表

| 术语 | 简要说明 |
|------|----------|
| **Snapdragon** | 高通移动 SoC 产品线总称，集成 CPU、GPU、DSP、ISP、Modem 等。 |
| **Kryo** | 高通定制或基于 Arm 架构的 CPU 微架构系列名（与 Cortex 系列并存于不同代际）。 |
| **Adreno** | 高通 GPU 品牌，用户空间通常配合 KGSL 等栈使用。 |
| **Spectra** | 高通 ISP 品牌，负责相机传感器数据处理与多摄管线。 |
| **Hexagon** | 高通 DSP 架构名；**ADSP** 常指音频/传统 DSP 侧，**CDSP** 偏向计算视觉/传感器融合等（依平台而异）。 |
| **LPASS** | Low Power Audio Subsystem，低功耗音频子系统，常与 **SLPI** 协同。 |
| **MDP** | Mobile Display Processor，显示处理相关硬件（代际演进中与 **DPU** 概念衔接）。 |
| **DPU** | Display Processing Unit，显示处理单元（SoC 显示管线核心组件之一）。 |
| **Venus** | 视频编解码硬件加速器。 |
| **Iris** | 显示/视频相关 IP 命名（具体代际功能以 TRM/发布说明为准）。 |
| **PMIC** | 电源管理 IC，多路 Buck/LDO、库仑计等，配合 **RPMh** 资源管理。 |
| **RPMh** | Resource Power Manager（hardware），硬件侧资源与电源状态协调机制之一。 |
| **SMMU** | Arm 系统内存管理单元，用于 I/O 虚拟地址转换与权限控制（类似 IOMMU）。 |
| **TrustZone** | Arm 安全世界与非安全世界隔离机制。 |
| **QSEE** | Qualcomm Secure Execution Environment，高通安全执行环境。 |
| **CamX** | 高通相机 HAL3 下层核心框架（Chi 之上/与之配合）。 |
| **Chi-CDK** | Camera Driver Kit，相机特性与 OEM 定制扩展的重要层。 |
| **ADSP** | Audio DSP 子系统侧常见称谓；固件以 **remoteproc** 等方式加载。 |
| **CDSP** | Compute DSP，面向 CV/计算负载（平台相关）。 |
| **SLPI** | Sensor Low Power Island，传感器低功耗岛，运行传感器相关固件。 |
| **MPSS** | Modem 处理器子系统（Modem Processor Subsystem）。 |
| **WPSS** | 可穿戴等平台上的低功耗处理器子系统（依产品定义）。 |
| **NSP** | Neural / 专用加速子系统相关命名（依代际文档）。 |
| **QMI** | Qualcomm Message Interface，结构化消息协议，广泛用于 Modem 与 HLOS 通信。 |
| **IPC Router** | 内核中多宿主 IPC 路由框架，与 QMI 等结合使用。 |
| **SMEM** | Shared Memory，跨处理器共享内存区域与分配机制。 |
| **SMP2P** | Shared Memory Point to Point，基于 SMEM 的通知与点对点通道。 |
| **GLINK** | 高通链路层抽象，承载 QMI 等上层协议。 |
| **PIL** | Peripheral Image Loader，外设/子系统镜像加载与校验相关组件。 |
| **QSSI** | Qualcomm Single System Image，Android 通用 system 侧镜像/仓库集合（与 vendor 分离）。 |
| **Vendor** | 厂商定制分区与闭源二进制、HAL、内核模块等所在侧。 |
| **NoC** | Network on Chip，片上网络互连各类主设备与内存子系统。 |
| **GIC** | Generic Interrupt Controller，Arm 体系常用中断控制器（如 GICv3）。 |
| **CDT** | Configuration Data Table，板级配置数据（存储与引导使用场景依平台而定）。 |
| **DTBO** | Device Tree Blob Overlay，设备树叠加层，用于同一内核支持多硬件变体。 |

---

## 高通平台开发环境说明

### QSSI 与 vendor 分离

Android 10 以后，高通方案普遍采用 **通用 system（QSSI）** 与 **厂商 vendor** 分离构建：  

- **system.img / system_ext / product** 等可由 QSSI 树产出，强调通用性与升级节奏。  
- **vendor、odm、vendor_boot、dtbo、vendor_dlkm** 等包含 SoC 专用驱动、闭源库、相机/显示/多媒体二进制，与具体机型强相关。  

开发时需明确：**改内核设备树** 多在 **kernel/msm-xxx + vendor kernel modules**；**改 HAL** 多在 `vendor/qcom/proprietary` 或 OEM 仓库。

### Code Aurora Forum（CLO）与代码获取

高通历史开源入口为 **Code Aurora Forum（现多整合至 Chipcode 等渠道，以官方当前说明为准）**。典型流程概念如下：

```bash
# 安装 repo 工具后，初始化 manifest（示例，具体 URL 与分支以官方发布为准）
mkdir ~/qcom-android && cd ~/qcom-android
repo init -u git://codeaurora.org/platform/manifest.git -b <branch> -m <manifest.xml>
repo sync -j$(nproc)
```

**manifest** 描述多 Git 仓库的修订与路径；**repo sync** 拉取整套树。厂商客户常在内部分支上叠加 **chip-specific manifest** 与二进制包（BSP 发布包）。

### 建议本地环境

- **Linux x86_64** 主机，充足磁盘（整树同步常数百 GB 量级视配置而定）。  
- 官方推荐 **JDK、Python、clang/llvm、预编译 gcc** 等以平台发布 **build guide** 为准。  
- 设备侧常备 **adb、fastboot**，量产线常备 **QPST/QFIL** 等（EDL 场景）。

### 版本矩阵与分支策略（实践提示）

同一 **SoC** 在不同 OEM 项目上会对应 **不同内核小版本、不同 CAMX/视频固件、不同 Modem NVM**。知识库中的路径示例（如 `kernel/msm-5.10`）仅为说明，**务必以当前 manifest 与发布说明为准**。建议在团队内维护一张 **“芯片代号 — LA 版本 — Kernel 版本 — Android 大版本”** 对照表，避免跨项目复制命令时 **分区名与编译目标** 不一致。

### 与仓库内其他主题的衔接

若你同时学习 **相机、视频、GPU** 等子目录文档，建议交叉顺序：**01 SoC 总览 → 02 启动与设备树 → 具体子系统**。这样可在阅读 **CamX/Venus** 时联想到 **CDSP、SMMU、ION** 在内核侧的对应关系。

### 文档约定

文中 **命令示例** 默认在 **Linux 主机** 或 **adb shell** 下执行；**分区名、product 名** 需替换为实际工程值。涉及 **解锁 bootloader、EDL 线刷** 的操作可能导致 **数据丢失或无法开机**，请在 **工程机与已备份 NV** 的前提下进行。

### 常见问题（FAQ）

**问：应用开发是否需要读 BSP？**  
涉及 **相机帧率、显示同步、传感器后台、功耗** 时，了解 **HAL 与 DSP 卸载路径** 能减少无效扯皮。至少完成 **入门学习路径** 中的 **01、02 模块**。

**问：GKI 后内核改动怎么落地？**  
优先走 **KMI 稳定符号**；设备专用逻辑倾向 **vendor_dlkm + DTS**。具体限制以 **高通 GKI 发布说明** 为准。

**问：如何区分 Modem 问题与 AP 问题？**  
对照 **`logcat -b radio`** 与 **`dmesg` 中 QMI/SSR** 时间线；**SSR 与掉网同步** 时先查 **Modem 固件与射频**。

**问：repo sync 很慢怎么办？**  
**浅克隆、本地 mirror、SSD、固定 `-j`**；避免在 **机械硬盘** 上全量同步多仓。

**问：改 DTS 的最小验证链？**  
**dtc 无告警 → 刷 dtbo/boot → /proc/device-tree 核对 → dmesg 确认 probe**。

**问：高通文档与 TRM 从哪里获取？**  
**NDA 客户** 通常从 **高通支持门户 / Chipcode** 下载；**公开信息** 以 **开发者文档、Android 开源树、内核邮件列表** 为主。本知识库 **不替代官方文档**，仅作 **结构化索引**。

**问：学习顺序能否只读相机专题？**  
可以，但建议在 **不懂开机与外设枚举** 时，回到 **本库 01、02 模块** 补齐 **DTS 与启动链**，否则 **Bring-up 类问题** 容易陷入 **“只调 HAL 不见效”** 的困境。

---

*本 README 随知识库模块扩展持续更新。*
