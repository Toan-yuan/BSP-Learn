# DTS 配置详解

## 1. Display Controller 节点

SoC 侧 **VOP、DPU、DSI Host** 等在 **`*.dtsi`** 中定义基址与中断；板级 **`*.dts`** 中 **`&dsi`、`&vop`** 追加 **status = "okay"**、**时钟与电源**、**graph endpoint**。

典型关注点：

- **`phys` / `phy-names`**：DSI D-PHY，需与 **lane 数、速率** 匹配。
- **`power-domains`**：未开域则 **寄存器访问 fault**。

## 2. Panel 节点

```dts
&dsi {
    status = "okay";

    panel@0 {
        compatible = "vendor,model";
        reg = <0>;
        reset-gpios = <&gpio3 RK_PA0 GPIO_ACTIVE_LOW>;
        enable-gpios = <&gpio3 RK_PA1 GPIO_ACTIVE_HIGH>;
        power-supply = <&vcc_lcd>;
        backlight = <&backlight>;

        ports {
            panel_in: endpoint {
                remote-endpoint = <&dsi_out>;
            };
        };

        panel-timing {
            clock-frequency = <71000000>;
            hactive = <800>;
            hfront-porch = <40>;
            hsync-len = <10>;
            hback-porch = <40>;
            vactive = <1280>;
            vfront-porch = <8>;
            vsync-len = <4>;
            vback-porch = <8>;
            hsync-active = <0>;
            vsync-active = <0>;
        };
    };

    ports {
        dsi_out: endpoint {
            remote-endpoint = <&panel_in>;
        };
    };
};
```

**注意**：属性名以 **内核 Binding YAML** 为准（Rockchip、NXP、Qcom 各不相同）。

## 3. Connector / Bridge 节点

外接 **HDMI、DP** 常在 **`&hdmi`、`&edp`** 下描述 **HPD、DDC、电源**。**Bridge** 用 **`graph`** 连接 **DSI → sn65dsi83 → panel**。

## 4. Backlight 节点

```dts
backlight: backlight {
    compatible = "pwm-backlight";
    pwms = <&pwm0 0 25000 0>;
    brightness-levels = <0 4 8 ... 255>;
    default-brightness-level = <200>;
    enable-gpios = <&gpio2 RK_PB0 GPIO_ACTIVE_HIGH>;
};
```

## 5. Touch 与 pinctrl

触摸 **I2C** 挂在对应总线；**pinctrl** 为 **DSI、I2C、PWM、GPIO** 选择正确 **mux**，避免 **脚被复用占用** 导致 **无波形**。

## 6. 完整示例说明

完整板级 DTS 往往 **分散在 dtsi + dts**；BringUp 时 **diff 参考板** 最稳妥。核对 **`#address-cells`、`reg`** 与 **Panel 的 `compatible`** 是否已被内核 **OF 表** 匹配。

## 7. 常见 Binding 差异提醒

**`panel-timing` vs `display-timings`**：不同内核版本与 SoC Binding 可能要求 **不同节点名**；复制他厂 DTS 时 **切忌只改数字不改节点结构**。**`video-port` / `graph`**：若漏写 **endpoint**，会出现 **`deferred probe` 无限重试** 或 **silent fail**。

## 8. 覆盖层（Overlay）与多 SKU

同一内核镜像多硬件变种时，使用 **DT overlay** 或 **多个 dtb** 区分 **Panel 型号**。避免在 **同一 dts** 用 **`#ifdef` 风格注释** 手工维护多份拷贝，易 **漏合并**。

## 9. 校验工具

```bash
dtc -I dtb -O dts -o - your.dtb | less   # 反编译确认最终合并结果
```

确认 **`status = "okay"`** 的节点在 **最终 dtb** 中确实存在。

## 10. 深度专题：属性如何落到驱动字段

以 Panel 为例，`reset-gpios` 经 **GPIO 子系统** 解析为 **`struct gpio_desc *`**，`power-supply` 解析为 **`struct regulator *`**，`panel-timing` 则填充 **`struct display_timing`** 或驱动私有解析结果。若 **Binding 要求 `reg = <0>`** 而漏写，部分 **MIPI DSI panel** 仍可能工作，但 **多 DSI 设备树拓扑** 会错乱。**`#thermal-sensor-cells` 之类无关属性** 误拷贝进 panel 节点，少数校验严格的驱动会 **probe 失败**，因此 **复制粘贴必须逐行审计**。

**时钟属性**常见写法为 **`assigned-clocks`、`assigned-clock-rates`**，用于 **固定 DSI bit clock 或像素时钟_parent**。若只开 **控制器时钟** 而未设 **链路所需 pll**，表现为 **寄存器可读但无 HS 输出**。**`clock-frequency` 在 panel-timing 中** 与 **`drm_display_mode.clock`（kHz）** 对应，注意 **单位换算**：有的手册给 **Hz**，设备树写 **71000000** 表示 **71MHz**，而内核 mode 里可能是 **71000**（kHz），**混淆会导致 modetest 选 mode 时偏差**。

**`video-mode` / `dsi,flags`** 一类属性在不同 SoC 上语义不同：可能选择 **burst/non-burst、sync pulse/sync event**，错误组合的症状是 **屏能亮但边缘抖动** 或 **偶发行不同步**。务必 **以 Binding 文档枚举值为权威**，不要用 **他厂同名属性** 猜测。

## 11. 深度专题：pinctrl 与电源域的交叉验证

**pinctrl-default** 与 **pinctrl-sleep** 两套状态若 **sleep 时把 DSI lane 切成 GPIO 且默认态错误**，会造成 **resume 后第一次点亮失败**。建议在 **第一次 bringup** 就 **用示波器看 resume 后 lane 是否回到 LP 正确态**。**power-domains** 多颗时，注意 **加载顺序**：有的域在 **display driver probe** 时尚未 **genpd 初始化**，会 **-EPROBE_DEFER**，这是正常现象；若 **永远 defer**，检查 **父节点 status** 与 **依赖的 bus**。

## 12. 小结

DTS 错误是最常见的 **“驱动根本没 probe”** 原因，也是 **“能 probe 但时序 subtly 错”** 的根源。改完 **`make dtbs`** 后务必 **确认启动日志加载的是正确 dtb 文件名**，并用 **反编译 dtb** 核对 **合并结果**；对 **时钟单位、dsi flags、pinctrl sleep** 三类做 **专项检查**。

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

