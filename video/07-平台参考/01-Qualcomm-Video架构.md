# Qualcomm Video 架构（Venus / Iris）

## 1. 概述

Qualcomm 移动平台长期集成 **视频处理器**，对外常统称 **Venus**；新一代文档与营销材料中可能出现 **Iris** 等命名，指代 **迭代 IP** 与 **软件栈**。Android 上应用多通过 **Codec2** 或历史 **OMX** 访问，内核层常结合 **V4L2**、**dma-buf** 与 **厂商私有接口**。

## 2. 软件栈层次

典型路径：  
**App → MediaCodec/Codec2 → vendor.codec → kernel driver / firmware → VPU**

BSP 中常见 **闭源二进制** 与 **签名固件**；主线 Linux 与 Android GSI 行为可能不同，BringUp 以 **芯片发布说明** 为准。

## 3. Venus 功能特性（概括）

- **多标准**：H.264/H.265/VP9 等依代际扩展  
- **低功耗路径**：与 **display/GPU** 通过 **gralloc/dmabuf** 协作  
- **安全**：DRM 内容可走 **TrustZone** 相关路径（因产品而异）

## 4. 内核与设备节点

不同版本可能注册 **V4L2 M2M**、**platform misc** 或 **仅 IOCTL 字符设备**。排查时：

```bash
ls -l /dev/video* /dev/v4l-subdev* 2>/dev/null
dmesg | grep -i venus
```

## 5. 调试注意

- **固件版本** 与 **HAL** 强绑定；升级需整套。  
- **SELinux** 拒绝访问设备节点时表现为 **Codec init failed**。  
- **Ion/ dma-heap** 堆选择影响 **零拷贝** 是否成功。

## 6. 与通用 V4L2 知识的关系

Qualcomm 栈常 **封装** 标准 V4L2 语义；理解本文库 **M2M、Stateless/Stateful、dma-buf** 后，阅读 vendor 文档时可将概念 **映射** 到具体类名与 ioctl。

## 7. 小结

Venus/Iris 是 **高度产品化** 的方案：**规格以发布文档为准**，调试需 **HAL + 内核 + 固件** 三位一体；通用嵌入式 BringUp 文档中的 **DTS/CMA** 思路仍适用，但 **DT 细节** 多在 **整机厂 BSP** 内。

## 8. 与 Snapdragon 显示管线

**SDM/Composer** 将 **Surface** 与 **HWC** 层绑定；视频 **overlay plane** 可走 **低功耗路径**。若 **TextureView** 强制 **GPU 合成**，**功耗** 高于 **SurfaceView + overlay**。

## 9. 低延迟场景

**游戏串流、云手机** 常要求 **≤1 帧额外延迟**；需 **关闭 B 帧**、**减小 decoder buffer**、**Surface 直连**。Qualcomm 栈参数多在 **HAL XML** 与 **厂商 prop**。

## 10. 自测题

- Codec2 组件名与内核 `/dev/video*` 是否总是一一对应？  
- 为何抓取 **bugreport** 时常需同时取 **media.metrics**？

---

公开细节随代际变化较大；生产问题建议优先使用 **厂商工单与发布说明**，本文仅提供 **架构级定位**。
