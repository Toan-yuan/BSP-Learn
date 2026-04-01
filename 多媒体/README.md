# 多媒体（综合）知识库

本知识库将 **Camera、Audio、Display、Video** 四个子系统放在同一幅「整体多媒体架构」中串联讲解，适合嵌入式 Linux、Android 多媒体开发与系统级排障。

---

## 目录树

```
多媒体/
├── README.md                          # 本文件：导航与学习路径
├── 01-架构总览/
│   ├── 01-嵌入式多媒体系统架构.md
│   ├── 02-Linux多媒体子系统总览.md
│   └── 03-多媒体数据流分析.md
├── 02-多媒体框架/
│   ├── 01-GStreamer框架详解.md
│   ├── 02-FFmpeg框架详解.md
│   ├── 03-PipeWire与PulseAudio.md
│   └── 04-libcamera框架.md
├── 03-Android多媒体/
│   ├── 01-Android多媒体架构总览.md
│   ├── 02-Android-HAL层详解.md
│   └── 03-Android-Buffer管理.md
├── 04-性能优化/
│   ├── 01-DMA与内存管理.md
│   ├── 02-零拷贝与Buffer共享.md
│   └── 03-延迟优化与实时性.md
├── 05-调试与问题排查/
│   ├── 01-多媒体调试工具集.md
│   ├── 02-常见多媒体系统问题.md
│   └── 03-实战问题案例集.md
├── 06-平台参考/
│   ├── 01-Qualcomm多媒体总览.md
│   ├── 02-MTK多媒体总览.md
│   └── 03-Rockchip多媒体总览.md
└── 07-参考资料/
    └── 参考链接与文档.md
```

---

## 推荐学习路径

### 路径 A：从硬件到内核（偏 BSP / 驱动）

1. `01-架构总览/01-嵌入式多媒体系统架构.md` — SoC 子系统与总线、DMA、IOMMU  
2. `01-架构总览/02-Linux多媒体子系统总览.md` — V4L2、DRM、ALSA、Media Controller  
3. `04-性能优化/01-DMA与内存管理.md` — CMA、dma-heap、Cache 与带宽  
4. `04-性能优化/02-零拷贝与Buffer共享.md` — DMA-BUF 跨设备共享  
5. `05-调试与问题排查/01-多媒体调试工具集.md` — perf、ftrace、dmabuf 等  

### 路径 B：从用户态框架到场景（偏应用 / 多媒体中间件）

1. `01-架构总览/03-多媒体数据流分析.md` — 预览、录像、播放、通话等端到端路径  
2. `02-多媒体框架/01-GStreamer框架详解.md` 与 `02-FFmpeg框架详解.md`  
3. `02-多媒体框架/03-PipeWire与PulseAudio.md` — 音频路由与低延迟  
4. `02-多媒体框架/04-libcamera框架.md` — 现代 Camera 用户态栈  
5. `04-性能优化/03-延迟优化与实时性.md`  

### 路径 C：Android 专项

1. `03-Android多媒体/01-Android多媒体架构总览.md`  
2. `03-Android多媒体/02-Android-HAL层详解.md`  
3. `03-Android多媒体/03-Android-Buffer管理.md`  
4. 对照 `04-性能优化` 与 `01-架构总览/03-多媒体数据流分析.md`  

### 路径 D：芯片平台速查

- 高通：`06-平台参考/01-Qualcomm多媒体总览.md`  
- 联发科：`06-平台参考/02-MTK多媒体总览.md`  
- 瑞芯微：`06-平台参考/03-Rockchip多媒体总览.md`  

---

## 关键概念速查表

| 概念 | 所属子系统 | 一句话说明 |
|------|------------|------------|
| V4L2 | Camera / Video | 内核视频采集、编码器（M2M）、元数据与缓冲队列的标准接口 |
| Media Controller | Camera / Video | 用拓扑图描述传感器、ISP、Scaler、编码器等实体及其链接关系 |
| DRM/KMS | Display | 内核侧显示模式、Plane、Connector 与用户态 mmap/flip |
| ALSA | Audio | 声卡与 PCM/控制接口；现代桌面常经 PipeWire/Pulse 再连应用 |
| DMA-BUF | 跨子系统 | 内核共享 dmabuf fd，实现 Camera→GPU→Display 等零拷贝路径 |
| IOMMU/SMMU | 内存与 IO | 为设备提供 IOVA 映射与隔离，多媒体 DMA 高度依赖 |
| GStreamer | 框架 | 插件化 Pipeline：Element/Pad/Bus，常与 V4L2、KMSSINK 结合 |
| FFmpeg | 框架 | libav* 库与命令行；`-c:v h264_v4l2m2m` 等对接内核 M2M |
| PipeWire | Audio(+Video) | 统一会话与低延迟图；可替代 PulseAudio 并兼容 JACK |
| libcamera | Camera | 用户态 Camera 框架：Request/Buffer、IPA，与 V4L2 协同 |
| BufferQueue / Gralloc | Android 图形 | Surface 生产消费队列与图形内存分配，底层常接 dma-buf |
| MediaCodec / Camera2 | Android 多媒体 | 应用侧编解码与 Camera3 流配置，经 Framework 到 HAL |

---

## 使用说明

- 各章节文档为 **简体中文**，篇幅约 **2000～3000 字**，可单篇阅读或按路径串联。  
- 深度实现与寄存器级细节请以 **内核源码、芯片 TRM、厂商 BSP** 为准；本库侧重 **架构串联与排障思路**。  
- 扩展阅读见 `07-参考资料/参考链接与文档.md`。
