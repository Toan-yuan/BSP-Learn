# DRM 框架详解

## 1. 发展脉络：从 fbdev 到 DRM/KMS

早期 **fbdev（framebuffer）** 提供简单线性帧缓冲与固定分辨率切换，难以表达 **多屏、多图层、GPU 共享与模式原子提交**。**DRM（Direct Rendering Manager）** 将显示与渲染纳入统一内核对象模型，**KMS（Kernel Mode Setting）** 专指在内核中完成 **CRTC/Connector/Plane 模式配置** 的能力。

现代嵌入式发行版中，**fbdev 兼容层**（如 `CONFIG_DRM_FBDEV_EMULATION`）可仍存在，但新开发应以 **DRM API** 为主。

## 2. 整体架构

```
┌─────────────────────────────────────────────────────────┐
│  用户空间：libdrm、Mesa、Wayland compositor、Xorg       │
└───────────────────────────┬─────────────────────────────┘
                            │ ioctl / mmap / dma-buf fd
┌───────────────────────────▼─────────────────────────────┐
│  内核：DRM Core（drm_ioctl、drm_mode_config、属性系统）   │
└───────────────────────────┬─────────────────────────────┘
                            │ 回调与 helper
┌───────────────────────────▼─────────────────────────────┐
│  厂商 KMS 驱动：rockchipdrm、msm、mediatek、i915…        │
└─────────────────────────────────────────────────────────┘
```

**libdrm** 封装 IOCTL，提供 **模式枚举、Atomic commit、GEM handle** 等 C API。**Mesa** 在用户态实现 OpenGL/Vulkan，与 **dma-buf** 共享零拷贝缓冲。

## 3. 核心对象模型

### 3.1 drm_device / drm_driver

每个显卡或显示控制器对应一个 **`struct drm_device`**。**`struct drm_driver`** 注册 **主设备号 minor、ioctl 表、gem 回调、卸载路径** 等。嵌入式 SoC 常将 **KMS 与简单 GPU（2D）** 合在同一 `drm_device` 下。

### 3.2 drm_mode_config

**`drm_mode_init()`** 后，驱动注册 **CRTC、Encoder、Connector、Plane**，并启用 **Atomic**（推荐 `DRM_MODE_CONFIG_ATOMIC`）。**`mode_config`** 持有互斥锁与资源列表，是 KMS 的“总线”。

## 4. GEM 内存管理

**GEM（Graphics Execution Manager）** 提供与缓冲区生命周期相关的标准接口，例如：

- 创建/销毁 GEM 对象（各驱动私有 `struct xxx_bo` 内嵌 `struct drm_gem_object`）。
- **`drm_gem_prime_handle_to_fd` / `fd_to_handle`**：与 dma-buf 互通。
- **`mmap`**：用户态映射（若策略允许）。

许多嵌入式显示缓冲使用 **连续物理内存（CMA）** 或 **ION/DMA heap**，由驱动在 `gem_create` 中向 DMA 子系统申请。

## 5. DMA-BUF 共享

**dma-buf** 允许 **Camera、GPU、Display** 之间共享同一块物理内存，避免拷贝。流程概要：

1. 生产者 `dma_buf_export()` 或 DRM 侧 `drm_prime_fd_to_handle()`。
2. 消费者通过 **attach + map_dma_buf** 获得 **sg_table 或物理地址**。
3. 使用完毕后 **detach、release**。

显示侧在 **atomic_commit** 时把 **fb 的 GEM** 编程进硬件 **plane address**。

## 6. DRM IOCTL 与设备节点

常见 IOCTL 类别（libdrm 已封装）：

- **DRM_IOCTL_VERSION**：驱动版本信息。
- **DRM_IOCTL_MODE_GETRESOURCES / GETCONNECTOR / GETCRTC**：传统模式查询。
- **DRM_IOCTL_MODE_ATOMIC**：Atomic 提交（推荐路径）。
- **GEM 相关**：创建 dumb buffer、handle 与 fd 转换等。

设备节点：

- **`/dev/dri/card0`**：主节点，可进行 **模式设置、master 权限**（传统上）。
- **`/dev/dri/renderD128`**：仅渲染与 buffer 共享，**不能做 KMS**（分离权限，多用户更安全）。

查看节点：

```bash
ls -l /dev/dri/
```

## 7. debugfs 与 sysfs

调试时常用：

```bash
ls /sys/kernel/debug/dri/0/    # 具体编号因系统而异
cat /sys/class/drm/card0-DPI-1/status
```

（路径中的 connector 名称由驱动命名。）

## 8. Prime 与 exporter/importer

**PRIME** 是 **dma-buf 与 DRM GEM** 互操作的俗称。典型场景：**Camera 导出 buffer → GPU 采样 → Display 扫描**。注意 **cache 一致性**：部分架构需 **`dma_sync_*`** 或使用 **非缓存映射**。

## 9. vgem / 虚拟驱动

无显示硬件时可用 **vgem**（若启用）做 **用户态测试**，但 **不能验证 Panel 时序**。

## 10. 版本注意

**`drm_dev_register`/`unregister`**、**`drm_fbdev_generic_setup`** 等 API 在 **5.x → 6.x** 有变迁，移植补丁时务必 **对照当前内核**。

## 11. 小结

DRM 是 **对象 + 属性 + 事务（Atomic state）** 的组合；GEM/dma-buf 解决 **缓冲归属与跨设备共享**；**Prime 一致性** 是 **跨设备零拷贝** 的常见坑。下一篇《KMS 框架详解》将展开 CRTC/Encoder/Connector/Plane 的状态机与 Atomic 流程。

## 深度专题：drm_device 生命周期与 devm

现代驱动普遍 **`devm_drm_dev_alloc`** 与 **`devm_drm_dev_init`** 组合，减少 **卸载顺序 bug**。但 **GEM 对象**若被 **其他子系统持有 fd**，**drm_dev_unregister** 仍可能 **延迟释放**。Android **图形栈** 长时间持有 **buffer** 时，**热拔插** 需 **graceful 失效** 路径。

**ioctl 兼容层**在 **32 位用户态 + 64 位内核** 上需 **COMPAT_IOCTL**，遗漏会导致 **Xorg/Wayland 启动失败** 仅在某些架构复现。**renderD* 节点权限** 过严会使 **gles 应用无法创建 context**，过松则 **多用户安全风险**。

**dma-buf fence** 与 **sync_file** 是 **跨驱动时序** 关键：Camera **填完 buffer** 前 Display **不应扫描**。调试 **花屏一帧** 类问题，优先 **抓 fence timeline**。

## 深度专题：debugfs 信息脱敏

**dump 寄存器** 的 debugfs 可能暴露 **地址布局**，**量产配置应关闭** 或 **加权限控制**。企业内网 **上传 dmesg** 前 **打码序列号**。


---

## 附录：实践作业与自查

请在不查阅前文的情况下，尝试回答：**本页三个核心概念是什么？** 并在实验板上完成一项相关操作（若条件允许）：例如运行 `modetest -c` 记录 connector 名称，或根据手册推导一次像素时钟。将结果记入团队 Wiki。**重复阅读时**：用荧光笔标出与你当前 bug 最相关的段落，避免**信息过载**。

## 附录：命令与环境备忘

```bash
export DRMCARD=/dev/dri/card0
ls -l $DRMCARD
```

若系统使用 **systemd**，内核日志可用 `journalctl -k -b --no-pager | less`。交叉编译环境请确认 **头文件版本** 与 **目标板内核** 一致，避免 **ioctl 结构体不匹配**。

## 附录：扩展阅读段落（精读）

下列说法哪些正确？（a）CRTC 只负责扫描时序，不保存像素内容。（b）Connector 一定对应物理接口。（c）GEM 对象只能在单一进程内使用。（d）dma-buf 可实现跨驱动共享。**答案**：(a) 基本正确；(b) 多数正确但 writeback 等逻辑 connector 无物理插头；(c) 错误，handle/fd 可跨进程；(d) 正确。请结合本文主题，把每一条与 **当前项目显示链路** 对照写一段 **50 字以上说明**。

## 附录：与厂商协作清单

联系 FAE 时请附带：**内核版本、驱动补丁摘要、dmesg、屏批次号、原理图相关页码、已尝试的 A/B 实验**。缺少 **复现步骤** 的邮件往往 **一周无回音**。若涉及 **NDA 资料**，使用 **加密附件** 并 **控制分发范围**。

## 延展笔记：工程师速记

本页内容可与 **《DRM/KMS 核心对象关系》** 手绘图一起使用：把 **CRTC、Encoder、Connector、Plane、Framebuffer、GEM、dma-buf** 画在一张 A3 纸上，用箭头标 **数据流与生命周期**。每周花十五分钟 **默写一遍** 关键 API 名称（如 drm_atomic_helper_commit、drm_panel_prepare），连续四周后，阅读厂商 BSP 补丁的速度会明显提升。遇到 **一时看不懂的寄存器**，先记 **现象与写入顺序**，不要强行 **猜位域**，留给 **对照 TRM 的专门时段** 处理。最后，把本页 **最能解决你当前问题的一句话** 高亮，避免 **收藏等于学会**。

## 深度综述：显示子系统量产化思维

显示子系统的故障往往具有高可见性，因此团队容易陷入“救火”节奏。要避免反复返工，需要把问题分成可度量的指标：点亮时间、休眠唤醒成功率、亮度线性度、触摸跟手延迟、外接热插拔成功率、长时间视频播放是否 underflow、以及产线首次直通率。每一个指标都应对应到明确的软件模块与硬件接口，而不是笼统地归咎于“驱动不稳定”。在工程方法上，建议坚持“单一变量实验”：一次只改 DTS、只改初始化表、只调 porch 或只换内核版本，并记录前后差异。多人协作时，使用统一的日志采集脚本，避免每个人只截取自己认为重要的几行，导致根因链断裂。

BringUp 阶段最常见的隐性成本是“版本漂移”：内核、dtb、屏批次、PMIC 固件、触摸固件、以及图形栈版本任意一项不一致，都会让问题不可复现。为此应在设备上持久化一个 `/etc/display-build-info` 或在启动日志打印一行结构化信息，包含 git describe、dtb 文件名哈希、Panel ID 读取结果。这样在客户现场抓一条日志就能对齐研发环境。另一个隐性成本是“过早优化”：在尚未用示波器确认电源纹波与复位时序之前，就去调整复杂的色彩管理或开启多重 overlay，会让排障路径呈指数分叉。正确的顺序是先保证电源、时钟、复位、初始化与模式五要素稳定，再进入性能与画质优化。

从学习路径看，DRM/KMS 的难点不在于记住名词，而在于理解状态如何在 atomic commit 中一致迁移。建议你刻意练习三件事：第一，阅读一次完整的 `drm_atomic_commit` 调用栈（从 ioctl 到驱动 tail）；第二，用 modetest 手工构造一次失败的 plane 配置并解释 EINVAL 的来源；第三，把 dsi 初始化命令表与数据手册页码做成双向索引。完成这三件事后，你再阅读任意一款 SoC 的显示驱动，都会感到明显的“似曾相识”。最后提醒：显示与电源管理、热设计、机械结构强相关，软件工程师应主动参加硬件评审，把“不可软件修复”的风险提前挡在原理图阶段。
## 深度综述（续）：排障与协作

当你定位显示问题时，建议同时使用 **时间线** 与 **空间线** 两种视角。**时间线**关注事件顺序：上电、复位释放、第一条 DCS、DSI 进入 HS、第一帧扫描、背光开启。**空间线**关注数据路径：DDR → bus → GEM bo → plane address → CRTC → encoder → PHY → Panel。**任何异常都应能标注在两条线的交点上**，否则说明分类仍粗糙。

与硬件同事沟通时，把 **电压、电流波形截图** 与 **软件时序表** 并排贴在一起，比纯文字邮件更有效。与软件同事沟通时，附上 **`modetest -c` 输出** 与 **`/sys/class/drm/.../status`**。与 FAE 沟通时，明确 **“已排除接线/电源/参考板可亮”** 三类事实，能显著加快回复速度。

最后，显示问题有时 **不是显示子系统本身**：例如 **GPU hang** 导致 **合成器不再提交新帧**，表象像 **卡死黑屏**；**内存压力** 导致 **allocator 失败** 表现为 **闪退回登录界面**。因此保留 **全局 dmesg** 与 **短期复现步骤** 同样重要。

在 **产线测试工位** 上，建议把 **显示测试** 与 **触摸测试** 分成两个可独立执行的脚本，但都写入 **同一 MES 条码追溯**。这样当 **良率下降** 时，可以快速判断是 **屏线来料** 还是 **某版软件** 引入。对于 **抽检** 项目，也应规定 **每批次至少抽测休眠唤醒与热插拔**，不要只测 **冷启动一次**。

**文档化**方面，除了知识库条目，还应维护 **“不可做清单”**：例如 **某 Panel 批次禁止低于某电压启动**、**某桥片禁止热插拔时序** 等。此类约束来自 **血泪教训**，比 **成功经验** 更能避免 **重复事故**。

## 深度综述（再续）：学习与输出

建议你为团队做一次 **30 分钟的内部分享**：用一块板子现场演示 **`modetest` 点灯** 与 **`echo brightness`**，并解释 **CRTC 与 Connector 名字从何而来**。教学相长，你会发现自己 **卡住的细节** 往往出现在 **准备幻灯片** 的过程中。

阅读内核补丁时，关注 **Reviewed-by** 与 **commit message 的 Fixes 标签**，它们能告诉你 **该修复是否与你当前内核版本相关**。对于 **回移植补丁**，务必 **阅读上下文冲突**，不要盲目 **cherry-pick**。

把本页要点 **转写成你们项目的 Runbook**（一页 A4）：包含 **常用命令、常见错误码、联系人、参考板编号**。Runbook 比长篇知识库更适合 **值班工程师** 在凌晨两点使用。

此外，建议你建立 **“对比实验记录表”**：列 **变更项、预期、结果、结论、下一步**。没有表格的试错很容易 **三天后忘记试过什么**，从而 **重复踩坑**。表格不必复杂，**电子表格** 即可，但必须 **版本化**（随 git 或 wiki 历史）。

当你觉得自己已经“学会”时，尝试 **给另一位同事讲解半小时** 并回答追问。若讲不清楚 **atomic check 为何失败**，说明理解仍停留在 **名词层**。教学的反馈会逼迫你把 **因果链补齐**。

