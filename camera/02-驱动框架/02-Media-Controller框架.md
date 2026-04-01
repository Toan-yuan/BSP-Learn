# Media Controller 框架

## 1. 概述

**Media Controller** 是 Linux 内核中用于描述和管理多媒体设备拓扑结构的框架。对于 Camera 系统，它负责描述从 Sensor 到最终输出的整条数据处理链路（Pipeline）。

### 为什么需要 Media Controller？

现代 Camera 系统通常包含多个处理单元：

```
Sensor → CSI Receiver → ISP → Scaler → DMA → 输出
```

这些单元之间的连接关系、数据格式协商不是简单的线性关系，而是可配置的有向图。Media Controller 提供了统一的方式来描述和管理这种拓扑。

## 2. 核心概念

### 2.1 Entity（实体）

- 代表一个硬件或逻辑处理单元
- 例如：Sensor、CSI、ISP、Scaler、Video Device（DMA输出）等
- 对应 `struct media_entity`

### 2.2 Pad（端口）

- Entity 上的输入/输出端口
- 类型：`MEDIA_PAD_FL_SOURCE`（源端口）或 `MEDIA_PAD_FL_SINK`（汇端口）
- 一个 Entity 可以有多个 Pad
- 对应 `struct media_pad`

### 2.3 Link（链路）

- 两个 Pad 之间的连接
- 标志：`MEDIA_LNK_FL_ENABLED`（激活）、`MEDIA_LNK_FL_IMMUTABLE`（不可修改）
- 对应 `struct media_link`

### 2.4 拓扑结构示意

```
┌──────────┐          ┌──────────┐          ┌──────────┐
│  Sensor  │          │   CSI    │          │   ISP    │
│          │          │          │          │          │
│    [src]─┼──Link──►─┼[sink] [src]──Link──►[sink] [src]──►
│          │          │          │          │          │
└──────────┘          └──────────┘          └──────────┘
  Entity 0              Entity 1              Entity 2

                                              ┌──────────┐
                                         ──►──┤  Video   │
                                              │  Device  │
                                              │          │
                                              │  [sink]  │
                                              └──────────┘
                                                Entity 3
                                              /dev/video0
```

## 3. 关键数据结构

### 3.1 media_device

```c
struct media_device {
    struct device *dev;
    struct media_devnode *devnode;          // /dev/mediaX
    char model[32];                        // 设备模型名
    struct list_head entities;             // 所有 entity 链表
    struct list_head pads;                 // 所有 pad 链表
    struct list_head links;                // 所有 link 链表
    const struct media_device_ops *ops;    // 操作集
    ...
};
```

### 3.2 media_entity

```c
struct media_entity {
    struct media_gobj graph_obj;
    const char *name;                      // entity 名称
    enum media_entity_type obj_type;
    u32 function;                          // 功能（如 MEDIA_ENT_F_CAM_SENSOR）
    unsigned long flags;
    u16 num_pads;                          // pad 数量
    u16 num_links;                         // link 数量
    struct media_pad *pads;                // pad 数组
    struct list_head links;                // link 链表
    const struct media_entity_operations *ops;
    ...
};
```

### 3.3 media_pad

```c
struct media_pad {
    struct media_gobj graph_obj;
    struct media_entity *entity;           // 所属 entity
    u16 index;                             // pad 索引
    unsigned long flags;                   // MEDIA_PAD_FL_SOURCE / SINK
};
```

### 3.4 常见 Entity Function

```c
MEDIA_ENT_F_CAM_SENSOR           // Camera Sensor
MEDIA_ENT_F_FLASH                // 闪光灯
MEDIA_ENT_F_LENS                 // 镜头（对焦马达）
MEDIA_ENT_F_VID_IF_BRIDGE        // CSI 桥接（CSI Receiver）
MEDIA_ENT_F_PROC_VIDEO_ISP       // ISP
MEDIA_ENT_F_PROC_VIDEO_SCALER    // Scaler（缩放器）
MEDIA_ENT_F_IO_V4L               // V4L2 视频 IO（DMA 输出）
```

## 4. Pipeline 管理

### 4.1 Pipeline 验证

在 `STREAMON` 时，框架会沿着 Pipeline 检查所有 Entity 的格式是否匹配：

```
Sensor [src pad]  ──────►  CSI [sink pad]
format: SRGGB10_1X10      format: SRGGB10_1X10  ← 必须匹配！
size: 1920x1080           size: 1920x1080       ← 必须匹配！
```

### 4.2 格式协商流程

```
1. 用户通过 /dev/v4l-subdev0 设置 Sensor 的 source pad 格式
2. 用户通过 /dev/v4l-subdev1 设置 CSI 的 sink pad 格式（需与 Sensor src 匹配）
3. 用户通过 /dev/v4l-subdev1 设置 CSI 的 source pad 格式
4. 用户通过 /dev/video0 设置最终输出格式
5. STREAMON 时框架验证整条链路格式一致性
```

### 4.3 link_validate 回调

```c
static const struct media_entity_operations sensor_entity_ops = {
    .link_validate = v4l2_subdev_link_validate,
};
```

## 5. 使用 media-ctl 工具

### 5.1 查看拓扑

```bash
# 打印完整拓扑信息
media-ctl -d /dev/media0 -p

# 输出示例：
# Media device information
# ------------------------
# driver          rkisp1
# model           rkisp1
# 
# Entity 0: ov13850 (1 pad, 1 link)
#            type V4L2 subdev subtype Sensor
#            device node name /dev/v4l-subdev0
#         pad0: Source
#                 -> "rkisp1_isp":0 [ENABLED]
# 
# Entity 1: rkisp1_isp (4 pads, 4 links)
#            type V4L2 subdev subtype Unknown
#            device node name /dev/v4l-subdev1
#         pad0: Sink
#                 <- "ov13850":0 [ENABLED]
#         pad2: Source
#                 -> "rkisp1_resizer_mainpath":0 [ENABLED]
```

### 5.2 配置链路

```bash
# 启用 Sensor -> ISP 的链路
media-ctl -d /dev/media0 -l "'ov13850':0 -> 'rkisp1_isp':0 [1]"

# 禁用链路
media-ctl -d /dev/media0 -l "'ov13850':0 -> 'rkisp1_isp':0 [0]"
```

### 5.3 配置格式

```bash
# 设置 Sensor source pad 的格式
media-ctl -d /dev/media0 --set-v4l2 "'ov13850':0 [fmt:SRGGB10_1X10/1920x1080]"

# 设置 ISP sink pad 的格式
media-ctl -d /dev/media0 --set-v4l2 "'rkisp1_isp':0 [fmt:SRGGB10_1X10/1920x1080]"
```

### 5.4 使用 DOT 图形化

```bash
# 导出 dot 格式
media-ctl -d /dev/media0 --print-dot > camera_topology.dot

# 使用 graphviz 渲染
dot -Tpng camera_topology.dot -o camera_topology.png
```

## 6. 驱动注册 Media Entity 示例

### 6.1 Sensor 驱动注册

```c
static int sensor_probe(struct i2c_client *client)
{
    struct sensor_priv *priv;
    struct v4l2_subdev *sd;
    struct media_pad *pad;
    
    priv = devm_kzalloc(&client->dev, sizeof(*priv), GFP_KERNEL);
    sd = &priv->subdev;
    pad = &priv->pad;
    
    v4l2_i2c_subdev_init(sd, client, &sensor_subdev_ops);
    
    /* 初始化 media entity */
    pad->flags = MEDIA_PAD_FL_SOURCE;
    sd->entity.function = MEDIA_ENT_F_CAM_SENSOR;
    media_entity_pads_init(&sd->entity, 1, pad);
    
    /* 注册子设备 */
    sd->flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
    v4l2_async_register_subdev(sd);
    
    return 0;
}
```

### 6.2 CSI/ISP 驱动创建链路

```c
static int isp_create_links(struct isp_device *isp)
{
    /* Sensor source -> ISP sink */
    media_create_pad_link(
        &sensor_entity, 0,          // source entity, source pad index
        &isp_entity, 0,             // sink entity, sink pad index
        MEDIA_LNK_FL_ENABLED        // 默认启用
    );
    
    /* ISP source -> Video device sink */
    media_create_pad_link(
        &isp_entity, 1,
        &video_entity, 0,
        MEDIA_LNK_FL_ENABLED | MEDIA_LNK_FL_IMMUTABLE
    );
    
    return 0;
}
```

## 7. 异步注册机制

现代 Camera 驱动中，Sensor（I2C 设备）和 CSI/ISP（Platform 设备）的 probe 顺序不确定。V4L2 提供异步注册机制来处理：

```
Platform Driver (CSI/ISP)        Sensor Driver (I2C)
       │                               │
       ▼                               ▼
v4l2_async_nf_init()              v4l2_i2c_subdev_init()
       │                               │
v4l2_async_nf_add_fwnode()             │
       │                               │
v4l2_async_nf_register()               │
       │                               │
       │      ◄──── 匹配 ────►         │
       │                               │
       ▼                               ▼
.bound() 回调                  v4l2_async_register_subdev()
       │
.complete() 回调
       │
创建 links / 注册 video device
```

```c
static const struct v4l2_async_notifier_operations notifier_ops = {
    .bound = isp_subdev_bound,       // subdev 绑定成功
    .complete = isp_subdev_complete,  // 所有 subdev 都绑定完成
    .unbind = isp_subdev_unbind,      // subdev 解绑
};
```
