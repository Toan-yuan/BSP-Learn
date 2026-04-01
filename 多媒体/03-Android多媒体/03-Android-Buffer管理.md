# Android Buffer 管理

## 1. GraphicBuffer 与 AHardwareBuffer

**GraphicBuffer** 是 Android 图形栈中的 **像素容器**，描述 **尺寸、格式、usage（GPU/CPU/视频编码）** 等。Native 层通过 **ANativeWindow** 与 **BufferQueue**  dequeue/acquire 缓冲。

**AHardwareBuffer** 是 **NDK 级跨 API 抽象**，可在 **Vulkan、Camera、Codec** 间共享，底层仍对应 **Gralloc 分配物**。

应用看到的 **BufferHandle** 多为 **跨进程可序列化** 的句柄，Binder 传递时 **dup** 出本地 fd。

**格式与 stride**：同一分辨率下 **不同 usage** 可能导致 **不同对齐与 tile 布局**；跨进程传递后 **consumer** 必须按 **handle 元数据** 解释，否则 **花屏**。

## 2. Gralloc 分配器

**Gralloc HAL**（及 mapper 服务）负责向 **ION/dma-heap** 或厂商私有堆 **申请物理内存**，并返回 **handle + stride + modifier（若支持）**。不同 **usage 组合** 影响 **是否可硬件视频编码、是否可线性 CPU 映射**。

**Smalloc/legacy ion** 逐步向 **dma-heap** 迁移，接口更统一、安全策略更清晰。

## 3. BufferQueue 生产者-消费者模型

**BufferQueue** 连接 **生产者**（如 Camera、OpenGL、MediaCodec）与 **消费者**（如 SurfaceFlinger、TextureView）。状态包括 **DEQUEUED、QUEUED、ACQUIRED、FREE**。

**异步模式** 下通过 **fence** 表示 GPU/硬件完成时间，避免 CPU 盲读未完成写入的像素。

**丢帧策略**：当生产过快而消费不及，队列可 **drop oldest** 等，影响 **流畅度与延迟**。

## 4. ION 与 dma-heap

历史上 **ION** 是 Android 通用 **dma-buf 分配器**，按 **heap type** 区分系统/CMA/厂商池。**dma-heap** 为内核新框架，用户态通过 **`/dev/dma_heap/*`** 打开堆设备申请 fd，再 **mmap** 或 **交给驱动 import**。

二者目标均为 **物理可共享内存**，供 Camera、GPU、Codec、Display **零拷贝** 协作。

## 5. 与内核 DMA-BUF 的映射

Gralloc 分配的 buffer 内核侧对应 **struct dma_buf**；各驱动通过 **dma_buf_attach / map_attachment** 建立 **IOMMU 映射**。与纯 Linux 相同，需注意 **Cache 一致性** 与 **设备对齐要求**。

**Exporter** 通常是 Gralloc 或内核；**Importer** 为 V4L2、GPU、显示等。

## 6. SurfaceFlinger 合成流程简述

应用 ** dequeue** 到 **GraphicBuffer**，渲染后 **queueBuffer**；SurfaceFlinger 在 **VSYNC** 边界 **latch** 最新 buffer，计算 **可见区域**，调用 **HWC** 提交 **Layer**。HWC 可能 **部分硬件合成**，剩余由 **GLES** 合成到 **FB target**。

**释放 fence** 确保在 **显示控制器读完** 后再回收 buffer 给应用复用。

## 7. 与 Camera、Codec 的衔接

**Camera HAL** 向 **输出流** 填充 **GraphicBuffer**；**MediaCodec** 可使用 **Surface** 输入或 **ByteBuffer**。若 **编码器与 Camera** 约定 **同一 handle/layout**，可避免 **CPU 拷贝**；否则 **ImageReader** 路径常引入 **额外一次内存访问**。

## 8. 调试与版本演进

**`dumpsys SurfaceFlinger`**、**`lshal`** 辅助定位 **合成与 HAL 服务**。**Gralloc 4/5** 与 **mapper** 分离后，**元数据查询 API** 变化；OTA 需 **Camera + Display + Codec** 三向回归。**`/proc/pid/fd`** 观察 **dmabuf 泄漏**。

## 9. 压缩格式与 Vulkan

**AFBC 类压缩** 需 **GPU、HWC、编码器** 能力对齐；否则 **GLES 回退** 可能 **更费电**。**VK_ANDROID_external_memory** 与 **AHardwareBuffer** 互操作实现 **Camera → Vulkan → 显示** 时，核对 **format feature** 与 **tiling**。

## 附录：Stride 与对齐计算

**YUV420 NV12**：每行 **Y 平面** 占 **stride_y** 字节；**UV 交错** 行占 **stride_uv**，常为 **stride_y/2** 或 **对齐后值**。若 **应用按 width 直接索引** 而忽略 **stride**，会出现 **斜向条纹**。建议在 **调试构建** 中 **断言 stride >= width** 并 **打印二者**。

## 练习

在 **userdebug** 设备上用 **dumpsys SurfaceFlinger --visible-layers** 观察 **Layer buffer 格式**，对照 **Gralloc 元数据** 解释 **为何某 Layer 无法走 HWC Overlay**。

---

**小结**：Android Buffer 管理本质是 **Gralloc + dma-buf + BufferQueue + fence** 的工程化封装，贯穿 **Camera、Codec、合成** 全链路。理解 **压缩格式与 Vulkan 扩展** 的约束后，把 **GraphicBuffer** 视为 **带 usage 与跨进程语义的 dmabuf 包装**，即可与 Linux 通用多媒体对照；版本升级务必做 **三向回归**。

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
