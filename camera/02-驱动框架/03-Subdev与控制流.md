# V4L2 Subdev 与控制流

## 1. V4L2 Subdev 概述

V4L2 Subdev（子设备）用于抽象 Camera Pipeline 中的各个独立处理单元：Sensor、ISP 子模块、CSI Receiver、对焦马达等。

### 设备节点

当 subdev 设置了 `V4L2_SUBDEV_FL_HAS_DEVNODE` 标志时，会创建 `/dev/v4l-subdevX` 设备节点，用户空间可以直接通过它来配置子设备。

## 2. Subdev 操作集

### 2.1 v4l2_subdev_ops 结构

```c
struct v4l2_subdev_ops {
    const struct v4l2_subdev_core_ops   *core;   // 核心操作
    const struct v4l2_subdev_video_ops  *video;  // 视频操作
    const struct v4l2_subdev_pad_ops    *pad;    // Pad 操作
    const struct v4l2_subdev_sensor_ops *sensor; // Sensor 特有操作
};
```

### 2.2 Core Ops（核心操作）

```c
struct v4l2_subdev_core_ops {
    int (*log_status)(struct v4l2_subdev *sd);
    int (*init)(struct v4l2_subdev *sd, u32 val);
    int (*load_fw)(struct v4l2_subdev *sd);
    int (*reset)(struct v4l2_subdev *sd, u32 val);
    int (*s_power)(struct v4l2_subdev *sd, int on);       // 电源控制（已弃用，推荐用 runtime PM）
    long (*ioctl)(struct v4l2_subdev *sd, unsigned int cmd, void *arg);
    int (*subscribe_event)(struct v4l2_subdev *sd, ...);
    int (*unsubscribe_event)(struct v4l2_subdev *sd, ...);
};
```

### 2.3 Video Ops（视频操作）

```c
struct v4l2_subdev_video_ops {
    int (*s_stream)(struct v4l2_subdev *sd, int enable);  // 启动/停止流
    int (*g_frame_interval)(struct v4l2_subdev *sd,
                            struct v4l2_subdev_frame_interval *fi);
    int (*s_frame_interval)(struct v4l2_subdev *sd,
                            struct v4l2_subdev_frame_interval *fi);
};
```

### 2.4 Pad Ops（Pad 操作）—— 最重要

```c
struct v4l2_subdev_pad_ops {
    /* 枚举支持的媒体总线格式 */
    int (*enum_mbus_code)(struct v4l2_subdev *sd,
                          struct v4l2_subdev_state *state,
                          struct v4l2_subdev_mbus_code_enum *code);
    
    /* 枚举支持的帧尺寸 */
    int (*enum_frame_size)(struct v4l2_subdev *sd,
                           struct v4l2_subdev_state *state,
                           struct v4l2_subdev_frame_size_enum *fse);
    
    /* 枚举支持的帧间隔（帧率） */
    int (*enum_frame_interval)(struct v4l2_subdev *sd,
                               struct v4l2_subdev_state *state,
                               struct v4l2_subdev_frame_interval_enum *fie);
    
    /* 获取 pad 上的格式 */
    int (*get_fmt)(struct v4l2_subdev *sd,
                   struct v4l2_subdev_state *state,
                   struct v4l2_subdev_format *format);
    
    /* 设置 pad 上的格式 */
    int (*set_fmt)(struct v4l2_subdev *sd,
                   struct v4l2_subdev_state *state,
                   struct v4l2_subdev_format *format);
    
    /* 获取/设置 selection（裁剪区域等） */
    int (*get_selection)(struct v4l2_subdev *sd, ...);
    int (*set_selection)(struct v4l2_subdev *sd, ...);
};
```

### 2.5 Sensor Ops

```c
struct v4l2_subdev_sensor_ops {
    int (*g_skip_top_lines)(struct v4l2_subdev *sd, u32 *lines);
    int (*g_skip_frames)(struct v4l2_subdev *sd, u32 *frames);
};
```

## 3. Subdev 格式协商

### 3.1 TRY 与 ACTIVE 格式

V4L2 Subdev 有两种格式配置模式：

- **TRY（试探格式）**：不实际应用到硬件，仅验证格式是否支持
- **ACTIVE（活动格式）**：实际应用到硬件的格式

```c
struct v4l2_subdev_format {
    __u32 which;          // V4L2_SUBDEV_FORMAT_TRY 或 V4L2_SUBDEV_FORMAT_ACTIVE
    __u32 pad;            // pad 索引
    struct v4l2_mbus_framefmt format;  // 媒体总线格式
    ...
};

struct v4l2_mbus_framefmt {
    __u32 width;          // 宽
    __u32 height;         // 高
    __u32 code;           // 媒体总线格式编码（如 MEDIA_BUS_FMT_SRGGB10_1X10）
    __u32 field;          // 场类型
    __u32 colorspace;     // 色彩空间
    ...
};
```

### 3.2 set_fmt 的实现逻辑

```c
static int sensor_set_fmt(struct v4l2_subdev *sd,
                          struct v4l2_subdev_state *state,
                          struct v4l2_subdev_format *fmt)
{
    struct sensor_priv *priv = to_sensor_priv(sd);
    const struct sensor_mode *mode;
    struct v4l2_mbus_framefmt *framefmt;
    
    /* 根据请求的分辨率找到最匹配的 mode */
    mode = sensor_find_best_mode(priv, fmt->format.width, fmt->format.height);
    
    /* 修正格式参数为实际支持的值 */
    fmt->format.width = mode->width;
    fmt->format.height = mode->height;
    fmt->format.code = MEDIA_BUS_FMT_SRGGB10_1X10;
    fmt->format.field = V4L2_FIELD_NONE;
    
    if (fmt->which == V4L2_SUBDEV_FORMAT_TRY) {
        /* TRY 模式：仅存储到 state，不操作硬件 */
        framefmt = v4l2_subdev_state_get_format(state, fmt->pad);
        *framefmt = fmt->format;
    } else {
        /* ACTIVE 模式：记录当前 mode，后续 s_stream 时应用 */
        priv->current_mode = mode;
    }
    
    return 0;
}
```

## 4. Stream 控制流程

### 4.1 s_stream 调用链

当用户空间执行 `VIDIOC_STREAMON` 时，驱动的调用流程：

```
用户: VIDIOC_STREAMON
    │
    ▼
video_device->ioctl_ops->vidioc_streamon()
    │
    ▼
vb2_streamon() → vb2_start_streaming()
    │
    ▼
Platform Driver: start_streaming()
    │
    ├──► 配置 CSI / DMA 硬件
    │
    ├──► v4l2_subdev_call(sensor_sd, video, s_stream, 1)
    │         │
    │         ▼
    │    Sensor Driver: s_stream(sd, 1)
    │         │
    │         ├──► 写入寄存器初始化序列
    │         ├──► 配置分辨率/帧率
    │         └──► 启动 Sensor 输出
    │
    └──► 启动 DMA 接收
```

### 4.2 典型 s_stream 实现

```c
static int sensor_s_stream(struct v4l2_subdev *sd, int enable)
{
    struct sensor_priv *priv = to_sensor_priv(sd);
    int ret;
    
    if (enable) {
        /* 上电 */
        ret = sensor_power_on(priv);
        if (ret)
            return ret;
        
        /* 写入全局初始化寄存器 */
        ret = sensor_write_reg_list(priv, sensor_global_regs);
        if (ret)
            goto err_power_off;
        
        /* 写入当前 mode 的寄存器配置 */
        ret = sensor_write_reg_list(priv, priv->current_mode->reg_list);
        if (ret)
            goto err_power_off;
        
        /* 应用控制项（曝光、增益等） */
        ret = __v4l2_ctrl_handler_setup(&priv->ctrl_handler);
        if (ret)
            goto err_power_off;
        
        /* 启动流（写入 streaming 寄存器） */
        ret = sensor_write_reg(priv, REG_MODE_SELECT, MODE_STREAMING);
        if (ret)
            goto err_power_off;
            
    } else {
        /* 停止流 */
        sensor_write_reg(priv, REG_MODE_SELECT, MODE_STANDBY);
        sensor_power_off(priv);
    }
    
    return 0;

err_power_off:
    sensor_power_off(priv);
    return ret;
}
```

## 5. V4L2 Control 详解

### 5.1 Control Handler 架构

```
                  ┌───────────────────────┐
                  │  v4l2_ctrl_handler    │
                  │                       │
                  │  ┌─────────────────┐  │
                  │  │  v4l2_ctrl      │  │ ← 曝光
                  │  │  (exposure)     │  │
                  │  └─────────────────┘  │
                  │  ┌─────────────────┐  │
                  │  │  v4l2_ctrl      │  │ ← 增益
                  │  │  (gain)         │  │
                  │  └─────────────────┘  │
                  │  ┌─────────────────┐  │
                  │  │  v4l2_ctrl      │  │ ← 翻转
                  │  │  (hflip/vflip)  │  │
                  │  └─────────────────┘  │
                  │         ...           │
                  └───────────────────────┘
```

### 5.2 s_ctrl 实现

```c
static int sensor_set_ctrl(struct v4l2_ctrl *ctrl)
{
    struct sensor_priv *priv = container_of(ctrl->handler,
                                            struct sensor_priv,
                                            ctrl_handler);
    int ret = 0;
    
    /* 如果 sensor 没有在 streaming，只是记录值，不写硬件 */
    if (!pm_runtime_get_if_in_use(priv->dev))
        return 0;
    
    switch (ctrl->id) {
    case V4L2_CID_EXPOSURE:
        ret = sensor_set_exposure(priv, ctrl->val);
        break;
    case V4L2_CID_ANALOGUE_GAIN:
        ret = sensor_set_gain(priv, ctrl->val);
        break;
    case V4L2_CID_HFLIP:
        ret = sensor_set_hflip(priv, ctrl->val);
        break;
    case V4L2_CID_VFLIP:
        ret = sensor_set_vflip(priv, ctrl->val);
        break;
    case V4L2_CID_TEST_PATTERN:
        ret = sensor_set_test_pattern(priv, ctrl->val);
        break;
    default:
        ret = -EINVAL;
    }
    
    pm_runtime_put(priv->dev);
    return ret;
}
```

### 5.3 控制项的集群（Cluster）

有些控制项需要原子性更新，例如曝光和增益通常要在同一帧内同时生效：

```c
/* 将曝光和增益控制项组成集群 */
v4l2_ctrl_cluster(2, &priv->exposure);
// priv->exposure 和紧随其后的 priv->gain 将作为一个整体更新
```

## 6. Event 机制

V4L2 支持事件通知机制，用于异步通知用户空间：

### 6.1 常见事件类型

```c
V4L2_EVENT_VSYNC              // 帧同步
V4L2_EVENT_EOS                // 流结束
V4L2_EVENT_CTRL               // 控制项变化
V4L2_EVENT_FRAME_SYNC         // 帧同步事件
V4L2_EVENT_SOURCE_CHANGE      // 源变化（如分辨率变化）
```

### 6.2 使用流程

```
用户空间                              内核驱动
   │                                     │
   │ VIDIOC_SUBSCRIBE_EVENT              │
   ├────────────────────────────────────►│
   │                                     │
   │ poll() / select()                   │
   ├────────────────────────────────────►│
   │                                     │
   │                                     │ v4l2_event_queue()
   │         POLLIN                      │◄── 硬件中断触发事件
   │◄────────────────────────────────────┤
   │                                     │
   │ VIDIOC_DQEVENT                      │
   ├────────────────────────────────────►│
   │                                     │
   │ 获取事件数据                          │
   │◄────────────────────────────────────┤
```

## 7. Runtime PM 电源管理

现代 Sensor 驱动推荐使用 Runtime PM 替代旧的 `s_power` 接口：

```c
static int sensor_runtime_resume(struct device *dev)
{
    struct sensor_priv *priv = dev_get_drvdata(dev);
    return sensor_power_on(priv);
}

static int sensor_runtime_suspend(struct device *dev)
{
    struct sensor_priv *priv = dev_get_drvdata(dev);
    sensor_power_off(priv);
    return 0;
}

static const struct dev_pm_ops sensor_pm_ops = {
    SET_RUNTIME_PM_OPS(sensor_runtime_suspend,
                       sensor_runtime_resume, NULL)
};

/* probe 中启用 */
static int sensor_probe(struct i2c_client *client)
{
    ...
    pm_runtime_set_active(&client->dev);
    pm_runtime_enable(&client->dev);
    pm_runtime_idle(&client->dev);  // 允许自动挂起
    ...
}
```

## 8. 完整的 Subdev 操作集示例

```c
static const struct v4l2_subdev_core_ops sensor_core_ops = {
    .log_status = v4l2_ctrl_subdev_log_status,
    .subscribe_event = v4l2_ctrl_subdev_subscribe_event,
    .unsubscribe_event = v4l2_event_subdev_unsubscribe,
};

static const struct v4l2_subdev_video_ops sensor_video_ops = {
    .s_stream = sensor_s_stream,
};

static const struct v4l2_subdev_pad_ops sensor_pad_ops = {
    .enum_mbus_code = sensor_enum_mbus_code,
    .enum_frame_size = sensor_enum_frame_size,
    .get_fmt = sensor_get_fmt,
    .set_fmt = sensor_set_fmt,
    .get_selection = sensor_get_selection,
};

static const struct v4l2_subdev_ops sensor_subdev_ops = {
    .core = &sensor_core_ops,
    .video = &sensor_video_ops,
    .pad = &sensor_pad_ops,
};

static const struct v4l2_subdev_internal_ops sensor_internal_ops = {
    .init_state = sensor_init_state,
};
```
