# Android 系统架构总览

Android 系统采用 **分层架构**：上层应用不直接操作内核，而是通过 Framework API、系统服务、Native 守护进程与 HAL，将请求逐步下放到驱动与硬件。理解各层 **职责边界** 与 **通信机制**，是阅读 AOSP、调试死机/权限/性能问题的第一步。

---

## 分层模型：Applications → Framework → Native/Runtime → HAL → Linux Kernel

```
+------------------------------------------------------------------+
|  Applications  |  Launcher, Settings, 第三方 App, System UI      |
+----------------+-------------------------------------------------+
|  Framework     |  ActivityManager, WindowManager, PackageManager |
|  (Java/Kotlin) |  ContentProvider, View System, Resource Mgr    |
+----------------+-------------------------------------------------+
|  Native/       |  surfaceflinger, audioserver, cameraserver,    |
|  Runtime       |  mediaserver, logd, ART + bionic + linker      |
+----------------+-------------------------------------------------+
|  HAL           |  Camera HAL, Audio HAL, Lights HAL, ...       |
|  (HIDL/AIDL)   |  实现位于 vendor 或 device 树                   |
+----------------+-------------------------------------------------+
|  Linux Kernel  |  调度、内存、Binder 驱动、设备驱动、SELinux LSM |
+------------------------------------------------------------------+
```

### Applications 层

负责用户交互与业务逻辑，通过 **Binder** 调用 `ActivityManager`、`PackageManager` 等系统服务。应用进程均由 **Zygote fork**，共享预加载的 ART 运行时与基础类库，以缩短冷启动时间。

### Framework 层

以 Java/Kotlin 服务为主，运行在 **system_server** 进程（及少数独立进程）。提供四大组件抽象、窗口与输入、权限模型、通知与多媒体高层 API。Framework 与 Native 通过 JNI、Binder、AIDL/HIDL 桥接。

### Native / Runtime 层

包含 **ART**（Dex 字节码执行）、**bionic**（C 库）、**linker** 与各类 Native 守护进程。例如 **SurfaceFlinger** 负责合成显示缓冲；**cameraserver** 协调 Camera Provider 与 HAL；**audioserver** 管理音频策略与 Audio HAL。该层直接体现 **性能敏感路径**（图形、音视频、传感器数据通路）。

### HAL 层

**硬件抽象层** 将厂商驱动能力封装为稳定接口。Treble 之后，HAL 多实现为 **Binder 化服务**（HIDL 或 AIDL），运行在独立 vendor 进程，通过 **HwBinder** 与 Framework/Native 通信，便于 **GSI + Vendor** 组合验证。

### Linux Kernel 层

提供进程调度、内存管理、网络与块设备、**Binder IPC 驱动**、电源管理等。**SELinux** 作为 LSM 模块在内核中强制执行 **sepolicy** 策略，限制跨域访问。

---

## Treble 架构：VNDK、GSI、VINTF

Treble 的核心目标是 **解耦 OS 与 Vendor**，使 OEM 能独立更新其中一侧。

```
     +-------------+         +-------------+
     |   System    |  VINTF  |   Vendor    |
     |  (GSI 可替换)| <-----> |  HAL/驱动   |
     +-------------+         +-------------+
            |                        |
            +-------- 稳定接口 --------
```

- **VNDK（Vendor NDK）**：向 vendor 侧提供一组 **版本化、受限** 的系统共享库，避免 vendor 直接链接任意 framework 私有符号导致碎片化。  
- **GSI（Generic System Image）**：通用系统镜像，刷入兼容 Treble 的设备可验证 **Vendor 与 Framework 接口契约**。  
- **VINTF（Vendor Interface）**：通过 **manifest**（设备声明提供的 HAL/内核版本）与 **compatibility matrix**（Framework 要求的能力）做 **矩阵匹配**，不匹配时可能导致开机失败或功能降级。

---

## GKI（Generic Kernel Image）

GKI 强调 **内核通用镜像** 与 **厂商扩展分离**：Google 维护稳定内核接口面（KMI 思想），厂商以 **Vendor DLKM**（可加载内核模块）或限定接口交付驱动，减少「每机一整棵内核树」的维护成本，并利于 OTA 与长期安全补丁合并。

---

## 模块化设计：APEX 与 Mainline

**APEX** 将系统组件（如网络、媒体相关模块）打包为 **可单独更新** 的单元，配合 **Mainline** 经应用商店渠道推送，部分能力无需等待完整系统 OTA。架构上仍受 **分区、签名、兼容性测试** 约束，与 Treble 分层并行存在。

---

## 各层通信机制小结

| 场景 | 典型机制 |
|------|----------|
| App ↔ 系统服务 | Binder + AIDL 生成 Stub/Proxy |
| system_server ↔ HAL | HIDL HwBinder 或 AIDL HAL（新趋势） |
| Native 守护进程 ↔ HAL | 同上；部分 Same-process HAL 在进程内直接链接 |
| 同进程 Java↔C | JNI |
| 大数据块（图形/多媒体） | **BufferQueue**、共享内存（ashmem、memfd）、Gralloc 分配的 buffer handle |
| 属性与启动编排 | **init**、`init.rc`、**属性系统**（`getprop`/`setprop`） |

## ASCII：一次图形帧的简化数据路径

```
App UI (CPU/GPU)
      |
      v
 BufferQueue (producer)
      |
      v
 SurfaceFlinger  <--- HWComposer (可选硬件合成)
      |
      v
   Display Driver
```

---

## 实践建议

1. 对照本机执行：`adb shell service list` 观察注册的系统服务；`lshal`（若可用）列出 HAL 实例。  
2. 修改 HAL 或新增服务时，同步考虑 **VINTF manifest** 与 **sepolicy**，否则易出现服务起不来或 avc denied。  
3. 学习路径上先 **固定一层**（如只跟启动或只跟 Camera HAL），再跨层串联，避免同时陷入 Java Framework 与内核驱动两处细节。

---

## OEM 定制与「边界」意识

厂商常在 **Framework**（`frameworks/base` overlay、`services` 分叉）、**product 分区**（特性开关、预装应用）、**vendor**（HAL、闭源库、相机算法）与 **内核**（驱动、DT）四层动手。Treble 与 GKI 的精神是：**越靠近上层业务，越应减少对接口契约的破坏**；越靠近 vendor/kernel，越要重视 **VINTF 声明、DLKM 加载顺序与 KMI 约束**。现场集成时，建议维护一份 **「本机型差异表」**：记录 **额外系统服务、额外 HAL、额外 init 服务、额外 sepolicy 域** 四类增量，OTA 评审时逐条核对。

---

## 性能与功耗视角（与分层对照）

**卡顿** 多发生在 **主线程 Binder 同步调用过长**、**图形缓冲积压**、**磁盘 I/O 在关键路径**；**发热** 常与 **CPU/GPU 持续高负载、Modem、相机 ISP、大核策略** 相关。分层上，应用层要 **减少跨进程 chatter**；Framework 要避免 **持锁跨 Binder**；Native/HAL 要控制 **采样率、批处理与 DMA 带宽**。调试工具可结合 **perfetto、simpleperf、dumpsys gfxinfo**，与 **电源管理** 章节对照阅读效果更佳。

---

## GKI 与 Vendor DLKM 在架构图中的位置

在 **内核层** 之上，GKI 把 **通用内核** 与 **厂商模块** 分离：**Generic Kernel** 由平台方维护长期稳定接口；**Vendor DLKM** 在启动时由 **init 或 modprobe 规则** 加载，实现外设驱动。与 Treble 的 **system/vendor 镜像分离** 相呼应，形成 **「OS 可更新、厂商扩展可替换」** 的双轴思路。排障时若出现 **模块版本与内核不匹配**，优先检查 **OTA 是否漏刷 boot、vendor_boot 或 vendor_dlkm 分区**（具体分区名因产品而异）。

---

## 常见问题（简答）

**问：GSI 能直接证明 Treble 合规吗？** 答：GSI 是强验证手段之一，但仍需结合 **VTS、manifest/matrix** 与 **CDD** 条款综合判断。**问：Same-process HAL 还能用吗？** 答：极少数场景存在，但新平台应优先 **Binder 化 + AIDL**，便于测试与隔离。**问：Mainline 是否绕过 Treble？** 答：不绕过；Mainline 更新的是 **模块化组件**，仍在 **整体安全与兼容性框架** 内。

---

## 安全纵深：从应用到内核

**应用沙箱（uid、隔离存储）** 是第一道防线；**权限模型与运行时授权** 约束敏感能力；**SELinux** 按 **域与类型** 限制 **进程能访问哪些文件与 Binder**；**dm-verity / AVB** 保护 **系统镜像完整性**；**硬件密钥与 TEE**（若集成）保护 **密钥材料**。系统开发改动 **任一环节** 都可能产生 **「看起来能跑，但安全退化」** 的效果，评审时应使用 **威胁建模** 简短自问：**攻击者若能控制 App，能否串到 HAL？若能控制 HAL，能否串到内核？**

---

## 虚拟化与容器（边缘场景）

部分 **车机、云手机** 方案在 **Android 之上或之下** 叠加 **虚拟化**；此时分层图会出现 **多 Guest** 或 **混合宿主**。主线 AOSP 仍以 **单 Linux 内核 + 多 Android 进程** 为主，遇到 **跨 VM 图形/音频** 时需另建 **虚拟设备模型**，不在本文默认范围。

---

## 与多媒体知识库的交叉索引

**MediaCodec、Camera、Display** 子系统在分层上横跨 **Framework、Native、HAL、内核驱动**；阅读 **Camera Learn** 仓库内 **多媒体 / display / video** 专题时，可把本文 **BufferQueue、Gralloc、SurfaceFlinger** 术语当作 **锚点**，回到 **进程与 HAL** 文档核对 **句柄传递与权限**。

---

## 场景复盘：一次「系统卡顿」如何分层拆解

当用户报告 **系统界面卡顿**，先用 **perfetto** 区分 **CPU 瓶颈、渲染瓶颈、Binder 阻塞、I/O 等待**。若 **RenderThread 繁忙**，向上追问 **应用层过度绘制或 Shader**；若 **system_server CPU 高**，追问 **哪个服务线程**；若 **Binder 事务长尾**，追问 **对端进程**。分层思维避免 **一上来改内核** 或 **只清应用缓存** 两种极端。

---

## 场景复盘：Treble 合规与体验矛盾

有时 **严格 Treble** 会限制 **厂商快速合入新特性**；工程上可通过 **独立 APEX、独立应用、独立守护进程** 分摊风险，但 **不得破坏 matrix 契约**。架构师需在 **合规、进度、可维护性** 间做 **显式取舍** 并文档化。

---

## 术语串联背诵（口语化）

**「Zygote 预加载，fork 出 system_server 和 App；system_server 注册 AMS/WMS/PMS；应用要硬件找 HAL；HAL 在 vendor，走 HwBinder 或 AIDL；内核管 Binder 驱动和 SELinux；OTA 看 A/B 与 AVB。」** 能一口气说顺，说明 **地图已连成网**。

---

## 延展：系统开发与「应用开发」的分工界面

应用开发者主要面对 **SDK API 与生命周期**；系统开发者要面对 **多进程、多镜像、策略与硬件时序**。二者交叉点在 **权限、性能与稳定性**：一个 **过度使用后台服务** 的应用会放大 **电源与内存压力**；一个 **Framework 策略调整** 可能让 **旧版应用行为变化**。因此在架构评审时，建议 **同时邀请应用与系统代表**，用 **分层图** 对齐 **责任边界**。

---

## 延展：可读性与文档维护

本文刻意控制 **单次阅读负荷**，更多细节分散在 **同目录姊妹篇**。维护知识库时，请 **同步更新术语表与交叉链接**，避免 **一篇过时、全局误导**。若引入 **新平台特性**（如新分区类型），先在 **README 术语表** 增一行，再写 **专题短文**。

---

本文从分层、Treble、GKI、模块化到通信表与数据路径，构成系统架构的「第一张地图」；更细的源码目录与编译命令见同目录 **《02-AOSP源码结构》**，进程与 Binder 细节见 **《03-进程模型与通信》**。
