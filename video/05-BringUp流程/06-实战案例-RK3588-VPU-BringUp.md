# 实战案例：RK3588 VPU BringUp

## 1. 平台概览

RK3588 集成 **视频解码（rkvdec 系列）** 与 **视频编码（rkvenc）**，主线内核常见驱动位于 **`drivers/media/platform/rockchip/`**（具体文件名随内核版本演进）。另有 **Hantro** 兼容路径用于部分格式，以 **实际 `CONFIG`** 为准。

## 2. 设备树关注点

- **解码器、编码器** 常为 **独立 compatible** 与 **reg** 块。  
- **时钟**：VPU 高频与总线时钟；RK 平台注意 **CRU** 节点名。  
- **power-domains**：`PD_RKVDEC`、`PD_RKVENC` 等（名称以 BSP 为准）。  
- **IOMMU**：`rkvdec_mmu`、`rkvenc_mmu`；缺配会导致 **一解码就 fault**。  
- **reserved-memory**：厂商 SDK 常给 **专用区域**；与 **CMA** 配合策略查阅 Rockchip 发布说明。

示例片段（**演示用，勿直接拷贝生产**）：

```dts
rkvdec: rkvdec@fdb50000 {
    compatible = "rockchip,rkvdec";
    reg = <0x0 0xfdb50000 0x0 0x400>;
    interrupts = <GIC_SPI 96 IRQ_TYPE_LEVEL_HIGH>;
    clocks = <&cru ACLK_RKVDEC>, <&cru HCLK_RKVDEC>;
    clock-names = "aclk", "hclk";
    iommus = <&rkvdec_mmu>;
    power-domains = <&power RK3588_PD_RKVDEC>;
};
```

## 3. 内核配置

启用 Rockchip VPU 相关选项（名称随版本调整）：

```kconfig
CONFIG_VIDEO_ROCKCHIP_VDEC=y
CONFIG_VIDEO_ROCKCHIP_VENC=y
CONFIG_VIDEO_HANTRO=y   # 若使用 Hantro 路径
```

确保 **V4L2 M2M** 与 **Request API**（Stateless）打开。

## 4. 用户态验证

枚举设备：

```bash
v4l2-ctl --list-devices
```

针对解码节点（编号因板而异）：

```bash
v4l2-ctl -d /dev/video0 --list-formats-ext
```

ffmpeg：

```bash
ffmpeg -hwaccel v4l2m2m -i BigBuckBunny_1080p.mp4 -f null -
```

编码：

```bash
ffmpeg -f v4l2 -input_format nv12 -video_size 1920x1080 -i /dev/videoX \
  -c:v h264_v4l2m2m -b:v 8M -frames:v 600 out.mp4
```

## 5. 常见问题

| 现象 | 方向 |
|------|------|
| probe 失败 | 查 clock/power-domain 是否进内核 DT |
| 解码立即 IOMMU fault | IOMMU 节点、reserved-memory 大小 |
| 有图但卡顿 | buffer 数量、DDR 带宽、thermal 降频 |
| ffmpeg 不认设备 | 内核是否编译对应驱动、权限 cgroup |

## 6. GStreamer 管线

```bash
gst-launch-1.0 filesrc location=test.mp4 ! qtdemux ! h264parse ! v4l2h264dec ! kmssink
```

**kmssink** 需 DRM 配置正确；无显示时用 **fakesink** 验证解码。

## 7. 与厂商 BSP 差异

厂商树可能含 **闭源用户态**；主线化时以 **mainline 驱动行为** 为准，逐步 **剥离私有 ioctl**。

## 8. 小结

RK3588 BringUp 的抓手是：**独立解码/编码节点 + IOMMU + 电源域 + 足够 CMA**。验证顺序 **v4l2-ctl → ffmpeg → GStreamer → 长时间压力**。

## 9. 主线与 vendor 内核差异

**Vendor** 可能带 **额外 ioctl** 或 **debug 节点**；迁移到 **mainline** 时删除依赖。对比 **`drivers/media/platform/rockchip/`** 的 **`git log`** 了解近期 **fix**。

## 10. 社区资源

**mailing list** 与 **#linux-rockchip** IRC/Matrix 可检索 **已知 regression**；提 issue 时附 **`dmesg`**、`**media-ctl -p**`、**`v4l2-compliance`** 摘要。

## 11. 自测题

- RK3588 上解码与编码 **IOMMU 是否独立**？对调试有何影响？  
- 为何 `ffprobe` 显示的 **profile** 与 **v4l2-ctl** 控件可能不一致？

---

具体寄存器与固件细节务必以 **Rockchip 官方文档与当前内核源码** 为准，本文仅提供 **流程级** 模板。
