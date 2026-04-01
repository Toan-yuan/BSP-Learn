# Atomic Modesetting 详解

## 1. API 设计理念

**Atomic** 将 **模式、Plane、Connector** 的修改打包为 **一次事务**，保证 **全部成功或全部失败**，避免传统 **setMode + setPlane** 交错导致的 **中间态花屏**。

标志位（`drmModeAtomicCommit` 的 flags）常见：

- **TEST_ONLY**：只 **check**，不写硬件，用于 **试探模式是否合法**。
- **NONBLOCK**：提交立即返回，通过 **event** 获知完成。
- **ALLOW_MODESET**：允许本次改变 **模式**（否则可能仅改 plane）。

## 2. Property 系统

每个 KMS 对象有 **object properties**：标准属性如 **`ACTIVE`、`MODE_ID`、`FB_ID`、`CRTC_ID`**；扩展 **`rotation`、`zpos`、`alpha`、`color_encoding`** 等。

驱动可 **`drm_object_attach_property()`** 注册 **自定义属性**（如 **写寄存器调试**）。用户态通过 **`drmModeObjectGetProperties`** 枚举 **id + blob**。

## 3. Atomic Commit 流程

1. **Duplicate state**：为涉及对象复制 **`state`**。
2. **User properties → state**：将 IOCTL 传入值写入 **crtc/plane/connector state**。
3. **atomic_check**：自底向上或按依赖顺序调用各驱动的 **`*_atomic_check`**，校验 **时钟、带宽、格式、拓扑**。
4. **swap**：成功则 **commit new state** 指针。
5. **commit_tail**：**关旧通路、开新通路**，在 **vblank** 或 **专用 worker** 中 **flush 寄存器**。
6. **complete**：发 **event**、**释放旧 fb 引用**。

失败时 **旧 state 保留**，用户态可 **重试或降级模式**。

## 4. CRTC / Plane / Connector State

- **`drm_crtc_state`**：`enable、mode、active、planes_mask、adjusted_mode` 等。
- **`drm_plane_state`**：`crtc、fb、src、dst、rotation、alpha、pixel_blend_mode` 等。
- **`drm_connector_state`**：`crtc、best_encoder、content_type` 等。

**`adjusted_mode`** 存放经 **`mode_fixup`** 链调整后的 **最终时序**。

## 5. 事件通知

用户态 **`drmModePageFlip`** 的替代方案是在 **atomic commit** 中请求 **`DRM_MODE_PAGE_FLIP_EVENT`**（或依赖驱动实现的 **crtc flip event**）。**vblank event** 携带 **time、sequence**，用于 **媒体同步与帧率统计**。

示例（概念）：

```c
drmEventContext ev = { .version = DRM_EVENT_CONTEXT_VERSION };
ev.page_flip_handler = on_flip;
drmHandleEvent(fd, &ev);
```

## 6. 调试

**`modetest -v`** 打印属性；**`/sys/kernel/debug/dri/0/state`**（若启用）可 dump **atomic state** 文本。

## 7. Non-CRTC 属性与 Blob

**`MODE_ID`** 等属性以 **blob** 形式传递 **`drm_mode_modeinfo`**。用户态需 **`drmModeCreatePropertyBlob`** 并在 commit 后 **`drmModeDestroyPropertyBlob`**（或复用）。**泄漏 blob** 会导致 **内存增长**，长稳测试需关注。

## 8. Async Flip 与 Tear

**`DRM_MODE_PAGE_FLIP_ASYNC`**（若驱动支持）可 **降低延迟**，但可能 **撕裂**。游戏与 **桌面** 策略不同；嵌入式 **工控 HMI** 往往优先 **稳定无撕裂**。

## 9. 小结

Atomic 是 **现代合成器与 Android HWC** 的基石；**blob 生命周期** 与 **async 策略** 是用户态常见疏漏。读懂 **check 失败原因**（dmesg + EINVAL）是进阶必备。下一篇讨论 **多 CRTC 与分屏**。

## 深度专题：TEST_ONLY 与用户态策略

**Wayland** 在 **模式探测** 时常发 **TEST_ONLY**，失败则 **不切换**。若驱动 **TEST_ONLY 与正式 commit 路径不一致**（少见 bug），会 **闪断**。应对 **驱动做单元测试**。

**NONBLOCK commit** 后必须 **event 等待完成** 再 **释放旧 fb**，否则 **use-after-free**。**Android HWC** 有严格 **fence 顺序**。

**property blob** 泄漏在 **压力测试** 下 **OOM**；用 **`drmModeDestroyPropertyBlob`** 配对。

## 深度专题：commit 与电源竞争

**suspend 过程** 中 **用户态仍 commit** 可能 **死锁**；需 **fbdev/console notifier** 协同 **拒绝新 commit**。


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

