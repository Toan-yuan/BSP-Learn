# GPU / 图形渲染驱动知识库

> 面向 **嵌入式与 SoC** 场景的 Linux **DRM**、**Mesa**、**GEM/TTM** 与 **GPU BringUp** 系统性学习资料，覆盖从硬件微架构到用户态图形栈的完整链路。

## 知识库简介

本知识库与 Camera 等子库并列，聚焦 **GPU 硬件**、**图形渲染管线**、**内核 DRM 驱动框架**、**命令提交与调度**、**着色器编译链路**、**GPGPU/计算** 以及 **新平台点亮与调试**。内容强调可落地的 **寄存器/设备树/固件/同步** 要点，适合 BSP 与图形驱动工程师日常查阅与进阶。

推荐阅读顺序：先 **01-基础知识** 建立管线与硬件概念，再 **02-驱动框架** 理解 DRM 与内存子系统，随后 **03-GPU驱动开发** 对照模板代码，**05-BringUp流程** 与 **06-调试与性能** 用于项目实战，**07-平台参考** 按芯片查阅差异。

交互式总览可打开同目录 **`gpu-knowledge-map.html`**（粉色主题知识图谱，含管线、驱动栈、内存与 BringUp 四 Tab）。

## 完整目录结构

```
gpu/
├── README.md
├── gpu-knowledge-map.html
├── 01-基础知识/
│   ├── 01-GPU硬件架构.md
│   ├── 02-图形渲染管线.md
│   └── 03-显示接口与标准.md
├── 02-驱动框架/
│   ├── 01-DRM-GPU驱动框架.md
│   ├── 02-Mesa与用户态驱动.md
│   └── 03-内存管理-GEM-TTM.md
├── 03-GPU驱动开发/
│   ├── 01-GPU驱动结构.md
│   ├── 02-命令提交与调度.md
│   ├── 03-着色器编译.md
│   └── 04-gpu_driver_template.c
├── 04-GPGPU与计算/
│   ├── 01-OpenCL-Vulkan-Compute.md
│   ├── 02-GPU计算管线.md
│   └── 03-AI加速与NPU.md
├── 05-BringUp流程/
│   ├── 01-BringUp准备工作.md
│   ├── 02-DTS与时钟配置.md
│   ├── 03-驱动适配与调试.md
│   └── 04-BringUp-Checklist.md
├── 06-调试与性能/
│   ├── 01-GPU调试工具.md
│   ├── 02-性能分析与优化.md
│   └── 03-常见问题与解决.md
└── 07-平台参考/
    ├── 01-Qualcomm-Adreno.md
    ├── 02-ARM-Mali.md
    └── 03-其他GPU平台.md
```

## 学习路径建议

### 入门（约 1～2 周）

1. **01-GPU硬件架构**、**02-图形渲染管线**：建立 **SIMT**、**TBDR/IMR**、**ROP**、**命令缓冲** 等概念。  
2. **03-显示接口与标准**：理解 **KMS**、**eDP/DSI/HDMI** 与 **Framebuffer** 在系统中的位置。  
3. 打开 **gpu-knowledge-map.html** 对照 **图形渲染管线** Tab 建立心智模型。

### 进阶（约 2～4 周）

4. **02-驱动框架** 三篇：掌握 **drm_device**、**GEM**、**dma-buf**、**Mesa** 与 **libdrm** 分工。  
5. **03-GPU驱动开发**：阅读 **01-结构**、**02-命令提交**、**03-着色器编译**，并对照 **04-gpu_driver_template.c** 逐段标注。  
6. **06-调试与性能** 前两篇：熟悉 **debugfs**、**trace**、**perfetto/renderdoc** 等工具选型。

### 实战（项目驱动、持续迭代）

7. **05-BringUp流程** 全文 + **04-BringUp-Checklist**：按步骤完成 **DTS/时钟/固件/基础渲染/压测**。  
8. **07-平台参考** 中 **Adreno/Mali** 与 **其他平台**：针对当前 SoC 查差异寄存器、固件与 Mesa 后端名称。  
9. **04-GPGPU与计算**：在需要 **OpenCL/Vulkan Compute/NN** 时扩展知识边界。

## 关键概念速查表

| 术语 | 一句话解释 | 本库延伸阅读 |
|------|------------|--------------|
| **DRM** | 内核图形与显示子系统，统一 GPU/KMS 接口 | 02-驱动框架/01 |
| **KMS** | Kernel Mode Setting，CRTC/Encoder/Connector/Plane 管理 | 01-基础知识/03 |
| **GEM** | 图形内存对象与 handle、mmap、prime 的基础抽象 | 02-驱动框架/03 |
| **TTM** | 侧重离散 GPU 的显存迁移与 GTT/VRAM 管理 | 02-驱动框架/03 |
| **dma-buf** | 跨驱动零拷贝 fd，配 **dma_fence** 做同步 | 02-驱动框架/03 |
| **Command Buffer** | GPU 可解析的命令序列（draw/dispatch/state） | 03-GPU驱动开发/02 |
| **TBDR** | Tile-Based Deferred Rendering，移动端常见架构 | 01-基础知识/01 |
| **Scheduler (drm_sched)** | 内核侧实体提交队列与依赖、抢占与恢复 | 03-GPU驱动开发/02 |
| **syncobj / timeline** | 用户态与内核侧 GPU 同步原语 | 03-GPU驱动开发/02 |
| **Mesa** | 开源 OpenGL/Vulkan 等用户态实现 | 02-驱动框架/02 |
| **UAPI / IOCTL** | 用户态与 GPU 驱动交互的 ioctl 集合 | 03-GPU驱动开发/01 |
| **GPGPU** | 通用计算着色器路径（OpenCL/Vulkan Compute） | 04-GPGPU与计算 |
| **NPU** | 神经网络加速器，与 GPU 在软件栈上常并存 | 04-GPGPU与计算/03 |

## 适用读者与前置知识

- **嵌入式 Linux / BSP / GPU 驱动** 工程师  
- **Android 图形栈** 相关开发与系统集成人员  

**建议前置：** C 语言、Linux 设备模型与中断、基础 Device Tree、简单 OpenGL/Vulkan 概念。

---

*本知识库文档为技术笔记性质，具体 API 以当前内核与 Mesa 版本为准。*
