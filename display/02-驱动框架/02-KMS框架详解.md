# KMS 框架详解

## 1. KMS 核心概念

**KMS（Kernel Mode Setting）** 指在内核中完成 **输出模式（mode）** 与 **图层（plane）** 的配置，并 **原子地** 应用到硬件。用户态通过 **ioctl（尤其 DRM_IOCTL_MODE_ATOMIC）** 提交 **属性 blob**，内核在 **check 阶段** 验证合法性，在 **commit 阶段** 写入寄存器，在 **vblank 或硬件完成点** 生效。

## 2. CRTC

**`struct drm_crtc`** 表示一路 **扫描输出**。关键成员包括 **`state`**（`struct drm_crtc_state`）：当前/待提交的模式、是否 active、是否有 plane 绑定等。

驱动可实现：

- **`atomic_check`**：校验模式、带宽、时钟。
- **`atomic_flush`** 或 **`atomic_enable`**：把时序写入硬件。
- **`enable/disable`**：legacy helper 路径仍可见。

**`drm_crtc_helper_funcs`** 提供默认实现或与 **atomic helper** 协作。

## 3. Encoder

**`struct drm_encoder`** 将 CRTC 输出编码为 PHY 可接受的形式（MIPI、TTL、DP 等）。**`encoder_helper_funcs`** 中常见 **`atomic_mode_set`**、**`enable/disable`**。

一个 Encoder 通常 **链式连接** 到 **Bridge**，再至 **Connector**。

## 4. Connector

**`struct drm_connector`** 表示 **物理或逻辑显示接口**。职责包括：

- 维护 **模式列表**（来自 EDID 或固定 `drm_display_mode`）。
- **HPD（热插拔）** 与 **poll**（轮询）。
- **EDID 读取**（I2C DDC 或固件内置）。

**`connector_helper_funcs`**：`get_modes`、`detect`、`atomic_check` 等。

## 5. Plane

**`struct drm_plane`** 表示一层扫描源。类型常分为：

- **Primary**：主屏，通常全屏。
- **Overlay**：视频或 UI 层。
- **Cursor**：小光标层。

**`drm_plane_state`** 记录 **fb、crtc、src/dst 坐标、rotation、alpha、pixel format** 等。**`drm_universal_plane_init()`** 可注册 **formats 数组**，声明硬件支持的 **fourcc**。

## 6. Framebuffer

**`struct drm_framebuffer`** 描述 **内存中的像素布局**：宽高、pitch、modifier、**GEM 对象引用**。创建方式包括 **dumb buffer**、**driver-specific** 或 **import dma-buf**。

Atomic 提交时，**plane state → fb → gem bo → 物理地址** 被写入显示控制器。

## 7. Atomic Modesetting

### 7.1 drm_atomic_state

一次 **atomic commit** 构造 **`struct drm_atomic_state`**，内含 **所有参与对象的 duplicate state**。若 **check** 失败，整体回滚；成功则 **swap state** 并 **commit**。

### 7.2 典型流程

1. 用户态 `drmModeAtomicCommit()` 设置 **CRTC/Plane/Connector** 属性。
2. 内核 **`drm_atomic_check_only()`** 或带 **TEST_ONLY** flag：只验证。
3. **非阻塞 commit**：`ASYNC`；阻塞：等待 **vblank event**。
4. 驱动 **`atomic_commit_tail()`** 在合适时机 **flush** 硬件。

### 7.3 事件

**`DRM_EVENT_VBLANK`**、**`DRM_EVENT_FLIP_COMPLETE`** 通过 **crtc_id** 与 **sequence** 回传用户态，用于 **自适应同步与帧率统计**。

## 8. 示例：libdrm 伪代码思路

```c
/* 概念示例：设置 mode + primary plane fb，实际需完整属性 ID 查询 */
drmModeAtomicReq *req = drmModeAtomicAlloc();
drmModeAtomicAddProperty(req, crtc_id, ACTIVE_PROP, 1);
drmModeAtomicAddProperty(req, crtc_id, MODE_ID_PROP, blob_id);
drmModeAtomicAddProperty(req, plane_id, FB_ID_PROP, fb_id);
drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
drmModeAtomicFree(req);
```

## 9. Helpers：drm_simple_kms_helper

极简 **单 CRTC + 单 Encoder** 设备可使用 **simple-kms-helper** 快速搭原型；量产 SoC 驱动通常 **自定义** 以暴露 **多 plane 与芯片特性**。

## 10. legacy IOCTL 与兼容

仍存在的 **`MODE_SET`、`PAGE_FLIP`** 路径在 **Xorg** 老配置下可能触发；**Wayland** 与 **新 Xorg** 多走 **Atomic**。调试时若见 **legacy 路径 warning**，考虑 **升级用户态栈**。

## 11. 小结

KMS 的本质是 **对象状态的全局一致更新**。理解 **crtc_state / plane_state / connector_state** 三者如何在一次 atomic 中联动，是阅读 **Rockchip、MSM、i915** 等驱动 **atomic_check** 实现的前提。**legacy 路径** 仍可能在 **老用户态** 出现。下一篇介绍 **Bridge 与 Panel** 如何挂接到 Connector 之后。

## 深度专题：atomic_check 常见拒绝原因

**plane 与 crtc 不匹配**、**fb format 不在硬件列表**、**src 坐标非对齐**、**rotation 组合非法**、**mode 超带宽** 均会在 **check 阶段 EINVAL**。阅读驱动 **`*_atomic_check`** 时，从 **return -EINVAL 分支** 反推 **硬件限制表**，比背文档更快。

**legacy set_config** 路径仍可能 **绕过某些检查**，导致 **花屏**。应推动 **用户态全量 Atomic**。

**vblank** 事件丢失多与 **irq 未开** 或 **crtc 未 enable** 有关；**长时间测试** 用 **`drm_vblank_count`** 对比 **用户态统计**。

## 深度专题：color pipeline 属性

**DEGAMMA/LUT/GAMMA** 属性在 **桌面 GPU** 完整，嵌入式 **VOP** 可能仅 **部分支持**。开启 **HDR10 小色域映射** 前确认 **plane 是否走同一颜色管道**。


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

