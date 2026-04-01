# SDE 驱动详解（DPU / DRM-KMS）

## 一、SDE 与 DPU 在软件中的位置

**SDE 驱动** 作为 **msm_drm** 的核心后端，实现 **Linux DRM/KMS** 语义：**Plane** 描述图层数据源；**CRTC** 描述 **扫描时序与输出管道**；**Encoder** 将 **数字视频流编码为面板或外接接口所需格式**；**Connector** 描述 **物理连接器与 EDID/DP 训练状态**。用户空间 **HWC** 通过 **ioctl（DRM_IOCTL_MODE_*、DRM_IOCTL_ATOMIC_*）** 提交状态，**SDE** 在 **atomic_check** 阶段做 **资源冲突检测**，在 **atomic_commit** 阶段 **编程硬件寄存器** 并在 **VBlank** 或 **完成中断** 时 **signal fence**。

## 二、Plane、CRTC、Encoder、Connector 实现要点

**Plane** 需声明 **支持的 format modifier（含 UBWC、线性）**、**最大缩放比、旋转能力**。**SDE** 将 **HAL 的 Layer** 映射为 **具体 SSPP 实例**，当 **需求超出硬件能力** 时回退 **GPU 合成**。**CRTC** 维护 **mode（hdisplay、vdisplay、refresh、porch）** 与 **Colorimetry**。**Encoder** 处理 **DSI/DP/eDP** 特定设置。**Connector** 维护 **连接状态、EDID、HDR 静态元数据、自适应同步（若支持）**。

## 三、SSPP 类型与功能差异

**VIG（Video/Graphics）Pipe** 通常支持 **较高质量缩放与 YUV 格式**。**DMA Pipe** 多用于 **RGB/UI 层**。**Cursor Pipe** 用于 **小尺寸光标** 以降低 **GPU 负担**。具体能力因 **芯片代际** 而异，**HWC** 必须查询 **Capabilities** 做 **分层决策**。错误分配会导致 **格式不支持或合成失败**。

## 四、Layer Mixer 与 DSPP 色彩处理

**LM** 将多 **SSPP** 按 **Z-order** 与 **Alpha** 合成。**DSPP** 在 **LM 后** 提供 **全局色彩调整**：**Demura（Mura 补偿）**、**3x3 Gamut 矩阵、Gamma、HSIC** 等。 **PCC（Panel Color Correction）** 与 **IGC** 用于 **面板批次差异校准**。参数常由 **厂商用户空间服务** 下发，需与 **产线校准流程** 绑定。

## 五、Writeback 通路

**Writeback Connector** 或 **内部 Writeback Block** 可把 **CRTC 输出** 写入 **内存 Buffer**，用于 **屏幕录制、GPU 纹理更新、调试 dump**。需配置 **与主屏相同的 mode** 或 **独立缩放**，并处理 **fence** 与 **buffer 对齐**。**安全内容** 路径可能 **禁止 Writeback** 或 **返回黑帧**，要符合 **DRM 策略**。

## 六、Bandwidth 管理与 QoS

**SDE** 在 **ModeSet** 时根据 **分辨率、 bpp、重叠层数、压缩（DSC/UBWC）** 估算 **数据量**，向 **RPM/ICB** 请求 **总线带宽**。**Underflow** 日志与 **CRC** 校验用于定位 **带宽不足或时钟未到位**。**超分、游戏高刷、相机预览叠加** 等场景要在 **系统级** 预留 **Headroom**。

## 七、调试与 sysfs/debugfs

常用 **debugfs**：**sde_dbg、connector status、plane state dump**。**CRC** 可对比 **预期图案**。**dmesg** 中 **sde_encoder、sde_crtc、sde_connector** 关键字辅助定位。避免在 **量产内核** 长期打开 **高噪声 log**。

## 八、自刷新、Partial Update 与功耗

**Self Refresh Panel** 允许 **SoC 侧降低刷新** 以省电，但 **TE 与缓冲区更新** 需严格同步，否则 **残影**。**Partial** 更新依赖 **ROI 与 damage 矩形**；**SDE** 与 **HWC** 要 **合并无效区域** 以 **减少带宽**。**AOD** 常走 **低帧率 + 区域刷新**，注意 **烧屏补偿** 与 **像素迁移策略**。

## 九、同步：VBlank、Present Fence 与 Jank

**Present fence** 连接 **应用渲染** 与 **显示扫描**。**Missed VSync** 在 **systrace** 上显示为 **jank**；原因可能是 **GPU 超时、CPU 调度、带宽不足**。调试时同时观察 **SDE underflow** 与 **GPU fence**。

## 十、错误注入与健壮性测试

可在 **实验分支** 注入 **带宽限流、随机 ESD、热插拔 DP** 验证 **恢复路径**。**Watchdog** 与 **超时 commit** 应有 **降级策略**（**降分辨率/关 DSC**），避免 **整机死机**。

## 十一、与 GPU、内存分配器的协同

**Gralloc/Ion** 分配的 **显示 Buffer** 需满足 **对齐、pitch、modifier**。**GPU 写完** 与 **显示读** 之间依赖 **fence**；若 **GPU 驱动** 升级引入 **cache 策略变化**，可能出现 **偶现花屏**。SDE 团队与 **GPU 团队** 应 **联合建立回归用例**。**内存不足** 时 **HWC** 可能 **关闭部分 Overlay**，表现为 **功耗升高**，需在 **性能看板** 上监控。

## 十二、小结

SDE 驱动把 **DPU 硬件** 映射为 **标准 DRM 对象**：**SSPP/LM/DSPP/INTF** 对应 **Plane/Mixer/后处理/输出**。**资源分配、格式与带宽** 是 HWC 与内核协同的核心约束。**Writeback、DSPP、自刷新与 Partial** 连接 **功能、品质与功耗**。**GPU/Gralloc/fence** 协同是隐藏风险点。深入理解 **atomic commit 时序、underflow 与 VSync** 关系，是优化 **高刷、HDR、多窗** 体验的基础。

