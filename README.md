# BSP 驱动开发知识库

<p align="center">
  <img src="https://img.shields.io/badge/领域-13个技术栈-ff6b9d?style=for-the-badge" />
  <img src="https://img.shields.io/badge/文件-372+-d4467a?style=for-the-badge" />
  <img src="https://img.shields.io/badge/代码模板-12个-c084fc?style=for-the-badge" />
  <img src="https://img.shields.io/badge/调试手册-10本-ffa0c4?style=for-the-badge" />
</p>

面向嵌入式 Linux / Android BSP 工程师的全栈技术知识库，覆盖 **Camera、Audio、Display、Video、GPU、Power、Storage、USB、Network** 等驱动开发领域，以及 **Qualcomm 平台**、**Android 系统**、**多媒体框架**和 **BSP 快稳省**系统优化方法论。

## 知识库结构

```
camera Learn/
├── camera/                  # Camera 驱动知识库
├── audio/                   # Audio 驱动知识库
├── display/                 # Display 驱动知识库
├── video/                   # Video 编解码知识库
├── gpu/                     # GPU 图形渲染知识库
├── power/                   # 电源管理知识库
├── storage/                 # 存储 (eMMC/UFS/NVMe) 知识库
├── usb/                     # USB 接口知识库
├── network/                 # 网络通信知识库
├── qualcomm/                # Qualcomm 平台知识库
├── android/                 # Android 系统开发知识库
├── 多媒体/                   # 多媒体框架知识库
└── bsp-快稳省/               # BSP 快稳省系统优化知识库
```

## 每个知识库包含

| 类型 | 说明 | 文件示例 |
|------|------|----------|
| 📊 **可视化知识地图** | 交互式 HTML，粉色主题，支持 Tab 切换与节点弹窗 | `*-knowledge-map.html` |
| 📖 **技术文档** | 架构总览、核心概念、驱动开发、BringUp 流程 | `01-*/01-*.md` |
| 💻 **代码模板** | 可直接参考的驱动骨架代码 | `*_template.c / .cpp` |
| 🔧 **调试手册** | 疑难杂症排查，现象→日志→排查→解决 | `*疑难杂症手册.md` |
| ⚡ **快稳省要点** | 各领域的性能/稳定性/功耗优化摘要 | 知识地图「快稳省」tab |

## 知识地图预览

每个知识地图均为独立 HTML 文件，可直接在浏览器中打开，支持：

- **Tab 分区浏览** — 系统架构 / 核心概念 / Pipeline / BringUp / 实战工具箱 / 快稳省
- **节点点击弹窗** — 每个技术节点点击后展示详细说明（50-100+ 字）
- **统一粉色主题** — 暗色背景 + 粉色渐变 + 动画效果
- **响应式布局** — 适配桌面与移动端

## 13 个技术领域速览

### 驱动开发（9 个）

| 领域 | 核心技术栈 | 关键工具 |
|------|-----------|---------|
| **Camera** | MIPI CSI-2 · V4L2 · ISP · 3A | v4l2-ctl · media-ctl · yavta |
| **Audio** | ALSA · ASoC · DAPM · Codec | tinymix · aplay · amixer |
| **Display** | DRM/KMS · MIPI DSI · Panel | modetest · drm_info · weston |
| **Video** | V4L2 M2M · VPU · DMA-BUF | ffmpeg · gst-launch · v4l2-ctl |
| **GPU** | DRM GPU · GEM · Render Pipeline | kmscube · glmark2 · apitrace |
| **Power** | Runtime PM · CPUFreq · Thermal | powertop · turbostat |
| **Storage** | eMMC · UFS · NVMe · Block Layer | fio · blktrace · lsblk |
| **USB** | xHCI · Gadget · Type-C PD | lsusb · usbmon · Wireshark |
| **Network** | Ethernet · WiFi · BT · NAPI | ethtool · tcpdump · iperf3 |

### 平台与系统（3 个）

| 领域 | 核心技术栈 |
|------|-----------|
| **Qualcomm** | Snapdragon SoC · CamX · QMI · RPMh · SSR · Boot (PBL/XBL/ABL) |
| **Android** | Framework · Binder · SurfaceFlinger · SELinux · OTA · HAL (AIDL) |
| **多媒体** | GStreamer · FFmpeg · PipeWire · libcamera · Android MediaCodec |

### 系统优化（1 个）

| 方向 | 内容 |
|------|------|
| **快** | 启动优化（bootchart/initcall）· CPU/GPU/DDR 性能调优 · IO 调度 |
| **稳** | 稳定性测试方法论 · 内核加固（KASAN/lockdep）· Panic 分析 · 异常恢复 |
| **省** | 功耗分析（powertop/Battery Historian）· Suspend 优化 · 场景化省电 · 外设功耗管理 |

## 代码模板清单

| 模板 | 路径 | 说明 |
|------|------|------|
| Sensor 驱动 | `camera/03-*/05-sensor_template.c` | V4L2 I2C Camera Sensor |
| Codec 驱动 | `audio/03-*/05-codec_template.c` | ASoC Codec (I2C + DAPM) |
| Panel 驱动 | `display/03-*/05-panel_template.c` | DRM MIPI DSI Panel |
| VPU 解码器 | `video/03-*/04-vpu_decoder_template.c` | V4L2 M2M Video Decoder |
| GPU 驱动 | `gpu/03-*/04-gpu_driver_template.c` | DRM GPU Driver |
| 电源管理 | `power/05-*/04-power_driver_template.c` | Runtime PM + Thermal |
| UFS 驱动 | `storage/03-*/04-ufs_driver_template.c` | UFS Host Controller |
| 网络驱动 | `network/net_driver_template.c` | Ethernet MAC + NAPI + PHY |
| USB Gadget | `usb/usb_gadget_template.c` | USB Function (ConfigFS) |
| GStreamer 插件 | `多媒体/gst_plugin_template.c` | GstVideoFilter Plugin |
| 高通平台 | `qualcomm/qcom_platform_template.c` | IOMMU/QMI/Interconnect |
| Android HAL | `android/android_hal_template.cpp` | AIDL HAL Service |

## 快速使用

```bash
# 克隆仓库
git clone https://github.com/Toan-yuan/BSP-Learn.git

# 在浏览器中打开任意知识地图
# Windows
start camera/camera-knowledge-map.html

# macOS
open camera/camera-knowledge-map.html

# Linux
xdg-open camera/camera-knowledge-map.html
```

或者启动本地 HTTP 服务器浏览所有知识地图：

```bash
cd BSP-Learn
python -m http.server 8800
# 然后打开 http://localhost:8800/
```

## 适用人群

- 嵌入式 Linux 驱动开发工程师
- Android BSP 工程师
- SoC 平台支持工程师（高通/MTK/RK）
- 多媒体系统开发工程师
- 对 Linux 内核子系统感兴趣的学习者

## License

本知识库仅供学习与技术参考。
