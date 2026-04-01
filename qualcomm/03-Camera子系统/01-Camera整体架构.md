# 高通 Camera 整体架构

## 一、分层概览

高通平台的相机软件栈采用典型的「用户空间—内核—硬件」三层结构。上层通过 Android Camera HAL3 与框架交互，中间由 CamX 与 Chi-CDK 完成管线编排与厂商定制，内核侧通过 KMD（Kernel Mode Driver）抽象 CSIPHY、CSID、IFE、BPS、IPE、OFE 等硬件模块，最终与 Sensor 及 MIPI 物理层对接。理解各层职责与数据流向，是 BringUp、性能优化与问题定位的基础。整机视角下，相机子系统还与 **PMIC、闪光灯驱动、对焦马达、OIS、EEPROM、NPU 预处理** 等模块存在数据与控制依赖，架构文档中应把这些外设纳入「相机生态」统一描述，避免软件团队只盯 ISP 而忽略供电纹波、MCLK 抖动或模组一致性带来的边界问题。

## 二、用户空间：HAL3、CamX 与 Chi-CDK

**Camera HAL3** 面向 Android Camera Service，提供标准的 `configureStreams`、`processCaptureRequest`、`processCaptureResult` 等接口。高通实现通常将 HAL3 请求映射到内部的 Session、Pipeline 与 Buffer 管理。

**CamX** 是高通相机框架的核心：以 **Node** 为最小处理单元（如 SensorNode、IFE Node、IPE Node），多个 Node 通过 **Link** 组成有向图，构成 **Pipeline**；一次相机打开与配置对应一个或多个 **Session**。CamX 负责调度、同步、DMA Buf 传递以及与 KMD 的 IOCTL 交互。

**Chi-CDK**（Camera Hardware Interface - CDK）在 CamX 之上提供可定制层：厂商可通过 **Usecase、Feature、自定义 Node** 覆盖默认行为，并通过 XML 描述拓扑与能力，实现差异化算法与多摄策略，而无需改动 CamX 内核代码主体。

数据流上，应用层经 Gralloc 分配的 Buffer 经 HAL 进入 CamX，CamX 按 Pipeline 将帧从 Sensor 侧一路送到 IFE/BPS/IPE/OFE，再写回输出 Stream；元数据（Metadata）与 3A 状态在 Node 间随 Request 同步传递。控制流方面，**AE/AWB/AF** 统计多由 IFE 或专用统计块产生，经 **CamX Stats Node** 或 **Chi 算法**闭环后，再通过 **cam_sensor** 写回曝光行、增益与对焦位置；因此「出图异常」既可能是像素通路错误，也可能是 **3A 状态机**未收敛或 **Metadata 标签**未随帧更新，排查时要同时看 **图像 dump** 与 **request 轨迹**。

## 三、内核空间：KMD 与同步

内核侧 **KMD** 将硬件抽象为若干子设备，常见包括：

- **cam_sync**：全局同步与 fence 机制，保证多硬件模块、多 Pipeline 间的时序一致，避免撕裂与乱序完成。
- **cam_icp**：与 ICP（如部分 CV/深度学习加速器协同场景）相关的接口与电源管理。
- **cam_isp**：ISP 子系统（IFE/BPS/IPE/OFE）的配置、中断与 Bandwidth 相关交互。
- **cam_sensor**：Sensor 的 I2C/I3C 访问、曝光增益下发、帧率与分辨率切换。
- **cam_cpas**：Camera Platform Abstraction，负责时钟、互连、电源域与 CPAS 表驱动的硬件资源协调。

用户空间通过 V4L2 子设备节点或高通私有 IOCTL 与上述模块通信；Buffer 常通过 **DMA-BUF** 与 ION/系统 heap 共享，实现零拷贝或低拷贝路径。

## 四、硬件数据通路：CSIPHY → CSID → IFE → …

**CSIPHY** 为 MIPI CSI-2 物理层接口，完成电气特性、Lane 数、速率与 Skew 等配置。**CSID**（CSI Decoder）解析 CSI-2 包，做 ECC/CRC 校验，将 Bayer/YUV 等原始数据送入 ISP 前端。

**IFE**（Image Front End）是 ISP 流水线首段，承担解马赛克前级的 Bayer 域处理、统计信息输出等。**BPS**（Bayer Processing Segment）继续在 Bayer 域做降噪、HDR 合成相关等处理。**IPE**（Image Processing Engine）在 RGB/YUV 域完成缩放、降噪、色彩与锐化等，内部常区分 NPS（Noise Processing Segment）与 PPS（Post Processing Segment）。**OFE** 为新一代光学前端相关模块（平台代际不同命名与划分略有差异），与 IFE 协同或演进替代部分功能。

典型离线或预览路径：Sensor → CSIPHY → CSID → IFE →（可选 BPS）→ IPE → 内存输出；部分平台可将部分段旁路或合并以降功耗。多摄场景下，多路 CSIPHY/CSID 可汇聚到不同 IFE 实例或分时共享。**ZSL、快拍、夜景多帧合成** 还会在用户空间引入 **Ring Buffer、Retry 与帧选择策略**，使「单帧硬件路径」之上叠加 **软件队列与时序窗口**；架构分析时务必把这类软件队列与硬件 fence 一并画进时序图，否则很难解释偶现的 **丢帧或快门延迟尖峰**。

## 五、职责小结与调试视角

- **用户空间**：面向应用的标准接口、业务 Usecase、算法挂载点与 XML 拓扑。
- **内核**：硬件生命周期、同步、电源与带宽、Sensor 底层协议。
- **硬件**：像素从 Sensor 进入 SoC 后的固定流水线阶段。

BringUp 时通常自下而上验证：先 CSIPHY/CSID 抓 RAW，再 IFE 出图，再叠 BPS/IPE；用户空间则先确认 HAL Session 与 Pipeline 与内核子设备匹配。问题定位时，I2C/曝光类多查 cam_sensor 与 XML；花屏/断流多查 MIPI、CSIPHY 与 CSID；偏色与噪声多查 ISP 段配置与 Chromatix。

## 六、Buffer、Fence 与零拷贝路径

现代 Android 相机普遍采用 **DMA-BUF** 与 **Gralloc** 组合，使应用、HAL、CamX 与内核驱动共享同一块物理内存。CamX 在 **ProcessRequest** 时把 **buffer_handle** 解析为 **fd** 或 **pointer**，再通过 KMD 绑定到具体硬件读口或写口。若 **stride、slice height、对齐** 与硬件要求不符，会出现绿边、花屏或偶发崩溃。**Fence**（含 **sync_fence**）用于表达「本 buffer 何时可被 CPU/GPU/ISP 安全访问」。Sensor 帧到达、IFE 写完、IPE 回写各自产生完成信号，CamX 将它们链接成 DAG，保证不会出现读后写或写后读的竞态。排查卡预览、卡拍照时，除 CPU 负载外，应抓取 **sync** 相关日志，确认是否存在 **fence 永不 signal** 的硬件挂死或驱动遗漏 complete 路径。

## 七、CPAS、带宽与功耗协同

**cam_cpas** 依据平台 **CPAS** 表与运行时的 **时钟、总线、电源域** 请求，为相机子系统分配 **ICB（interconnect）** 带宽。高分辨率、多摄并发、RAW 录制等场景会迅速吃满内存带宽；若 **vote** 不足，硬件侧表现为 **FIFO overflow、帧丢弃**；若 **vote** 过度则拖累整机续航。集成阶段应在 **稳态预览、连拍、切换镜头、前后摄切换** 等用例下采集 **rpmh/cpas** 日志，与高通参考值对比。低功耗路径上，部分 Usecase 会关闭 BPS/IPE 或降低 IFE 处理深度，需在 Chi 与 XML 中显式声明，避免 HAL  advertised 能力与实际省电策略不一致引发 CTS 或应用兼容问题。

## 八、多摄、虚拟相机与逻辑映射

多摄机型在 HAL 层可能暴露 **Logical Camera** 与多个 **Physical Camera**。CamX/Chi 负责在 **SAT、融合、景深** 等策略下切换主传感器或并行取流。内核侧多路 **CSIPHY** 与 **CSID** 需与 **DT** 中 **port、endpoint** 一一对应；用户空间 **Topology** 需引用正确的 **cameraId** 与 **slaveInfo**。虚拟相机切换瞬间若未处理好 **Request 取消与 buffer 复用**，易出现 **黑帧、闪屏**。建议在架构评审阶段固定 **切换状态机** 与 **timeout** 策略，并在文档中记录各 Physical 设备的能力交集，供应用与算法团队对齐。

## 九、与显示、多媒体的交界

预览 Buffer 最终经 **SurfaceFlinger/Codec** 消费，色彩空间 **dataspace**、**HDR** 类型与 **tonemap** 需在 **HAL Metadata** 中一致声明，否则相册与第三方应用色彩不一致。录像路径若从 **ISE** 或 **Chi** 直接送 **Venus**，需确认 **时间戳、旋转、裁剪** 与 **CamX** 输出对齐。架构上应把「相机输出契约」写成表：含 **format、range、stride、timestamp 源、是否 UBWC**，减少跨团队扯皮。

## 十、安全、SELinux 与版本演进注意点

相机节点涉及 **/dev/video*、/dev/media*、vendor 分区可执行文件与库**，**SELinux** 标签不完整会导致 **Permission denied** 或 **ioctl 失败**，表现为随机 **open camera failed**。发布前需对照参考机 **te** 规则核对 **hal_camera、camx、chi** 相关 domain。**BSP 大版本升级** 时，CamX 默认 Topology、KMD **UAPI**、XML schema 均可能变化；务必执行 **全量回归**，不能只验证主摄预览。建议维护「平台差异表」：记录每代芯片 **IFE 实例数、是否默认启用 OFE、BPS 是否必选、ICP 协同接口** 等，避免从旧平台复制 XML 造成隐性不兼容。

## 十一、小结

高通 Camera 栈从 HAL3 经 CamX/Chi 到 KMD，再到 CSIPHY/CSID/IFE/BPS/IPE/OFE，形成分层清晰、强依赖同步与带宽契约的系统。掌握各层职责、数据流与常见故障归属，是高效 BringUp 与长期维护的基础。建议结合本平台 **SM 编号** 的官方集成指南，将本文作为架构索引，向驱动、算法、系统各角色统一术语与边界；在问题单中优先标注「发生在 Sensor 前级、ISP 段、还是 Buffer 回收阶段」，可显著缩短跨部门联调时间。长期项目还应把 **关键 XML 片段、DTS 节点、CPAS 投票用例** 纳入知识库，形成可复用的集成资产。若需向非相机背景同事讲解，可用一句话概括：**HAL 管合同，CamX 管流水线，KMD 管硬件，CSIPHY 起头 IPE 收尾，中间全是时序与带宽。** 牢记该口诀有助于在紧张攻关时快速分层定界，减少「全盘查日志」的低效路径。阅读完本章后，建议对照本机 **vendor/etc/camera** 与 **内核 media graph** 做一次实地走查，以加深印象。
