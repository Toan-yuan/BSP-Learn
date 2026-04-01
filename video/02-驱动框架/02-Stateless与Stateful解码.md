# Stateless 与 Stateful 解码

## 1. 问题背景

视频解码器需要 **参数集（SPS/PPS/VPS 等）**、**slice 头**、**量化矩阵** 等状态。这些状态可以由 **硬件+固件** 在内部维护，也可以由 **内核驱动** 显式提交。两种路线对应 **Stateful** 与 **Stateless** 模型。

## 2. Stateful 解码器

**特点**  
- 常配合 **微码/固件**，驱动将 ** Annex B 或带长度的 ES** 写入固件环形缓冲。  
- **状态机复杂**：需处理 seek、flush、分辨率切换、错误恢复。  
- ITU 规范与 **V4L2 状态ful 解码器** 文档描述从 **INIT** 到 **STREAMING** 的转换。

**优点**  
用户态可较简单：多数字段由固件从码流解析。  

**缺点**  
黑盒多，内核排障难；升级固件与驱动绑定紧。

**典型平台**  
部分 **Qualcomm Venus**、**NVIDIA**、传统 **Samsung** 等闭源或半闭源栈中常见（具体因代际而异）。

## 3. Stateless 解码器

**特点**  
- **无解码固件**或仅极薄一层；硬件执行 **slice 级** 运算。  
- 驱动必须为 **每一帧（或每 slice）** 提供 **`v4l2_ctrl_h264_decode_params`**、**`v4l2_ctrl_hevc_decode_params`**、**`v4l2_ctrl_vp9_frame`** 等结构。  
- 使用 **Request API**：控件挂在 `media_request` 上，与 **OUTPUT buffer** 绑定原子提交。

**优点**  
行为可审计，利于主线内核统一；ffmpeg/VAAPI 可映射同一套参数。  

**缺点**  
用户态或内核 **stateful 还原层**（如 `hantro`、`rkvdec` 上游）需解析码流填控件。

## 4. Request API 与提交顺序

Stateless 路径典型流程：

1. 分配 request：`VIDIOC_REQUEST_ALLOC`。  
2. 将 **decode params、slice params、SPS/PPS** 等控件关联到 request。  
3. QBUF OUTPUT（码流）时带上 **request fd**（`V4L2_BUF_FLAG_REQUEST_FD`）。  
4. `VIDIOC_REQUEST_QUEUE` 触发硬件在该 buffer 上使用上述控件原子解码。

这保证 **参数与 bitstream 不同步** 导致的随机错误可减少。

## 5. V4L2_PIX_FMT_*_SLICE 与载荷格式

部分驱动 OUTPUT 队列使用 **slice 级** 像素格式（名称常含 **SLICE**），payload 为 **slice 数据** 而非整帧 ES。需与 **编解码器文档** 一致，配合 **OFFSET/LENGTH** 元数据（有的在控件中）。

## 6. 控件族概览

| 标准 | 常见控件 |
|------|----------|
| H.264 | `V4L2_CID_STATELESS_H264_SPS`, `PPS`, `DECODE_PARAMS`, `SLICE_PARAMS` |
| HEVC | `V4L2_CID_STATELESS_HEVC_SPS`, `PPS`, `DECODE_PARAMS`, `SLICE_PARAMS` |
| VP9 | `V4L2_CID_STATELESS_VP9_FRAME` 等 |

内核头文件：`include/uapi/linux/v4l2-controls.h`。

## 7. 平台倾向（概括）

| 方向 | 示例方向 |
|------|----------|
| Stateless 主线 | Rockchip rkvdec、Hantro、部分 MediaTek 主线驱动 |
| Stateful / 混合 | 手机 SoC 上厂商 BSP 常包装自有接口，对外仍可能提供 V4L2 兼容层 |

以 **实际内核配置 `CONFIG_VIDEO_xxx`** 与 **驱动 `compatible`** 为准。

## 8. 用户态参考：ffmpeg

ffmpeg 的 `v4l2m2m` 解码器在 Stateless 设备上会使用 **request API**（新版本）。排障时可打开 debug：

```bash
ffmpeg -loglevel debug -hwaccel v4l2m2m -i test.mp4 -f null -
```

## 9. 选型与 BringUp 建议

- 若目标 **主线内核 + GStreamer vaapidecodebin 替代**，优先评估 **Stateless + Request**。  
- 若 BSP 仅提供 **Stateful 私有节点**，需在文档中明确 **STREAMON 顺序** 与 **buffer 模式**。

## 10. HEVC Stateless 补充

HEVC 的 **VPS/SPS/PPS** 与 **slice segment header** 字段远多于 H.264。`v4l2_ctrl_hevc_decode_params` 含 **short_term_ref_pic_set**、**delta_pic_order** 等。若用户态 parser 与内核头文件 **版本不一致**（旧内核 / 新 ffmpeg），会出现 **结构体布局错位**，表现为 **偶发花屏**。对策：**内核与用户态工具链同源构建** 或锁定 **LTS 组合**。

## 11. VP9 与 AV1 的现状

VP9 Stateless 依赖 **`V4L2_CID_STATELESS_VP9_FRAME`** 等控件传递 **帧级上下文**（概率表、参考帧索引）。**AV1** 硬件解码在主线 V4L2 的控件演进较快，BringUp 前务必核对 **内核 minor 版本** 与 **ffmpeg 的 hwaccel 补丁集** 是否匹配。

## 12. 与 VA-API / VAAPI 的概念映射

用户态 **VA-API** 将参数封装为 **VA buffer**；内核 Stateless 则映射为 **v4l2_ctrl**。调试时可对照：**VAPictureParameterBuffer** ≈ **decode_params**，**VASliceParameterBuffer** ≈ **slice_params**。理解该映射有助于使用 **intel_gpu_top** 以外平台时的 **跨栈排障**。

## 13. Stateful 状态名（参考）

V4L2 文档中常见 **DECODER** 状态：**INIT → SETUP → RUNNING → DRAIN**。驱动在 **M2M close** 或 **seek** 时需 **正确复位** 到 INIT，否则下一文件 **首帧失败**。具体转换表以 **Kernel 文档 `dev-decoder.rst`** 为准。

## 14. 自测题

- Request API 解决的核心竞态是什么？  
- 为何 Stateless 解码仍可能在内核内有「小型状态机」？  
- Slice 格式与整帧 ES 在 OUTPUT 队列上的性能差异可能来自哪里？

---

理解 Stateful/Stateless 差异后，阅读 `v4l2-controls.h` 中 **STATELESS_*** 控件与驱动 `start_streaming` 中 **request 初始化** 可一一对应。
