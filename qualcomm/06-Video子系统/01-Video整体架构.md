# 高通视频编解码整体架构

## 一、分层概览

高通平台视频处理采用自顶向下的清晰分层：用户空间多媒体框架通过标准接口与硬件抽象层（HAL）交互，HAL 将请求转换为厂商专用实现，最终由内核 V4L2 媒体子系统驱动 Venus 或 Iris 视频处理单元（VPU），完成与固件的协同与硬件加速。

典型数据路径可概括为：**应用与框架 → MediaCodec / OMX / Codec2 → OMX/C2 HAL（如 libOmxVdec、libOmxVenc 及对应 C2 组件）→ 内核 V4L2 M2M 驱动（venus / iris）→ 固件与 VPU 硬件**。各层职责分离：框架负责缓冲生命周期、同步与策略；HAL 负责将 Android 缓冲格式、配置参数映射为驱动 ioctl/控制项；驱动负责队列管理、会话与电源；固件执行具体编解码管线。

## 二、用户空间：MediaCodec、OMX 与 Codec2

**MediaCodec** 是 Android 推荐的上层 API，内部可绑定 OMX 或 Codec2 后端。应用通过 `MediaCodec` 配置 MIME 类型、分辨率、码率、Profile 等，以 Surface 或 ByteBuffer 方式输入输出。高通平台通常通过 APEX 或 vendor 分区提供与芯片匹配的编解码实现。

**OpenMAX IL（OMX）** 历史上是 Android 的主要插件接口。高通 OMX 组件命名上常见 `OMX.qcom.video.decoder.*`、`OMX.qcom.video.encoder.*`，实现位于 vendor 库中（如 libOmxVdec、libOmxVenc 等），向下调用内核或用户态 shim，与 V4L2 节点配合。新平台仍可能保留 OMX 以兼容旧应用，但新开发趋向 C2。

**Codec2（C2）** 是 Google 推动的新一代编解码框架，组件以 `c2.qti.*` 等形式出现，与 OMX 并行存在时可由 `mediaswcodec` / 厂商策略选择默认实现。C2 在缓冲共享、异步模型和功耗策略上更贴近现代 SoC，高通 C2 插件同样会落到 V4L2 与 Venus/Iris 驱动栈。

## 三、HAL 层：libOmxVdec / libOmxVenc 与映射关系

HAL 层将框架的 `OMX_*` 或 C2 配置转换为驱动可见的格式：例如将 H.264 SPS/PPS、H.265 VPS/SPS/PPS 通过扩展或控制命令下发；将输入为 NV12、NV21 或厂商专用分块格式与 `VIDEO_CAPTURE` / `VIDEO_OUTPUT` 队列对齐。编码路径还需处理码率控制模式（CBR/VBR）、I 帧间隔、层次编码等。

命名上的 **libOmxVdec**、**libOmxVenc** 代表解码与编码 OMX 核心库，常与 `libmm-omxcore`、平台专用插件共同加载。实际设备上具体 so 名称可能随代际与分支变化，但“OMX 插件 → V4L2”这一关系在高通视频栈中具有共性。

## 四、内核：V4L2 与 venus / iris 驱动

Linux 内核中，高通视频加速通常位于 `drivers/media/platform/qcom/venus/`（及部分平台对 Iris 的扩展或并列实现）。驱动以 **V4L2 Memory-to-Memory（M2M）** 模型暴露设备节点：应用侧通过 `VIDIOC_S_FMT`、`VIDIOC_REQBUFS`、`VIDIOC_QBUF` / `DQBUF` 管理捕获与输出队列。解码时压缩码流进入一路队列，解压后的 YUV 从另一路取出；编码则相反。

**Venus** 为高通沿用多年的视频处理器品牌；新一代部分产品线引入 **Iris** 命名，驱动与固件接口在演进中保持与 V4L2、HFI（Host Firmware Interface）等概念延续。驱动负责：会话创建与销毁、与固件的 IPC（HFI 消息）、时钟与电源域开关、IOMMU 映射、错误恢复等。

## 五、硬件：Venus VPU / Iris VPU

硬件侧包含专用视频核心、子系统互连、DMA 及与显示/相机子系统的带宽协调。VPU 内部分为码流解析、运动补偿、变换与环路滤波等流水线阶段，具体微架构随代际升级（支持更高分辨率、10bit、AV1 等）。固件以二进制形式由驱动加载，运行在 VPU 侧或关联的 DSP/微核上（依平台文档而定），与主机通过 HFI 交互。

## 六、支持的编解码标准与 Profile / Level

以下为用户态与驱动常见能力归纳（具体以芯片数据手册与发布说明为准）：

**H.264 / AVC**：通常支持 Baseline、Main、High 等 Profile；Level 覆盖从移动常见分辨率到 4K 档位，受内存带宽与 VPU 规格限制。**H.265 / HEVC**：Main、Main 10 等；高分辨率与 10bit 需确认是否受 Profile-tier-level 与内存约束。**VP9**：Profile 0/2（8bit/10bit）在较新平台常见，用于 Web 与流媒体场景。**AV1**：新一代平台逐步引入硬件解码（及少数场景下的编码能力），Profile、Level 与最大分辨率需查阅对应 SoC 说明。

编码侧一般对 Profile/Level、最大码率、最大瞬时码率、B 帧数量等有单独限制；解码侧除 Profile/Level 外，还需关注 **Max MB/s、DPB 容量、参考帧数量** 等，避免出现“规格上支持某 Profile，但高帧率 4K 仍失败”的情况。

## 七、缓冲、同步与 Surface 路径

Android 上硬解硬编常与 **GraphicBuffer / Gralloc** 及 **Surface** 绑定。解码输出到 Surface 时，框架通过 **BufferQueue** 协调生产者与消费者；HAL 与驱动需保证 **释放 fence** 与 **呈现时间戳** 语义正确，否则会出现画面撕裂或音视频不同步。ByteBuffer 路径则更多涉及 **拷贝与对齐**，对高分辨率场景不利，故产品侧多优先 Surface 零拷贝。

**MediaCodec** 在异步模式下以 **回调** 交付输入/输出缓冲索引；同步模式下由应用轮询。无论何种模式，**及时归还缓冲** 都是避免吞吐下降的关键：若应用持有输出缓冲过久，解码器内部参考帧队列可能阻塞，表现为卡顿或帧率骤降。

## 八、安全视频与受保护路径概览

受版权保护的内容（如部分流媒体）可能走 **Widevine** 等 DRM 方案，要求 **安全解码路径**：密钥与明文视频在受信任执行环境或硬件隔离域中处理，最终仅将受控内容输出到安全 Surface。该路径可能限制 **截屏、录屏、非安全显示 sink**，并在 OMX/C2 层体现为额外能力与错误码。BringUp 安全通路时，除 VPU 外还需 **TEE、显示控制器、HDCP** 等链路联调，问题定位往往跨子系统。

## 九、调试与版本协同

日常问题可分为 **协商类**（组件找不到、格式不支持）、**运行类**（花屏、绿屏、随机停止）、**资源类**（OOM、fd 泄漏）。建议在每一层开启相应日志：logcat 中 **MediaCodec、OMX、C2、gralloc** 标签；内核中 **venus** 相关动态调试或 `dmesg`。版本方面，**内核驱动、固件、vendor HAL、DRM 组件** 应来自同一 BSP 基线或经厂商验证的组合，混编不同来源二进制是线上疑难故障的常见根因。

## 十、代际差异与迁移注意

较早平台以 **OMX + Venus** 为主，新平台 **Codec2 默认化** 与 **Iris** 能力扩展并行推进。迁移应用时，除 API 层从 OMX 迁 C2 外，还需关注 **色彩范围（limited/full range）**、**HDR 静态/动态元数据** 是否在整条链路上透传。OEM 若在框架层做 **策略覆盖**（例如强制某分辨率走软解），会在日志中表现为组件选择异常，需与 `media_codecs.xml` 等配置对照。

芯片手册中的 **Level** 与 **Tier** 组合决定最大码率与缓存图片尺寸；流媒体实际码流若使用 **高参考帧数、长 GOP、B 帧层级**，可能瞬时超过标称 Level 的 **DPB** 约束，导致硬解拒绝或首帧长时间等待。此类问题软件侧可通过 **转码或服务端参数** 规避，硬件侧则需严格按规格验收。

从系统集成角度，视频与 **音频时钟**、**显示刷新率**、**屏幕旋转** 共同决定观感。硬解路径下若 **PTS/DTS** 处理与 **A/V sync** 算法在框架层存在补丁，可能仅在特定片源或特定帧率暴露问题。建议在架构评审中明确 **各层负责的时钟域**，避免在 HAL 与驱动之间重复或遗漏时间戳修正。

另需了解 **多实例与优先级**：同一 VPU 上并发多路解码时，调度策略可能由驱动固件与上层 **MediaCodec 策略** 共同决定。画中画、分屏、会议多路视频等场景下，若未预留 **带宽与实例配额**，会出现 **某一路降帧** 而日志仅显示队列阻塞。架构文档中应写明 **最大并发路数与降级顺序**，便于测试用例覆盖。整机功耗优化还可能引入 **分辨率自适应** 与 **后台降码率**，与纯硬件规格表并列呈现可减少研发与产品之间的理解偏差。

## 十一、小结

高通视频栈从 MediaCodec/OMX/C2 到 libOmxVdec/libOmxVenc 等 HAL，再经 V4L2 venus/iris 驱动与固件，最终落到 Venus/Iris VPU。理解分层与队列方向（解码/编码的 CAPTURE/OUTPUT 语义）是调试花屏、卡顿与协商失败的基础；标准与 Profile/Level 必须以目标芯片的正式文档与 CTS/VTS 行为为准交叉验证。结合缓冲同步、安全路径、版本一致性与代际迁移要点，可系统性地缩短多媒体问题定位周期。
