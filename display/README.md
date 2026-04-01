# Display 显示子系统知识库

本知识库面向嵌入式 Linux 显示驱动、KMS/DRM 与 Panel BringUp，覆盖硬件基础、内核框架、驱动开发、合成管线、平台差异与调试方法。

## 目录树

```
display/
├── README.md
├── 01-基础知识/
│   ├── 01-显示硬件架构.md
│   ├── 02-显示原理与参数.md
│   └── 03-显示接口协议.md
├── 02-驱动框架/
│   ├── 01-DRM框架详解.md
│   ├── 02-KMS框架详解.md
│   └── 03-Bridge与Panel框架.md
├── 03-Panel驱动开发/
│   ├── 01-Panel驱动结构.md
│   ├── 02-DSI命令与初始化.md
│   ├── 03-时序与背光配置.md
│   └── 04-触摸屏集成.md
├── 04-显示Pipeline与合成/
│   ├── 01-显示合成原理.md
│   ├── 02-Atomic-Modesetting详解.md
│   └── 03-多屏与分屏.md
├── 05-BringUp流程/
│   ├── 01-BringUp准备工作.md
│   ├── 02-DTS配置详解.md
│   ├── 03-驱动代码适配.md
│   ├── 04-点亮验证流程.md
│   ├── 05-BringUp-Checklist.md
│   └── 06-实战案例-MIPI-DSI-Panel-BringUp.md
├── 06-调试与问题排查/
│   ├── 01-常用调试工具.md
│   ├── 02-常见问题与解决方案.md
│   ├── 03-Log分析技巧.md
│   └── 04-实战问题案例集.md
├── 07-平台参考/
│   ├── 01-Qualcomm-Display架构.md
│   ├── 02-MTK-Display架构.md
│   └── 03-其他平台参考.md
└── 08-参考资料/
    └── 参考链接与文档.md
```

## 学习路径

### 入门（硬件与接口）

1. 阅读 `01-基础知识/` 三篇，建立 SoC → 接口 → 面板的整体图景。
2. 对照 `03-显示接口协议.md` 中的对比表，确定目标项目使用的物理链路（DSI/LVDS/eDP 等）。
3. 浏览 `08-参考资料/参考链接与文档.md` 中的官方文档入口。

### 进阶（DRM/KMS 与 Panel）

1. 精读 `02-驱动框架/` 中 DRM 与 KMS 两篇，理解对象模型与 Atomic 基础。
2. 学习 `03-Bridge与Panel框架.md`，掌握 Bridge 链与 `drm_panel` 职责划分。
3. 按 `03-Panel驱动开发/` 完成从 probe 到时序、背光、触摸的闭环。

### 高级（合成、多屏与 BringUp）

1. `04-显示Pipeline与合成/`：Plane 合成、Atomic Commit、多 CRTC 与分屏。
2. `05-BringUp流程/`：从 DTS 到 Stage 验证与 Checklist，结合实战案例走通一遍。
3. `06-调试与问题排查/` 与 `07-平台参考/`：结合具体 SoC 文档做问题定位与架构对照。

## 关键概念速查

| 术语 | 简要说明 |
|------|----------|
| **DRM** | Direct Rendering Manager，Linux 内核图形子系统，统一管理显示与 GPU 渲染，取代传统 fbdev 的独占模式。 |
| **KMS** | Kernel Mode Setting，在内核中完成分辨率、刷新率、时序等模式设置，用户态通过 IOCTL 与属性系统配置。 |
| **CRTC** | Cathode Ray Tube Controller 的历史名称，现为扫描输出控制器，一条 CRTC 通常对应一路独立视频时序输出。 |
| **Encoder** | 将 CRTC 输出的并行/内部格式编码为 PHY 所需格式（如 DSI/TMDS），再交给 Connector。 |
| **Connector** | 逻辑上的“显示输出端口”，关联 EDID、HPD、可用模式列表，用户可见的 HDMI/DP/DSI 等均建模为 Connector。 |
| **Plane** | 一层图像源，可为主平面（Primary）、覆盖层（Overlay）、光标（Cursor）等，参与缩放、格式与 Z 序合成。 |
| **FB / Framebuffer** | 帧缓冲，DRM 中由 `drm_framebuffer` 描述，通常引用 GEM 对象与像素格式、宽高、pitch。 |
| **GEM** | Graphics Execution Manager，DRM 的通用显存/缓冲管理接口，各驱动实现 `gem_create`/`mmap` 等。 |
| **TTM** | Translation Table Maps，另一套 GPU/显存管理框架，常与 GEM 并存（如部分桌面 GPU 驱动）。 |
| **MIPI DSI** | Display Serial Interface，移动设备常用串行显示接口，支持 Command/Video 模式与 DCS 命令集。 |
| **LVDS** | 低压差分信号并行通道的串行化传输，常见于工控/车载屏，有单/双通道与 18/24-bit 之分。 |
| **eDP** | Embedded DisplayPort，笔记本/嵌入式内置屏常用，基于 DP 协议，支持多 Lane、SST/MST。 |
| **HDMI** | 消费电子主流数字音视频接口，TMDS 为经典物理层；HDMI 2.1 引入 FRL；涉及 EDID、HDCP、CEC、ARC 等。 |
| **DisplayPort** | 包化数字显示链路，支持多流传输（MST）、Link Training；USB-C Alt Mode 可承载 DP。 |

## 使用建议

- 文档中的命令与路径以 **Linux 内核 DRM 子系统** 与常见 **ARM64 嵌入式发行版** 为参照，具体 sysfs/debugfs 节点名可能因内核版本与驱动略有差异。
- 平台相关细节务必以芯片厂商 **TRM、BSP 发布说明与内核树内 Binding 文档** 为准，本库 `07-平台参考/` 仅作架构级导读。

## 常见问题（FAQ）

**Q：先学内核还是先学硬件？**  
A：并行最省时间——用 **一块现成可亮开发板** 跑通 `modetest`，同时读 **Panel 手册时序图**，把 **符号（HFP/HSW）** 与 **内核 mode 字段** 对上号。

**Q：Wayland 与 DRM 关系？**  
A：**Wayland compositor** 是 DRM 的 **主要用户态客户**；显示驱动开发者仍需懂 **KMS**，但不必深入 **OpenGL** 除非做 GPU。

**Q：没有示波器能否 BringUp？**  
A：**可以完成大部分软件与初始化工作**，但 **疑难花屏、随机掉线** 最终往往要 **硬件测量** 佐证。

## 推荐阅读时长（粗略）

| 章节 | 建议学时 |
|------|----------|
| 01-基础知识 | 3–5 小时 |
| 02-驱动框架 | 4–6 小时 |
| 03-Panel 开发 | 6–10 小时 |
| 04-Pipeline | 3–5 小时 |
| 05-BringUp | 与项目绑定，1–3 周迭代 |
| 06-调试 | 持续积累 |

## 与 Camera 知识库的关系

显示与 **Camera** 常在 **ISP/预览零拷贝** 上交汇（**dma-buf**）。若你同时维护 **采集与显示**，建议统一学习 **GEM/Prime** 与 **fence** 语义，避免 **一边能预览一边花屏** 时 **误判为 Sensor 问题**。

## 延展笔记：工程师速记

建议把 **CRTC、Encoder、Connector、Plane、Framebuffer、GEM、dma-buf** 画在一张 **A3 纸** 上，用箭头标 **数据流与生命周期**。每周花十五分钟 **默写关键 API**（如 `drm_atomic_helper_commit`、`drm_panel_prepare`），连续四周后阅读 **厂商 BSP 补丁** 会更快。遇到 **一时看不懂的寄存器**，先记录 **现象与写入顺序**，留给 **对照 TRM** 的专门时段。**收藏不等于学会**：每读完一篇，请写 **三条可执行结论**。

---

*知识库版本：初版 | 语言：简体中文*
