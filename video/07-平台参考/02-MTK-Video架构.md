# MediaTek Video 架构（VCODEC）

## 1. 概述

MediaTek SoC 集成 **VCODEC** 视频编解码硬件，手机与电视芯片线均有布局。内核实现可见 **`drivers/media/platform/mediatek/vcodec/`**（路径随内核版本调整），常采用 **V4L2 M2M** 与 **Stateless** 相关控件组合。

## 2. 解码器结构（主线向）

常见拆分：**decoder 驱动** + **VPU 协处理器**（微码）+ **IOMMU**。部分代际 **VP8/VP9/H.265** 分核或分时复用，需查 **datasheet**。

## 3. 设备树

MTK 平台 DT 常含 **vcodec_dec@**、**vcodec_enc@** 节点，附 **clocks**、**power-domains**、**mediatek,larb**（SMI）相关属性。**LARB** 配置错误会导致 **总线带宽异常** 表现为 **卡顿** 而非立即 crash。

## 4. 内存与 SMI

MTK **SMI（Smart Multimedia Interface）** 对 **LARB** 进行 **QoS/带宽** 配置。BringUp 花屏若伴随 **总线超时**，需核对 **SMI 初始化** 与 **LARB 连接**。

## 5. 用户态

Android 上走 **Codec2**；嵌入式 Linux 可用 **ffmpeg v4l2m2m**。验证：

```bash
v4l2-ctl --list-devices
media-ctl -d /dev/media0 -p
```

## 6. 固件

部分机型 **vpu 固件** 位于 `/lib/firmware/mediatek/`；缺失时 **probe defer** 或 **功能降级**。

## 7. 小结

MTK VCODEC BringUp 关键是 **时钟电源 + SMI LARB + IOMMU + 固件** 四环闭合；主线内核与 **厂商 BSP** 差异较大，合并时优先对齐 **设备树 binding**。

## 8. 电视 vs 手机差异

电视芯片常 **多路解码**、**HDMI 输出**；手机侧重 **功耗** 与 **热节流**。同一 **VCODEC IP** 在不同 product line **频率表** 不同，**不可照搬 DTS**。

## 9. 开发与量产

**工模** APK 与 **量产** 镜像的 **SELinux**、**权限** 不同；BringUp 问题若在 **userdebug** 消失，优先查 **策略与签名**。

## 10. 自测题

- SMI LARB 与 IOMMU 故障现象如何区分？  
- 为何电视方案更常暴露 **多路 `/dev/video`**？

---

具体寄存器与核数请查阅 **MediaTek 开放文档或 LKML 提交记录**，本文保持 **平台级** 描述。
