# 高通 ADSP 音频处理

## 一、Hexagon ADSP 与固件加载

**Hexagon DSP** 在高通方案中承担 **低功耗、高吞吐的音频与语音信号处理**。**ADSP 固件** 以 **图像包** 形式由 **boot 链或用户空间服务** 加载，需 **签名与版本匹配**。**SSR（Subsystem Restart）** 会在 **看门狗、非法访问、固件断言** 时触发，表现为 **短暂无声、录音失败、通话掉线**。BringUp 要确认 **adsp.mdt、adsp.b** 等 **firmware 分区路径**、**权限** 与 **early boot 日志** 无 **load fail**。

**QDSP6** 架构下，音频运行在 **RTOS/QuRT** 环境，强调 **确定性时序**。用户空间通过 **FastRPC、HAPR、PAL IPC**（随代际变化）与 **ADSP** 通信。**Buffer** 多在 **DMA 友好区域** 分配，注意 **cache 一致性** 与 **对齐**，否则会出现 **周期性噪声** 或 **断续**。

## 二、AFE：Audio Front End 端口管理

**AFE** 负责 **数字音频端口** 与 **物理接口** 的映射：如 **MI2S、TDM、SLIMBUS、SoundWire、PCM、BT SCO** 等。**Port ID** 与 **硬件连接器** 的绑定在 **ACDB/Topology** 与 **DTS** 中共同定义。**采样率、位宽、时钟主从、帧长** 必须在 **AFE 侧与 Codec 侧** 一致。常见故障：**MCLK/BCLK/LRCK** 比例错误导致 **变速**；**TDM slot** 映射错误导致 **声道错位**。

**Loopback**、**EC Reference**、**侧音（Sidetone）** 也在 **AFE 图** 中体现。语音通话 **AEC** 需要 **干净的参考通路**，若 **参考 tap 点** 选错，会出现 **残余回声大** 或 **双讲抑制过猛**。

## 三、ASM：Audio Stream Manager 流管理

**ASM** 管理 **会话级流**：打开、启动、暂停、刷新、关闭；维护 **环形缓冲** 与 **时间戳**。**Session ID** 与 **Stream ID** 在日志中是关键索引。多路并发（**音乐 + 通知 + 导航**）依赖 **ASM 的混音策略** 与 **优先级**。**Gapless、Compressor、Offload** 等特性会改变 **ASM 内部图**。

**Underrun/Overrun** 在日志中常体现为 **XRUN**，可能与 **CPU 频率、调度、总线带宽** 相关，也可能与 **HAL 写线程** 优先级不足有关。**低延迟录音** 场景要缩小 **period size** 并评估 **唤醒延迟**。

## 四、ADM：Audio Device Manager 设备路由

**ADM** 维护 **设备拓扑**：**扬声器、耳机、蓝牙、USB、HDMI** 等 **sink**，**builtin mic、headset mic、USB mic** 等 **source**。**Device Pair** 与 **Use Case** 绑定决定 **打开哪些端口、加载哪些后处理**。**设备切换瞬间** 需要 **淡入淡出** 与 **重配图**，否则 **爆音或路由卡死**。

**HFP、A2DP、LE Audio** 切换时，**ADM** 与 **蓝牙协议栈** 协同；异常时会出现 **SCO 已连但无下行**。此时要同时抓取 **蓝牙 HCI log** 与 **ADSP adm log**。

## 五、PP Module：音效与语音处理

**PP（Post-Processing）模块** 以 **拓扑节点** 形式插入流：**EQ、DRC、MBD、Limiter、Volume、ANC、Custom MSR** 等。参数来自 **ACDB** 或 **运行时 API**。**模块顺序** 影响听感：**Limiter 位置** 不当会导致 **整体发闷**；**EQ 在 DRC 前或后** 会改变 **动态范围表现**。

**语音场景** 常启用 **AEC、NS、AGC、Wind Noise**；**会议场景** 可能启用 **多麦波束**。模块 **CPU/MCPS 预算** 要在 **热设计** 内评估，否则 **高温降频** 会触发 **语音卡顿**。

## 六、ACDB 与 ACPH 参数管理

**ACDB** 存储 **校准表、设备拓扑、模块链、增益曲线**；**ACPH（Calibration Protocol Handler）** 相关工具用于 **产线校准、实验室调音**。**GID/PID** 等标识要与 **硬件 BOM** 一致。**多项目复用** 时，禁止简单复制 **ACDB 二进制** 而不更新 **设备掩码**，否则 **无声或路由错误**。

**版本管理** 建议：**ACDB 版本号、BSP tag、机型 SKU** 三元组绑定；OTA 升级时校验 **签名与兼容性**。

## 七、调试与日志实践

开启 **adsp log mask**、**PAL verbose**、**audioflinger dumpsys**。**Tinyplay/Tinycap** 可在 **绕过 Framework** 情况下验证 **底层端口**。**寄存器 dump**（Codec）与 **ADSP 图 dump** 交叉比对，可快速判断问题在 **策略层** 还是 **硬件层**。

## 八、语音通话与 VoNR/IMS 相关图

**IMS 语音** 常经 **调制解调或专用协处理器** 与 **ADSP** 交换 **PCM 或压缩帧**。**抖动缓冲、时钟漂移补偿** 在 **ASM/ADM** 层实现。**EVS、AMR-WB** 等编码器 **bitrate 切换** 时，若 **AFE 端口重配** 不及时，会出现 **短促静音**。调试需抓取 **modem log + adsp log** 对齐 **RTP 时间戳** 与 **本地 audio timestamp**。

## 九、低功耗音频与语音唤醒

**VA（Voice Activation）**、**Sound Trigger** 路径可能在 **LPI/ADSP 低功耗图** 上常驻。**DMIC 时钟** 与 **Codec 低功耗模式** 要满足 **灵敏度指标**。**误唤醒** 多与 **阈值、环境噪声模型** 相关；**漏唤醒** 多与 **前端增益不足或时钟漂移** 相关。注意 **隐私模式** 下 **硬件 mic 切断** 与 **软件路由** 的一致性。

## 十、多核 DSP 与 Future 平台注意点

平台演进可能出现 **多 DSP 分工** 或 **新 IPC 抽象**，但 **AFE/ASM/ADM** 概念仍延续。升级 BSP 时重点阅读 **Release Note** 中 **拓扑 ID 变更、废弃模块、默认增益表调整**。保持 **自动化冒烟**：**播放 10 s、录音 10 s、通话 1 min**，可在 **每日构建** 上尽早发现 **固件不兼容**。

## 十一、与厂商定制音效、第三方 APK 的边界

**Dirac、Dolby、MiSound** 等方案可能在 **ADSP PP** 或 **HAL 预处理** 插入链路。要明确 **授权检测、参数签名、失败降级**。**第三方录音 APK** 若 **bypass 标准 API**，可能 **绕过 AEC/NS**，表现为 **通话或语音助手互相干扰**。架构上应 **鼓励走 AudioRecord 官方路径**，并在 **文档** 中标明 **不支持的内录方式**。

## 十二、实验建议（动手加深理解）

可在 **userdebug** 设备上尝试：**修改 UCM 切换通路**、**用 tinymix 单步 mute/unmute**、**故意加载错误 ACDB 观察崩溃栈**、**开关蓝牙对比 ADM 日志**。每次实验记录 **前后寄存器 diff** 与 **听感描述**，比单纯阅读文档更易建立 **直觉**。

## 十三、小结

ADSP 侧 **AFE/ASM/ADM/PP** 构成音频「实时操作系统」：**AFE** 接物理世界，**ASM** 管流，**ADM** 管路，**PP** 塑造听感，**ACDB** 提供可发布参数。固件加载、SSR、端口时钟、语音图、低功耗唤醒与第三方方案边界是 BringUp 与维护的高频风险点。建议与 **HAL/PAL、Codec 驱动** 连读，并维护 **use case → topology → log tag** 与 **每日音频冒烟** 以锁住回归边界；结合 **动手实验** 可加速新人成长。
