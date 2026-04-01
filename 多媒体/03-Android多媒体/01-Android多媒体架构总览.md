# Android 多媒体架构总览

## 1. 分层模型

Android 多媒体从应用到驱动典型分为：**应用（Java/Kotlin 或 NDK）** → **Framework API（MediaCodec、Camera2/CameraX、AudioTrack 等）** → **Native 服务与框架（mediaserver、cameraserver、AudioFlinger）** → **HAL（HIDL/AIDL）** → **Kernel Driver（V4L2、ALSA、DRM）**。

该分层保证 **应用沙箱** 不直接访问硬件；**Binder IPC** 承担跨进程调用；**SELinux** 约束服务权限。

## 2. MediaCodec API

**MediaCodec** 提供 **硬件/软件编解码** 的统一接口。应用配置 **MIME 类型、分辨率、码率** 后，通过 **输入 Surface 或 ByteBuffer** 送 YUV/压缩包，从输出端取 **编码码流** 或 **解码帧**。

与 **MediaExtractor/Muxer** 配合可完成播放与转封装。低延迟场景常用 **CBR、低 B 帧、指定 profile**；**异步模式** 可减少阻塞。

底层经 **Codec2** 或旧 **OMX** 路径到 **厂商 Codec HAL**。

## 3. Camera2 与 CameraX

**Camera2** 暴露 **精细控制**：`CaptureRequest`、多 **Surface** 输出（预览、拍照、录像）、**3A 模式**、**元数据**（`TotalCaptureResult`）。适合需要 **同步多流、手动控制** 的应用。

**CameraX** 在 Camera2 之上提供 **生命周期绑定、用例（Preview/ImageAnalysis/VideoCapture）** 与 **设备无关的默认策略**，降低样板代码，适合多数应用快速集成。

数据路径上，帧经 **HAL** 填充 **GraphicBuffer**，进入 **BufferQueue**，由 **SurfaceFlinger** 或应用 **OpenGL/Vulkan** 消费。

## 4. 音频：AudioTrack、AudioRecord、AAudio、Oboe

**AudioTrack/AudioRecord** 是经典 Java/Native API，经 **AudioFlinger** 混音后下到 **Audio HAL**。

**AAudio** 面向 **低延迟** 播放与采集，路径更短，适合 **乐器类应用**。

**Oboe** 是 NDK 封装库，在运行时选择 **AAudio 或 OpenSL ES**，简化 **缓冲与设备路由** 处理。

蓝牙、USB 声卡等路由变化通过 **AudioPolicy** 与 **策略配置** 反映到应用回调。

## 5. SurfaceFlinger 与 HWC

**SurfaceFlinger** 是系统合成器：收集各 **Layer** 的 Buffer，计算可见区域，调用 **HWComposer（HWC）** 决定 **硬件叠加层** 与 **GPU 合成** 分工。

**HWC HAL** 将部分 Layer 直接送到 **显示控制器 Overlay**，降低 GPU 带宽与功耗。**VSYNC** 信号驱动 **Choreographer** 与应用 **渲染节奏**。

视频播放常走 **SurfaceView/TextureView** → BufferQueue → SurfaceFlinger → HWC → Display。

## 6. 与 Linux 子系统的对应关系

内核侧仍是 **DRM/KMS、V4L2、ALSA**；Android 在之上叠 **Gralloc、ion/dma-heap、Binder、HAL**。理解 Linux **dma-buf** 有助于理解 **GraphicBuffer handle** 的跨进程传递。

## 7. 关键系统服务与进程

**cameraserver** 处理 Camera2 请求；**mediaserver/media**（随版本演进）承载 **MediaCodec、Extractor** 等；**audioserver** 内含 **AudioFlinger**。**Binder 调用链** 过长会增加 **延迟**，**Systrace** 可观察 **跨进程段**。

## 8. NDK 与 Jetpack

**NDK** 可直接使用 **AMediaCodec、ACamera** 等 C API；**CameraX** 在 Kotlin 层封装 **生命周期与用例**。选型上，**Camera2** 适合 **深度定制**，**CameraX** 适合 **快速交付**。

## 9. 权限与隐私

**CAMERA、RECORD_AUDIO** 运行时权限与 **AppOps** 控制采集；**后台启动限制** 影响 **通话类应用**。系统 **麦克风/相机指示器** 依赖 Framework 对 **HAL 层活动** 的统计。

## 10. 分区与更新（Treble 相关）

**Vendor 分区** 承载 **HAL 实现**；**System 分区** 升级若 **VNDK/API 不匹配** 可能导致 **Camera 服务崩溃**。OTA 项目需 **联合测试多媒体回归**，不能只测 **启动与电话**。

## 11. 大屏与多窗口

**分屏、自由窗口** 改变 **Surface 尺寸与刷新率**；**per-app 强制横竖屏** 影响 **Camera 预览方向**。Framework 层 **Configuration** 变化会 **重建 Activity**，需注意 **Camera session** 的 **生命周期绑定**。

## 附录：Systrace 标签建议

抓 **5 秒 Systrace** 时勾选 **Camera、Graphics、SurfaceFlinger、HWUI、Audio、Binder**；重点看 **Choreographer#doFrame** 是否 **周期性错过 VSYNC**，以及 **Camera3Device::submitRequests** 与 ** dequeueBuffer** 的 **相位关系**。**Binder 线程池耗尽** 常表现为 **突发卡顿**。

## 练习

用 **dumpsys activity** 与 **dumpsys SurfaceFlinger** 各保存一份，标出 **当前焦点 Activity** 与 **可见 Layer 列表** 的对应关系。

---

**小结**：Android 多媒体是「Framework + 独立进程服务 + HAL + 内核」的协作体。MediaCodec、Camera2、AudioTrack 与 SurfaceFlinger/HWC 构成视频链路的关键 API 与合成枢纽；理解 **服务进程划分、NDK、权限、Vendor OTA 与多窗口** 后，与 Linux 通用栈对照学习可快速迁移系统级知识。

## 附：通读与实验建议（知识库统一补充）

学习多媒体架构宜采用「理论—画图—实测」三步循环：每读完一章先在纸上画出数据流与缓冲归属，再在目标设备上执行对应命令并把输出存档。维护个人笔记时，建议为每条结论标注「验证日期、内核版本、硬件平台」，避免次年换板后旧结论误导团队。跨子系统问题优先建立时间线：从用户操作到中断、再到回调与合成提交，用同一单调时钟源串起来。与驱动同事沟通时，同时给出「现象视频、寄存器快照、最小复现应用」比只给 logcat 更能缩短闭环。性能优化前先做基线测量并固定温控与供电条件，否则对比数据不可比。安全与隐私相关能力涉及法务与合规，日志中若含画面或语音需脱敏与访问控制。英文资料阅读可先整理术语对照表，减少反复查词典造成的上下文丢失。团队可将本目录各文档映射为培训大纲：新员工在两周内完成指定实验与一次案例复盘分享。工具脚本纳入版本管理与 code review，防止危险参数误入产线刷机包。遇到开源社区 issue，尽量提供最小复现与二进制版本信息，回馈上游可缩短自有维护成本。

在 Camera、Display、Video、Audio 四域联调时，建议固定「黄金样本」：同一段视频、同一张测试图、同一段音频，用于跨版本对比。任何驱动或 HAL 升级后先跑黄金样本再扩散全量测试，可尽早发现解码或色彩回归。对显示链路，记录 connector 名称、模式、色彩空间与 EOTF，避免 HDR 与 SDR 混谈。对音频链路，记录采样率、声道布局、重采样路径与蓝牙编码器类型。对 Camera，记录传感器模组批次、镜头序列与标定包版本。对视频编解码，记录码流 profile、level、B 帧策略与码率控制模式。上述元数据应进入缺陷单模板，减少沟通往返。

嵌入式产品常遇「实验室正常、现场异常」：需收集环境温度、电源纹波、线材长度与显示器型号。车规与工规还要考虑振动与 EMC。软件上可增加「自检页」导出上述信息，售后回传后便于复现。对 dma-buf 与 fd 泄漏，建议在调试构建加入周期性采样并上报云端，但注意隐私脱敏。对延迟敏感应用，提供「诊断模式」开关，临时打开时间戳日志与简化 UI，避免常开影响用户体验。

## 附：自检清单（快速扫一眼）

是否明确本页涉及的「生产者与消费者」？是否标出主时钟与从时钟？是否说明缓冲是 mmap、userptr 还是 dma-buf？是否考虑热节流与电源场景？是否记录 fd 与 dmabuf 数量趋势？是否在多进程路径上标注 Binder 或 socket 传递？若任一项为「否」，建议在排障单中补全后再升级结论优先级。

进一步自问：若今日内核升级到下一 LTS，本文哪些段落会失效？哪些命令输出格式可能变化？把「易变点」单独列在笔记顶部，可在版本迁移季节省大量检索时间。若涉及专利编码格式，是否已确认授权与打包合规？若涉及出口管制，是否已完成法务评估？技术结论与合规结论应分栏记录，避免混写导致执行歧义。

## 附：能力成熟度与团队协作

将多媒体能力按「可演示原型—可量产—可长期维护」三档自评：每档对应不同的测试深度与文档要求。跨团队接口用一页纸写清「输入输出缓冲类型、错误码、超时策略」，减少会议复述。对关键路径设置单一负责人（DRI）与备份人，避免知识孤岛。重大版本前做「红队」演练：故意注入延迟与丢包，观察恢复是否符合产品承诺。以上实践与正文技术点互补，可随项目裁剪。

## 附：能力成熟度与团队协作

将多媒体能力按「可演示原型—可量产—可长期维护」三档自评：每档对应不同的测试深度与文档要求。跨团队接口用一页纸写清「输入输出缓冲类型、错误码、超时策略」，减少会议复述。对关键路径设置单一负责人（DRI）与备份人，避免知识孤岛。重大版本前做「红队」演练：故意注入延迟与丢包，观察恢复是否符合产品承诺。以上实践与正文技术点互补，可随项目裁剪。

## 附：能力成熟度与团队协作

将多媒体能力按「可演示原型—可量产—可长期维护」三档自评：每档对应不同的测试深度与文档要求。跨团队接口用一页纸写清「输入输出缓冲类型、错误码、超时策略」，减少会议复述。对关键路径设置单一负责人（DRI）与备份人，避免知识孤岛。重大版本前做「红队」演练：故意注入延迟与丢包，观察恢复是否符合产品承诺。以上实践与正文技术点互补，可随项目裁剪。
