# 高通音频整体架构

## 一、分层总览：从应用到 Codec

高通智能手机音频栈可概括为：**Android 音频框架（AudioFlinger、AudioPolicy）** → **Vendor HAL（audio_hw 与 PAL 等）** → **ADSP 固件中的音频子系统（AFE、ASM、ADM 及各类 PP）** → **Codec 与功放（如 WCD9380、WCD9385、WCD9395、WSA883x 等）** → **换能器（扬声器、受话器、耳机、麦克风）**。数据面承载 **PCM、压缩码流、语音通话混合流**；控制面承载 **路由、音量、音效参数、时钟与电源**。理解各层边界，有助于区分「策略问题」与「驱动/硬件问题」，缩短 BringUp 与客诉定位周期。

**AudioPolicy** 决定 **用哪条设备、哪种采样率、是否独占、是否蓝牙优先**；**AudioFlinger** 负责 **混音、线程调度、与 HAL 的读写循环**。Vendor 侧 **audio.primary** 实现将 Android **use case** 映射到 **PAL（Platform Abstraction Layer）** 或旧式 **AGM/ACDB** 路径，再经 **IPC** 与 **ADSP** 交互。底层 **Codec** 完成 **ADC/DAC、增益、耳机检测、D 类功放驱动**，并与 **PMIC、SoundWire/SLIMBUS** 总线相连。

## 二、LPASS 子系统角色

**LPASS**（Low Power Audio Subsystem）是 SoC 上围绕音频与语音的低功耗域集合，通常包含 **ADSP（Hexagon）**、**LPI（Low Power Island）相关逻辑**、**音频接口（I2S/SLIMBUS/SoundWire）**、**DMA 与内存子系统**。手机待机播放、语音唤醒、VoLTE 等场景依赖 **LPASS** 在相对低的功耗下维持 **实时性**。BringUp 时要核对 **时钟树、电源域、唤醒源** 是否与 **BSP 发布说明** 一致；错误的 **rail 顺序** 会导致 **上电爆音** 或 **录音底噪**。

**ADSP** 运行 **签名的音频固件（ADSP image）**，提供 **AFE（Audio Front End）** 管理 **物理端口与 TDM/I2S 映射**；**ASM（Audio Stream Manager）** 管理 **会话级音频流**；**ADM（Audio Device Manager）** 管理 **设备拓扑与路由矩阵**。**PP Module** 在流上挂载 **EQ、DRC、ANC、Vol、MSR** 等处理。用户空间通过 **PAL** 下发 **device/module/topology** 选择，固件侧按 **ACDB** 提供的 **校准参数** 实例化图。

## 三、HAL 与 PAL：从 use case 到拓扑

高通新平台逐步统一到 **PAL**，抽象 **Device、Stream、Session、Resource Manager**。HAL 将 **AUDIO_USAGE、CONTENT_TYPE、SOURCE、FLAGS** 组合成内部 **use case id**，再查询 **音频策略表** 决定 **打开哪些后端、需要几路麦克风波束、是否启用回声消除**。与 **Bluetooth、USB、HDMI** 协同时，要注意 **采样率转换** 与 **时钟主从关系**，否则会出现 **变速变调** 或 **周期性断音**。

**ACDB（Audio Calibration Database）** 描述 **设备-模块-参数** 映射；运行时通过 **ACDB Loader** 与 **GSL（Graph Service Layer，视代际命名）** 将 **Topology** 绑定到具体 **Session**。若 ACDB 与 **BSP 版本** 不匹配，典型现象是 **无声、音量异常、EQ 不生效** 或 **开机音频服务崩溃**。

## 四、Codec 与硬件通路

**WCD 系列 Codec** 集成 **多路 ADC**（数字麦克风、模拟麦）、**立体声 DAC**、**耳机放大器、D 类扬声器驱动接口**，并通过 **SoundWire 或 SLIMBUS** 与 **SoC** 连接。**WSA** 系列为 **智能功放**，常配合 **IV 检测、温度保护、箱模补偿**。扬声器通路可能经过 **DSP 后处理** 再进 **Codec/功放**；耳机通路要处理 **接地检测、Type-C 数字耳机、OTG 供电冲突**。

## 五、数据流与控制流简例

**音乐播放**：应用 → AudioTrack → AudioFlinger 混音 → HAL 写 → PAL 打开 **PCM 播放流** → ADSP **ASM** 建链 → **AFE** 绑定 **Speaker/Headphone 端口** → Codec DAC → 功放。**录音**：**RecordThread** → HAL 读 → ADSP **AFE 捕获端口** → **ASM 回传** → 应用。**通话**：**MODE_IN_COMMUNICATION** 触发 **语音拓扑**，涉及 **双向 AFE 端口、语音后处理、蓝牙 offload** 等，路径与媒体播放显著不同。

## 六、与显示、传感器、调制的协同

**HDMI/DP 显示音频**、**屏幕录制带系统声**、**超声波指纹** 可能与 **音频 DMA、时钟 MCLK** 共享资源。**FM、调制解调语音** 在部分方案上经 **数字接口** 汇入 **ADSP**。架构评审应维护 **「音频资源冲突表」**，标明 **互斥 use case** 与 **fallback 策略**。

## 七、调试分层建议

**无声**：先确认 **AudioPolicy 路由** 与 **PAL 日志** 是否成功 **open device**；再查 **ADSP SSR** 与 **ACDB 加载**；最后量 **Codec 模拟输出**。**噪声/失真**：查 **电源纹波、地参考、麦克风偏置、增益 staging**。**间歇性**：关注 **thermal throttling、DVFS、蓝牙共存**。

## 八、电源、Pop 噪声与时序

**上电/下电顺序** 与 **mute/unmute 时序** 是 **pop 音** 的主要可控因素。应在 **Codec 驱动** 中实现 **延迟 unmute** 与 **提前 mute**，并与 **PAL** 的 **device prepare** 对齐。**DC 偏移** 校准与 **HPF** 开关也会影响 **耳机插入瞬间** 的听感。硬件上 **耦合电容、耳机座接地、扬声器地回路** 需 SI/PI 评审；软件上要在 **suspend/resume** 路径避免 **DAC 仍在输出时断电**。

## 九、多声道、空间音频与 offload

**空间音频、多声道内容** 可能走 **DSP offload** 或 **CPU 软解**，要核对 **通道映射、元数据（Metadata）** 与 **设备能力**。**Bluetooth A2DP、LE Audio** 有独立 **编码器延迟** 与 **重采样** 链，问题常表现为 **口型不同步**，需在 **Policy** 层调整 **深缓冲** 或 **低延迟模式** 的取舍。车载 **USB Audio Class** 则要处理 **不同采样率枚举** 与 **独占模式**。

## 十、安全、隐私与录音权限

**录音通路** 涉及 **隐私合规**：**HAL** 与 **ADSP** 侧应确保 **无静默旁路**；**工厂测试 mic** 与 **语音助手唤醒** 要在 **权限与 SELinux** 上隔离。**加密通话、会议录制** 可能启用 **硬件加速或安全域**，BringUp 要验证 **密钥注入路径** 与 **失败降级**。

## 十一、术语与接口速记

**Use Case**：Android 与 PAL 内部对「场景」的抽象，如 **Deep Play、Low Latency Record、In Call**。**Topology**：ADSP 内模块图实例。**Port**：AFE 侧物理或逻辑连接点。**Session**：ASM 管理的流会话。**Device Pair**：ADM 中的输入输出配对。**ACDB**：参数数据库。**UCM**：用户空间 mixer 映射。新人可先背 **「Policy 定路、PAL 开图、ADSP 跑流、Codec 出模拟」** 四步口诀，再展开细节。

## 十二、小结

高通音频是 **Framework 策略 + HAL/PAL + ADSP 图 + Codec 硬件** 的链条，**LPASS** 提供低功耗与实时处理底座。**ACDB/Topology** 把参数与路由固化成可发布资产。**Pop 时序、多声道与蓝牙延迟、隐私边界** 是量产前后高频问题点。坚持 **分层取证、use case 矩阵、硬件 SI 对齐与术语统一**，并把 **SSP 接口** 写清，可显著提升 BringUp 效率与客诉闭环速度。建议继续阅读 **ADSP、WCD、BringUp** 三篇专题以形成闭环知识。

## 十三、扩展阅读与标准文档

工程上可对照 **Android Audio 架构官方文档、AGM/PAL 发布说明、Codec Data Sheet、USB Audio Class 规范、蓝牙 HFP/A2DP 规范**。**高通内部集成指南** 以 **NDA 渠道** 获取，版本须与 **BSP 标签** 严格对应。遇到 **与文档冲突** 的硬件实现，以 **原理图与示波器测量** 为准并 **反馈给 FAE** 更新勘误表。
