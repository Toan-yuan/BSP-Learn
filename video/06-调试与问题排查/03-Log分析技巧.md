# Log 分析技巧

## 1. 收集顺序

1. **复现步骤** 与时间戳  
2. **`dmesg -T`** 全量（含复现前 200 行）  
3. **用户态日志**（ffmpeg/GStreamer debug）  
4. **`v4l2-compliance` 报告**（基线）  

## 2. 内核日志关键词

| 关键词 | 含义 |
|--------|------|
| `IOMMU` / `page fault` | 地址映射或越界 |
| `timeout` / `hang` | IRQ 未达或固件死锁 |
| `vb2` | 队列生命周期问题 |
| `VIDIOC_*` EINVAL | 格式/顺序非法 |
| `FW` / `firmware` | 固件加载失败 |

## 3. 关联中断计数

解码前后对比：

```bash
grep vpu /proc/interrupts
```

若 **计数不增**，问题在 **启动路径**；若 **暴增**，可能 **错误重试循环**。

## 4. Dynamic debug 模板

```bash
echo 'module rockchip_vdec +p' > /sys/kernel/debug/dynamic_debug/control
echo 'file hantro_hw.c +p' >> /sys/kernel/debug/dynamic_debug/control
```

复现后 **`dmesg`** 过滤 **`rockchip`** / **`hantro`**。

## 5. ffmpeg 日志层次

关注：  
- **`Failed to set buf`**  
- **`VIDIOC_STREAMON`** 错误  
- **`Resource temporarily unavailable`**（EAGAIN 与 buffer 策略）  

## 6. 时间线还原

将 **QBUF 序号**、**PTS**、**IRQ 时间**（若可打桩）画成时间线，判断 **卡在读码流** 还是 **卡在完成回调**。

## 7. 隐私与体积

生产环境日志可能含 **路径**；上传前脱敏。大日志用 **`split`** 或 **`xz`** 压缩。

## 8. 对比基线（bisect）

若 **回归** 自某内核版本，使用 **`git bisect`** 配合 **自动化 ffmpeg 脚本** 快速定位 ** offending commit**。保留 **好/坏** 两版本的 **`dmesg`** 与 **`v4l2-compliance`** 输出。

## 9. 日志脱敏

**客户日志** 可能含 **WiFi SSID、路径**；发布到公共 issue 前 **替换字符串**。保留 **时间戳相对关系**。

## 10. 自测题

- 为何 `dmesg` 需配合 **`dmesg -T`** 与用户态日志 **时区对齐**？  
- Dynamic debug 打开后性能下降明显时如何折中？

---

好的日志习惯是：**一次复现一份完整包**，而不是零散截图；驱动开发可在 **关键状态转换** 加 **`dev_dbg_ratelimited`**。
