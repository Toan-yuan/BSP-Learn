# Sensor 驱动结构

## 1. 驱动代码整体框架

一个完整的 Camera Sensor 驱动通常包含以下核心部分：

```c
/* sensor_xxx.c - Sensor 驱动源文件 */

/* ========== 头文件 ========== */
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/pm_runtime.h>
#include <linux/regulator/consumer.h>
#include <linux/clk.h>
#include <linux/gpio/consumer.h>
#include <linux/delay.h>
#include <media/v4l2-subdev.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-fwnode.h>

/* ========== 宏定义与常量 ========== */
// Sensor ID、寄存器地址、默认值...

/* ========== 寄存器列表 ========== */
// 全局初始化序列、各 mode 配置序列...

/* ========== Mode 定义 ========== */
// 支持的分辨率/帧率模式列表...

/* ========== 私有数据结构 ========== */
// struct sensor_priv { ... };

/* ========== I2C 读写函数 ========== */
// sensor_read_reg(), sensor_write_reg()...

/* ========== 电源控制 ========== */
// sensor_power_on(), sensor_power_off()...

/* ========== V4L2 Subdev Ops ========== */
// pad ops, video ops, core ops...

/* ========== V4L2 Control ========== */
// s_ctrl, init_controls...

/* ========== Probe / Remove ========== */
// sensor_probe(), sensor_remove()...

/* ========== Module 注册 ========== */
// i2c_driver, module_i2c_driver()...
```

## 2. 私有数据结构

```c
struct sensor_mode {
    u32 width;                    // 有效宽度
    u32 height;                   // 有效高度
    u32 hts;                      // 水平总长度（Line Length Pixels）
    u32 vts_def;                  // 默认帧长度（Frame Length Lines）
    u32 vts_min;                  // 最小帧长度
    u32 link_freq_index;          // 链路频率索引
    u32 bpp;                      // bits per pixel
    const struct reg_sequence *reg_list;  // 该模式的寄存器列表
    u32 num_regs;                 // 寄存器数量
    struct v4l2_fract frame_interval;     // 帧间隔
};

struct sensor_priv {
    struct i2c_client *client;
    struct v4l2_subdev subdev;
    struct media_pad pad;
    
    /* 时钟与电源 */
    struct clk *mclk;             // 主时钟
    u32 mclk_freq;                // 时钟频率
    struct regulator_bulk_data supplies[3]; // AVDD/DVDD/IOVDD
    struct gpio_desc *reset_gpio;  // 复位引脚
    struct gpio_desc *pwdn_gpio;   // Power Down 引脚
    
    /* V4L2 控制 */
    struct v4l2_ctrl_handler ctrl_handler;
    struct v4l2_ctrl *exposure;
    struct v4l2_ctrl *anal_gain;
    struct v4l2_ctrl *digi_gain;
    struct v4l2_ctrl *hblank;
    struct v4l2_ctrl *vblank;
    struct v4l2_ctrl *pixel_rate;
    struct v4l2_ctrl *link_freq;
    struct v4l2_ctrl *test_pattern;
    struct v4l2_ctrl *hflip;
    struct v4l2_ctrl *vflip;
    
    /* 当前状态 */
    const struct sensor_mode *cur_mode;
    bool streaming;
    
    /* 互斥锁 */
    struct mutex mutex;
};
```

## 3. Probe 流程详解

```c
static int sensor_probe(struct i2c_client *client)
{
    struct device *dev = &client->dev;
    struct sensor_priv *priv;
    int ret;
    
    /* 1. 分配私有数据 */
    priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
    if (!priv)
        return -ENOMEM;
    
    priv->client = client;
    mutex_init(&priv->mutex);
    
    /* 2. 获取硬件资源 */
    ret = sensor_get_resources(priv);  // 时钟、电源、GPIO
    if (ret)
        return ret;
    
    /* 3. 解析 DTS 配置 */
    ret = sensor_parse_dt(priv);       // 获取 endpoint 信息
    if (ret)
        return ret;
    
    /* 4. 上电并检查 Sensor ID */
    ret = sensor_power_on(priv);
    if (ret)
        return ret;
    
    ret = sensor_check_chip_id(priv);
    if (ret)
        goto err_power_off;
    
    /* 5. 设置默认模式 */
    priv->cur_mode = &sensor_modes[0];
    
    /* 6. 初始化 V4L2 Controls */
    ret = sensor_init_controls(priv);
    if (ret)
        goto err_power_off;
    
    /* 7. 初始化 V4L2 Subdev */
    v4l2_i2c_subdev_init(&priv->subdev, client, &sensor_subdev_ops);
    priv->subdev.internal_ops = &sensor_internal_ops;
    priv->subdev.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE |
                           V4L2_SUBDEV_FL_HAS_EVENTS;
    
    /* 8. 初始化 Media Entity */
    priv->pad.flags = MEDIA_PAD_FL_SOURCE;
    priv->subdev.entity.function = MEDIA_ENT_F_CAM_SENSOR;
    ret = media_entity_pads_init(&priv->subdev.entity, 1, &priv->pad);
    if (ret)
        goto err_ctrl;
    
    /* 9. 设置 Runtime PM */
    sensor_power_off(priv);
    pm_runtime_set_suspended(dev);
    pm_runtime_enable(dev);
    
    /* 10. 异步注册 Subdev */
    ret = v4l2_async_register_subdev(&priv->subdev);
    if (ret)
        goto err_entity;
    
    dev_info(dev, "sensor probed successfully\n");
    return 0;

err_entity:
    pm_runtime_disable(dev);
    media_entity_cleanup(&priv->subdev.entity);
err_ctrl:
    v4l2_ctrl_handler_free(&priv->ctrl_handler);
err_power_off:
    sensor_power_off(priv);
    return ret;
}
```

### Probe 流程图

```
sensor_probe()
    │
    ├── 1. devm_kzalloc() ──────────── 分配私有数据
    │
    ├── 2. sensor_get_resources() ──── 获取 clk/regulator/gpio
    │       ├── devm_clk_get()
    │       ├── devm_regulator_bulk_get()
    │       └── devm_gpiod_get_optional()
    │
    ├── 3. sensor_parse_dt() ───────── 解析 DTS endpoint
    │       ├── v4l2_fwnode_endpoint_alloc_parse()
    │       └── 检查 lane 数、link-freq 等
    │
    ├── 4. sensor_power_on() ───────── 上电
    │       ├── regulator_bulk_enable()
    │       ├── clk_prepare_enable()
    │       └── gpiod_set_value(reset, 0)  // 释放复位
    │
    ├── 5. sensor_check_chip_id() ──── 读取 Sensor ID 验证
    │       └── sensor_read_reg(CHIP_ID_REG)
    │
    ├── 6. sensor_init_controls() ──── 注册 V4L2 控制项
    │       ├── v4l2_ctrl_handler_init()
    │       ├── v4l2_ctrl_new_std() × N
    │       └── v4l2_ctrl_new_int_menu()
    │
    ├── 7. v4l2_i2c_subdev_init() ──── 初始化 Subdev
    │
    ├── 8. media_entity_pads_init() ── 初始化 Media Entity
    │
    ├── 9. pm_runtime_enable() ─────── 启用 Runtime PM
    │
    └── 10. v4l2_async_register_subdev() ── 异步注册
```

## 4. Remove 流程

```c
static void sensor_remove(struct i2c_client *client)
{
    struct v4l2_subdev *sd = i2c_get_clientdata(client);
    struct sensor_priv *priv = to_sensor_priv(sd);
    
    v4l2_async_unregister_subdev(sd);
    media_entity_cleanup(&sd->entity);
    v4l2_ctrl_handler_free(&priv->ctrl_handler);
    
    pm_runtime_disable(&client->dev);
    if (!pm_runtime_status_suspended(&client->dev))
        sensor_power_off(priv);
    pm_runtime_set_suspended(&client->dev);
    
    mutex_destroy(&priv->mutex);
}
```

## 5. 获取硬件资源

```c
static int sensor_get_resources(struct sensor_priv *priv)
{
    struct device *dev = &priv->client->dev;
    
    /* 获取 MCLK */
    priv->mclk = devm_clk_get(dev, "xclk");  // 或 "mclk"
    if (IS_ERR(priv->mclk))
        return dev_err_probe(dev, PTR_ERR(priv->mclk),
                             "failed to get mclk\n");
    
    priv->mclk_freq = clk_get_rate(priv->mclk);
    
    /* 获取电源 */
    priv->supplies[0].supply = "avdd";   // 模拟电源 2.8V
    priv->supplies[1].supply = "dvdd";   // 数字核心 1.2V
    priv->supplies[2].supply = "dovdd";  // IO电源 1.8V
    
    ret = devm_regulator_bulk_get(dev, ARRAY_SIZE(priv->supplies),
                                  priv->supplies);
    if (ret)
        return dev_err_probe(dev, ret, "failed to get regulators\n");
    
    /* 获取 GPIO */
    priv->reset_gpio = devm_gpiod_get_optional(dev, "reset",
                                                GPIOD_OUT_HIGH);
    if (IS_ERR(priv->reset_gpio))
        return PTR_ERR(priv->reset_gpio);
    
    priv->pwdn_gpio = devm_gpiod_get_optional(dev, "powerdown",
                                               GPIOD_OUT_HIGH);
    if (IS_ERR(priv->pwdn_gpio))
        return PTR_ERR(priv->pwdn_gpio);
    
    return 0;
}
```

## 6. 电源控制

```c
static int sensor_power_on(struct sensor_priv *priv)
{
    struct device *dev = &priv->client->dev;
    int ret;
    
    /* Step 1: 使能电源（顺序很重要，参考 datasheet） */
    ret = regulator_bulk_enable(ARRAY_SIZE(priv->supplies),
                                priv->supplies);
    if (ret) {
        dev_err(dev, "failed to enable regulators\n");
        return ret;
    }
    usleep_range(1000, 1100);    // 等待电源稳定
    
    /* Step 2: 使能 MCLK */
    ret = clk_prepare_enable(priv->mclk);
    if (ret) {
        dev_err(dev, "failed to enable mclk\n");
        goto err_reg;
    }
    usleep_range(1000, 1100);
    
    /* Step 3: 释放复位（Active Low → 拉高） */
    gpiod_set_value_cansleep(priv->reset_gpio, 0);
    usleep_range(5000, 6000);    // 等待 Sensor 初始化
    
    /* Step 4: 释放 Power Down */
    gpiod_set_value_cansleep(priv->pwdn_gpio, 0);
    usleep_range(5000, 6000);
    
    return 0;

err_reg:
    regulator_bulk_disable(ARRAY_SIZE(priv->supplies),
                           priv->supplies);
    return ret;
}

static void sensor_power_off(struct sensor_priv *priv)
{
    /* 下电顺序与上电相反 */
    gpiod_set_value_cansleep(priv->pwdn_gpio, 1);
    gpiod_set_value_cansleep(priv->reset_gpio, 1);
    clk_disable_unprepare(priv->mclk);
    regulator_bulk_disable(ARRAY_SIZE(priv->supplies),
                           priv->supplies);
}
```

## 7. Module 注册

```c
static const struct of_device_id sensor_of_match[] = {
    { .compatible = "sony,imx586" },
    { /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, sensor_of_match);

static const struct i2c_device_id sensor_id[] = {
    { "imx586", 0 },
    { /* sentinel */ }
};
MODULE_DEVICE_TABLE(i2c, sensor_id);

static const struct dev_pm_ops sensor_pm_ops = {
    SET_RUNTIME_PM_OPS(sensor_runtime_suspend,
                       sensor_runtime_resume, NULL)
};

static struct i2c_driver sensor_driver = {
    .driver = {
        .name = "imx586",
        .pm = &sensor_pm_ops,
        .of_match_table = sensor_of_match,
    },
    .probe = sensor_probe,
    .remove = sensor_remove,
    .id_table = sensor_id,
};

module_i2c_driver(sensor_driver);

MODULE_AUTHOR("Your Name");
MODULE_DESCRIPTION("Sony IMX586 Camera Sensor Driver");
MODULE_LICENSE("GPL");
```

## 8. 内核源码中的参考驱动

以下是 Linux 内核 `drivers/media/i2c/` 目录下值得参考的 Sensor 驱动：

| 驱动文件 | Sensor | 说明 |
|---------|--------|------|
| `imx219.c` | Sony IMX219 | 树莓派常用，代码简洁规范 |
| `imx290.c` | Sony IMX290 | 星光级 Sensor |
| `imx335.c` | Sony IMX335 | 5MP ISP Sensor |
| `imx477.c` | Sony IMX477 | 树莓派 HQ Camera |
| `ov5640.c` | OV5640 | 经典 Sensor，功能完整 |
| `ov5670.c` | OV5670 | 代码结构清晰 |
| `ov8856.c` | OV8856 | 8MP，笔记本常用 |
| `ov13b10.c` | OV13B10 | 13MP，较新代码风格 |
| `gc08a3.c` | GC08A3 | 格科微 8MP |
| `hi846.c` | Hi846 | Hynix 8MP |

> **建议**：初学者从 `imx219.c` 或 `ov13b10.c` 开始阅读，代码量适中，结构清晰。
