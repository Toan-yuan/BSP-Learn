# 图像 Pipeline 架构

## 1. Pipeline 概述

Camera Pipeline 描述了从 Sensor 采集到最终图像输出的完整数据流路径。

```
┌──────────────────────────────────────────────────────────┐
│                   Camera Pipeline                         │
│                                                           │
│  Sensor → CSI RX → ISP Input → ISP Process → DMA → 内存  │
│                                                           │
│  可能有多个分支（Scaler/Crop）用于不同用途：              │
│  - Preview (预览)                                        │
│  - Video (录像)                                          │
│  - Still Capture (拍照)                                  │
│  - 3A Stats (统计信息)                                   │
└──────────────────────────────────────────────────────────┘
```

## 2. 典型 Pipeline 拓扑

### 2.1 简单 Pipeline（如 Rockchip RKISP）

```
                         ┌──── Main Path ──► /dev/video0 (Full Res)
                         │
Sensor → CSI → ISP ──────┤
                         │
                         └──── Self Path ──► /dev/video1 (Preview)
                         
                         └──── Stats ──► /dev/video2 (3A Stats)
                         
                         └──── Params ──► /dev/video3 (3A Params Input)
```

### 2.2 中等复杂 Pipeline（如 TI CAL/VPE）

```
            ┌─── CSI Port 0 ──► Sensor 0
CAL(CSI) ───┤
            └─── CSI Port 1 ──► Sensor 1
                 │
                 ▼
            ┌──────────────────────────┐
            │         VPE              │
            │  ┌──────┐  ┌──────────┐ │
            │  │Scaler│  │Color     │ │
            │  │      │  │Convert   │ │
            │  └──────┘  └──────────┘ │
            └──────────────────────────┘
                    │
                    ▼
              /dev/videoX
```

### 2.3 复杂 Pipeline（如 Qualcomm ISP）

```
                     ┌──► IFE 0 ──┐
                     │             │     ┌──► Video
Sensor 0 → CSID 0 ──┤             ├──► BPS → IPE ──┤
                     └──► IFE 1 ──┘                  └──► Still
                                                     
Sensor 1 → CSID 1 ──── IFE 2 ──── BPS → IPE ──► Preview

IFE: Image Front End (实时处理)
BPS: Bayer Processing Segment
IPE: Image Processing Engine
```

## 3. Buffer 管理

### 3.1 Buffer 流转

```
       用户空间                     内核空间                    硬件

  ┌──────────────┐         ┌──────────────────┐        ┌──────────┐
  │              │  QBUF   │                  │ DMA地址 │          │
  │  应用程序    │────────►│  vb2 待处理队列   │───────►│  DMA     │
  │              │         │  (Queued)         │        │  Engine  │
  │              │         │                  │        │          │
  │              │  DQBUF  │  vb2 完成队列     │◄───────│  填充    │
  │  处理数据    │◄────────│  (Done)           │ 中断   │  Buffer  │
  │              │         │                  │        │          │
  └──────────────┘         └──────────────────┘        └──────────┘
  
  用户: QBUF → poll等待 → DQBUF → 处理 → QBUF（循环）
```

### 3.2 Multi-Plane Buffer

对于 NV12 等 Semi-Planar 格式，一帧数据由多个 plane 组成：

```
NV12 格式 (2 Planes):

Plane 0 (Y):                    Plane 1 (UV):
┌─────────────────────┐         ┌─────────────────────┐
│ Y Y Y Y Y Y Y Y     │         │ U V U V U V U V     │
│ Y Y Y Y Y Y Y Y     │         │ U V U V U V U V     │
│ Y Y Y Y Y Y Y Y     │         │                     │
│ Y Y Y Y Y Y Y Y     │         │  (高度 = Y 的 1/2)   │
└─────────────────────┘         └─────────────────────┘
Width × Height                  Width × Height/2
```

### 3.3 DMA-BUF 共享

DMA-BUF 允许不同硬件设备共享同一块物理内存，避免数据拷贝：

```
┌──────────┐    DMA-BUF fd    ┌──────────┐    DMA-BUF fd    ┌──────────┐
│ Camera   │ ───────────────► │  GPU     │ ───────────────► │ Display  │
│ ISP DMA  │   导出 buffer   │ 编解码   │   共享 buffer   │ DMA      │
│          │   VIDIOC_EXPBUF  │          │                  │          │
└──────────┘                  └──────────┘                  └──────────┘
     │                              │                            │
     └──────────────────────────────┴────────────────────────────┘
                    同一块物理内存，零拷贝
```

## 4. 数据格式转换

### 4.1 RAW 到 YUV 的转换路径

```
RAW Bayer (10bit)
     │
     ▼ Demosaic
RGB (每通道 10~12bit)
     │
     ▼ White Balance + CCM + Gamma
RGB (每通道 8bit)
     │
     ▼ CSC (Color Space Conversion)
YUV
     │
     ├──► YUV422 (YUYV / UYVY)
     │    [Y0 U0 Y1 V0] [Y2 U1 Y3 V1] ...
     │    每 2 个像素共享 1 组 UV
     │
     ├──► NV12 (YUV420 Semi-Planar)
     │    Y Plane + UV 交错 Plane
     │    每 4 个像素共享 1 组 UV
     │
     └──► NV21 (YUV420 Semi-Planar, VU 顺序)
          Y Plane + VU 交错 Plane
```

### 4.2 CSC（色彩空间转换）矩阵

```
RGB → YUV (BT.601):
┌───┐   ┌                        ┐   ┌───┐
│ Y │   │  0.299   0.587   0.114 │   │ R │
│ U │ = │ -0.169  -0.331   0.500 │ × │ G │
│ V │   │  0.500  -0.419  -0.081 │   │ B │
└───┘   └                        ┘   └───┘

RGB → YUV (BT.709, HD):
┌───┐   ┌                        ┐   ┌───┐
│ Y │   │  0.2126  0.7152  0.0722│   │ R │
│ U │ = │ -0.1146 -0.3854  0.5000│ × │ G │
│ V │   │  0.5000 -0.4542 -0.0458│   │ B │
└───┘   └                        ┘   └───┘
```

## 5. 帧同步与时序

### 5.1 V-Sync 模型

```
       ┌── SOF (Start of Frame)
       │
       ▼
  ──┐  ┌──────────────────────────────────────┐  ┌──
    │  │           Active Frame               │  │
    │  │                                      │  │
    │  │   Line 0 ─────────────────────       │  │
    │  │   Line 1 ─────────────────────       │  │
    │  │   ...                                │  │
    │  │   Line N ─────────────────────       │  │
    │  │                                      │  │
    │  └──────────────────────────────────────┘  │
    │                                            │
    │◄──── VBLANK ───►│◄──── Active ──────────►│ │
    │                  │                         │
    └──────────────────┘                         │
              ↑
         EOF (End of Frame)
              
  Frame N-1            Frame N               Frame N+1
```

### 5.2 Buffer 切换时机

```
理想情况：在 VBLANK 期间切换 DMA 目标 buffer

Frame N 的 active 期间：
  DMA 写入 Buffer A
         │
  Frame N 结束 → EOF 中断
         │
  VBLANK 期间：
  1. 将 Buffer A 标记为 DONE
  2. 从 queued 列表取下一个 Buffer B
  3. 配置 DMA 目标地址为 Buffer B
         │
  Frame N+1 开始 → SOF
  DMA 写入 Buffer B
```

## 6. Pipeline 配置工具

### 6.1 media-ctl 配置示例

```bash
# 查看拓扑
media-ctl -d /dev/media0 -p

# 配置 Sensor → CSI → ISP → Video 的完整 Pipeline

# 1. 设置 Sensor 输出格式
media-ctl -d /dev/media0 --set-v4l2 \
  "'imx219 4-0010':0 [fmt:SRGGB10_1X10/1920x1080 field:none]"

# 2. 设置 CSI Receiver
media-ctl -d /dev/media0 --set-v4l2 \
  "'csi2_host':0 [fmt:SRGGB10_1X10/1920x1080 field:none]"

# 3. 设置 ISP 输入
media-ctl -d /dev/media0 --set-v4l2 \
  "'isp_core':0 [fmt:SRGGB10_1X10/1920x1080 field:none]"

# 4. 设置 ISP 输出
media-ctl -d /dev/media0 --set-v4l2 \
  "'isp_core':2 [fmt:YUYV8_2X8/1920x1080 field:none]"

# 5. 设置 Video 输出
v4l2-ctl -d /dev/video0 --set-fmt-video \
  width=1920,height=1080,pixelformat=NV12
```

### 6.2 GStreamer Pipeline 示例

```bash
# 预览
gst-launch-1.0 v4l2src device=/dev/video0 ! \
  video/x-raw,width=1920,height=1080,format=NV12 ! \
  videoconvert ! autovideosink

# 录制
gst-launch-1.0 v4l2src device=/dev/video0 ! \
  video/x-raw,width=1920,height=1080,format=NV12 ! \
  videoconvert ! x264enc ! mp4mux ! \
  filesink location=output.mp4

# 拍照
gst-launch-1.0 v4l2src device=/dev/video0 num-buffers=1 ! \
  video/x-raw,width=4000,height=3000,format=NV12 ! \
  jpegenc ! filesink location=photo.jpg
```

## 7. Pipeline 性能考量

| 瓶颈 | 表现 | 优化方向 |
|------|------|---------|
| MIPI 带宽 | 最大帧率受限 | 增加 Lane 数、提高 Lane 速率 |
| ISP 处理能力 | 高分辨率帧率下降 | ISP 频率、Pipeline 并行 |
| DDR 带宽 | 多路 Camera 帧率受限 | 压缩格式、减少读写次数 |
| DMA 效率 | 帧延迟增大 | 使用连续物理内存、对齐 |
| CPU 3A 计算 | 3A 收敛慢 | 优化算法、使用 DSP 加速 |
