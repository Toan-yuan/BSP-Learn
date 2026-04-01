# 编解码 Pipeline 架构

## 1. 端到端典型路径

**采集 → 编码 → 存储/网络**  
Camera（Sensor/ISP）经 **V4L2 capture** 输出 NV12 → **M2M 编码器** OUTPUT → CAPTURE 得 H.264 ES → 写入文件或 RTP。中间可插入 **缩放、OSD**（GPU 或硬件缩放器）。

**网络/文件 → 解码 → 显示**  
解封装后 ES → **M2M 解码器** OUTPUT → CAPTURE NV12 → **DRM/Composer** 合成上屏。理想情况全程 **dma-buf** 传递，避免 CPU 拷贝。

## 2. V4L2 M2M 内部 Pipeline

单颗 M2M 节点内部可视为 **黑盒**：OUTPUT buffer 入队后经 **比特流解析 + 重建**（解码）或 **运动估计 + 熵编码**（编码），结果出现在 CAPTURE。部分 SoC **暴露多个子节点**（预处理、后处理）需 **media controller** 拓扑链接。

查看拓扑：

```bash
media-ctl -d /dev/media0 -p
```

## 3. 多级处理链

**解码 → 缩放 → 色彩转换 → 显示**  
若解码器 **不支持输出分辨率**，下游接 **V4L2 scaler** 或 **GPU shader**。色彩方面：**YUV→RGB** 在 GL/Vulkan 或 **DRM plane** 处理；注意 **BT.601 vs BT.709** 与 **limited range**。

GStreamer 示例管线（概念）：

```bash
gst-launch-1.0 filesrc location=test.mp4 ! qtdemux ! h264parse ! v4l2slh264dec ! \
  videoscale ! video/x-raw,format=NV12,width=1280,height=720 ! autovideosink
```

（元素名因插件版本/平台而异，如 `v4l2h264dec`。）

## 4. 同步与时间戳

Pipeline 中 **PTS/DTS** 须在 **编码前** 正确打戳，解码后 **vsync** 对齐。多路复用时 **jitter buffer** 影响延迟；内核侧主要保证 **buffer 完成顺序** 与 **事件通知**。

## 5. 错误在 Pipeline 中的传播

解码一帧失败时，策略：**丢弃至下一 IDR** 或 **冻结上一帧**。上游 **demux** 若发送错误对齐的 AU，需 **parser** 层修复 NAL 边界。

## 6. 功耗与调度

长 Pipeline 中，可在 **无数据时** `STREAMOFF` 解码器以省电；但频繁开关有 **latency**，需产品策略权衡。

## 7. 延迟预算分解

端到端延迟可粗分为：**采集曝光** → **ISP 处理** → **编码流水线** → **网络抖动** → **解码流水线** → **显示合成**。其中 **B 帧** 与 **编码器 lookahead** 往往占 **数十毫秒**；低延迟场景应配置 **零 B 帧**、**短 GOP**，并在解码侧 **减少 queued buffer**。工业视觉若需 **<50ms**，常放弃 **B 帧** 与 **大缓冲 GStreamer queue**。

## 8. 时钟与 A/V 同步

**PCR/PTS** 在容器层恢复；解码器按 **DTS** 提交作业。若 **只跑视频 fakesink**，可暂时忽略音频时钟；**上屏** 时 **wayland/pulse** 的 **模块延迟** 也会叠加。排障时先用 **`fakesink sync=false`** 隔离 **显示链路**。

## 9. Pipeline 文档化模板

建议在项目 Wiki 维护表格：**组件名 | 设备节点 | 格式 | buffer 类型 | 生产者/消费者**。新同事 onboarding 时对照 **media-ctl 图** 与 **该表** 可在一小时内建立心智模型。

## 10. 自测题

- 若解码输出 NV12 而显示器仅接受 RGB，转换应放在 GPU、CPU 还是显示引擎？权衡是什么？  
- 为何 `qtdemux ! ... ! kmssink` 可能比 `... ! xvimagesink` 更适合测硬解性能？

---

Pipeline 设计的核心是 **数据形态（ES/YUV/dmabuf）** 与 **组件边界**；BringUp 验证时应用 **media-ctl** 画出拓扑再对照数据手册。
