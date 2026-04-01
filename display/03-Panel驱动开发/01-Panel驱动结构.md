# Panel 驱动结构

## 1. Panel 在 DRM 中的角色

**Panel 驱动**不直接实现 CRTC，而是为 **Connector/Bridge 链的末端** 提供：**电源时序、复位、初始化命令序列（如 MIPI DCS）、固定或可变显示模式、背光协作**。SoC 侧 **DSI Host / DPI** 负责 **bit 流与 HS 模式**；Panel 驱动确保 **模组侧寄存器与 GRAM** 处于可显示状态。

## 2. 私有数据结构 panel_priv

习惯定义 **`struct panel_vendor`**，内嵌 **`struct drm_panel base`**，并包含：

- **`struct mipi_dsi_device *dsi`**（若为 DSI Panel）。
- **`struct regulator *supply`**、**`struct gpio_desc *reset`**。
- **`struct backlight_device *backlight`** 或 **PWM/GPIO 引用**。
- **初始化命令表指针、延时数组**。
- **当前 `drm_display_mode` 或 `display_timing` 缓存**。

使用 **`devm_kzalloc()`** 简化卸载路径。

## 3. Probe 流程概要

1. **`of_device_id` 匹配** `compatible`，`probe` 入口。
2. **`devm_mipi_dsi_attach()`** 或从 DT **`remote-endpoint`** 解析 DSI 设备（依架构而定）。
3. **获取资源**：`devm_regulator_get()`、`devm_gpiod_get()`、`devm_clk_get_optional()`。
4. **解析时序**：`of_get_display_timings()` 或手写 `drm_display_mode`。
5. **`drm_panel_init()`**：绑定 `dev` 与 `funcs`。
6. **`mipi_dsi_set_drvdata()``、`drm_panel_add()`**。
7. **注册背光**：`devm_of_find_backlight()` 或 `devm_backlight_device_register()`。

失败路径需 **`drm_panel_remove()`** 与 regulator 已 enable 时的对称 disable（若未用 devm 自动处理）。

## 4. drm_panel_funcs 实现要点

```c
static const struct drm_panel_funcs panel_funcs = {
    .disable = panel_disable,
    .unprepare = panel_unprepare,
    .prepare = panel_prepare,
    .enable = panel_enable,
    .get_modes = panel_get_modes,
};
```

- **prepare**：上电、退出 sleep、发初始化表（部分方案在 enable 发）。
- **enable**：开显示、开背光（若在此层）。
- **顺序与手册 T0~Tn 一致**，必要时 `msleep()` 或 `usleep_range()`。

## 5. Power sequence 与 DCS

初始化常为一组 **{cmd, len, delay}** 表，循环调用：

```c
mipi_dsi_dcs_write_buffer(dsi, buf, len);
msleep(delay_ms);
```

读 ID 用于 **校验型号与接线**：

```c
mipi_dsi_dcs_read(dsi, MIPI_DCS_GET_DISPLAY_ID, id, 3);
```

## 6. 内核参考驱动

建议阅读主线内核：

- **`drivers/gpu/drm/panel/panel-simple.c`**：简单 RGB/LVDS/固定时序。
- **`drivers/gpu/drm/panel/*-dsi.c`**：各厂商 DSI 范例。
- **`Documentation/devicetree/bindings/display/panel/`** 下对应 YAML。

## 7. 错误处理与重试

**`mipi_dsi_dcs_read`** 失败时，避免在 **中断上下文** 重试；可在 **`prepare`** 中 **有限次重试** 并打印 **屏型号**。对 **产测**，可暴露 **sysfs 只读节点** 返回 **Panel ID**。

## 8. 与 devfreq / 温控

高温降频可能导致 **DSI 速率余量不足**。若 **温控后花屏**，需 **动态降刷新率** 或 **调整 DSI rate**（平台相关）。

## 9. 小结

Panel 驱动的核心是 **资源 + 时序表 + drm_panel_funcs** 与 **DSI API** 的正确组合；**probe 健壮性与温控联调** 影响 **量产一致性**。下一篇专讲 **DCS 命令与初始化表设计**。

## 深度专题：probe 顺序与 defer

Panel 常依赖 **DSI host** 先注册；若 **`mipi_dsi_device_register` 过早**，会 **-EPROBE_DEFER**。理解 **driver core 拓扑** 有助于 **减少无意义重试日志**。使用 **`devm_add_action`** 注册 **自定义 cleanup** 可处理 **非 devm 资源**。

**`drm_panel_add` 后** 若 **立即 disable**，某些集成 PMIC **仍保持供电**，需 **`unprepare` 路径对称**。**背光设备** 可能在 **panel 之前** probe，使用 **`devm_of_find_backlight`** 可 **自动解析 phandle**。

**模块参数** 控制 **init 表版本** 便于 **A/B**，量产 **关闭**。

## 深度专题：与 DRM bridge 双向绑定

部分架构 **Panel 作为 bridge 末级**，需 **`drm_panel_bridge_add`**；另一些 **DSI 直接绑定 panel**。搞混会导致 **connector 无 mode**。阅读 **SoC 参考板 dts + 驱动 `bind` 函数** 是唯一可靠路径。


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

