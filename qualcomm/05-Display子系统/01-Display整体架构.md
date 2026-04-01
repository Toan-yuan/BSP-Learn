# 高通 Display 整体架构

## 一、分层：SurfaceFlinger 到面板像素

高通 Android 显示栈自上而下为：**应用与 WindowManager** → **SurfaceFlinger（合成与调度）** → **HWComposer（HWC）HAL** → **内核 DRM/KMS（msm_drm 与 SDE 驱动）** → **显示硬件（MDSS/MDP/DPU）** → **面板接口（DSI/eDP/DP）** 与 **时序控制器（TCON）**。图形 Buffer 经 **Gralloc** 分配，带有 **format、usage、stride**；**HWC** 决定 **哪些 Layer 走 GPU 合成、哪些 Layer 由硬件 Plane 直接扫描**，直接影响 **功耗与帧率稳定性**。

**SDE（Smart Display Engine）** 或代际上的 **DPU（Display Processing Unit）** 提供 **多路 Pipe、缩放、色彩处理、Writeback** 等能力。软件侧通过 **DRM Atomic Commit** 一次性提交 **Plane、CRTC、Encoder、Connector** 状态，减少 **撕裂与闪烁**。

## 二、硬件抽象：Pipe、Mixer 与接口

常见概念：**SSPP（Source Surface Pipe）** 作为 **图层输入源**；**VIG、DMA、Cursor** 等 **SSPP 类型** 能力不同（缩放、格式、旋转支持各异）。**LM（Layer Mixer）** 将多路 SSPP 合成到 **显示流水线**。**DSPP（Display Stream Post Processor）** 提供 **色彩矩阵、Gamma、HSIC、IGC、PCC** 等后处理。**INTF（Interface）** 对接 **DSI/DP** 等输出。**Writeback** 将合成结果写回内存，用于 **录屏、GPU 读回、调试抓帧**。

## 三、数据流与合成架构

**应用 UI、视频 Surface、光标、壁纸** 对应不同 **Z-Order** 与 **Blend 模式**。**SurfaceFlinger** 计算 **可见区域与 damage**；**HWC** 为每个 **Layer** 分配 **Plane** 或标记 **Overlay**。视频 **DRM 内容** 可能走 **安全通路（Secure）**，需要 **ION 安全 heap** 与 **TrustZone** 协同。**屏幕旋转** 时，**Panel 方向、HWC transform、Sensor** 要一致，否则 **触控映射错位**。

## 四、内核 DRM/KMS 与 msm_drm

**msm_drm** 集成 **SDE Driver**：注册 **DRM Plane、CRTC、Encoder、Connector**；处理 **ModeSet、PageFlip、VBlank、Self Refresh**。**ESD 恢复、Panel 掉电** 等事件由 **内核与 HWC** 协同。**Fence** 同步 **GPU 渲染完成** 与 **显示扫描开始**，避免 **未渲染完即上屏**。

## 五、带宽、QoS 与显示子系统性能

高分辨率 **120 Hz、10 bit、DSC** 对 **内存带宽** 要求极高。**CRTC vote、AB vote、QoS** 需在 **SDE** 中正确配置，否则 **underflow** 表现为 **横向撕裂、闪线**。**GPU、相机、显示** 并发时要做 **系统级带宽预算**。

## 六、多显示与扩展屏

**DP Alt Mode、无线投屏、副屏** 可能对应 **多个 Connector**。**Extended Mode** 下 **独立 CRTC** 与 **克隆模式** 的 **时序与色彩空间** 不同。**HDMI/DP 音频** 常与 **显示链路** 共享 **EDID/AUDIO INFOFRAME**，需与 **音频 ADSP 路由** 对齐。

## 七、调试分层

**黑屏**：**背光、Panel 供电、DSI 时钟、ModeSet 成功否、ESD**。**花屏**：**格式、stride、压缩、DSC slice**。**闪屏**：**自刷新、TE、PLL、EMI**。**偏色**：**DSPP、Gamma、Demura**。

## 八、HDR、色彩空间与元数据

**HDR10、HDR10+、Dolby Vision（若授权）** 要求 **传递静态/动态元数据** 至 **Panel 或 TCON**。**Tone Mapping** 可能在 **DPU、GPU 或面板侧** 完成，需明确 **责任边界**。**色域 BT2020、PQ/HLG** 与 **sRGB 内容** 混排时，**SurfaceFlinger 色彩管理** 与 **HWC 能力** 必须对齐，否则 **相册与视频观感不一致**。**亮度钳位** 与 **APL 限制** 影响 **高光细节**，需与 **电池与热策略** 协同。

## 九、安全显示、TUI 与截屏策略

**支付、锁屏敏感界面** 可能标记 **Secure Layer**，**HWC** 与 **GPU** 需 **禁止合成到非安全缓冲**。**TUI（Trusted UI）** 与 **指纹光学** 可能 **抢占显示通路**。**截屏、录屏** 在 **DRM 内容** 下应 **黑屏或降级**，符合 **合规要求**。架构上要清晰 **哪些 Layer 可 Writeback**，避免 **信息泄露**。

## 十、折叠屏、双屏与异形切口

**折叠内屏外屏** 对应 **多 Connector** 与 **不同 Panel 时序**；**展开折叠事件** 触发 **热插拔式 ModeSet**。**刘海/挖孔** 影响 **Layer 裁剪与状态栏布局**；**Round Corner** 与 **Mask** 要在 **HWC 与 SF** 一致。**360° 翻折** 机型要注意 **触控与显示旋转** 的 **传感器融合**。

## 十一、阅读路径与文档体系建议

建议新人按 **本架构篇 → SDE 驱动篇 → DSI/DP 篇 → BringUp 实战篇** 顺序阅读；同时手头常备 **面板厂 PDF、原理图、HWC capability dump、DDR 带宽表**。每季度做一次 **「合成路径走查」**：从 **应用 Surface** 一直追到 **DSI 命令**，更新 **内部 Wiki**，避免 **口头传说** 替代 **文档**。

## 十二、小结

高通显示是 **SurfaceFlinger/HWC + DRM/KMS + SDE/DPU + Panel** 的链条：**Plane/Mixer/DSPP/INTF** 决定合成与色彩能力，**Atomic** 与 **Fence** 决定正确性与流畅度，**带宽 QoS** 决定高刷与多任务稳定性。**HDR 元数据、安全层、折叠多屏** 是现代产品差异化与合规重点。建议结合 **面板规格书** 与 **SDE/DSI 专题** 做实例对照，维护 **Layer 能力表、带宽预算表与走查文档**，形成可持续演进的显示知识体系。

