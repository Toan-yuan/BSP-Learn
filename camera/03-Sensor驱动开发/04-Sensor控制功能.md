# Sensor 控制功能

## 1. 曝光控制（Exposure）

### 1.1 曝光原理

曝光时间决定了每个像素接收光线的时长：

```
     ←── 1 帧 (VTS 行) ──→

行 0  ████████████████████████    ← 曝光时间 = exposure_lines × line_time
行 1  ████████████████████████
行 2  ████████████████████████
...
行 N  ████████████████████████    ← 实际曝光行数（Exposure Lines）
行 N+1 ──────────────────────    ← 消隐期
...
行 VTS ──────────────────────

曝光时间(s) = Exposure Lines × Line Time
Line Time = HTS / PCLK

约束: Exposure Lines ≤ VTS - Margin
（Margin 通常为 4~8 行，取决于 Sensor）
```

### 1.2 曝光寄存器设置

```c
/* OV 系列典型实现（20bit 曝光，高 4bit 为小数） */
#define REG_EXPOSURE_H    0x3500  // [19:16]
#define REG_EXPOSURE_M    0x3501  // [15:8]
#define REG_EXPOSURE_L    0x3502  // [7:0]（低4bit 为小数部分）

static int sensor_set_exposure(struct sensor_priv *priv, u32 exposure)
{
    int ret;
    u32 val = exposure << 4;  // 低4bit 小数部分设为0
    
    ret = sensor_write_reg(priv, REG_EXPOSURE_H, (val >> 16) & 0x0F);
    ret |= sensor_write_reg(priv, REG_EXPOSURE_M, (val >> 8) & 0xFF);
    ret |= sensor_write_reg(priv, REG_EXPOSURE_L, val & 0xFF);
    
    return ret;
}

/* Sony IMX 系列（16bit 曝光行数，使用 Group Hold） */
#define REG_COARSE_INTEG_TIME_H  0x0202
#define REG_COARSE_INTEG_TIME_L  0x0203

static int imx_set_exposure(struct sensor_priv *priv, u32 exposure)
{
    /* 使用 Group Hold 确保多个寄存器同帧生效 */
    sensor_write_reg(priv, 0x0104, 0x01);  // GROUP_HOLD_ON
    
    sensor_write_reg(priv, REG_COARSE_INTEG_TIME_H, (exposure >> 8) & 0xFF);
    sensor_write_reg(priv, REG_COARSE_INTEG_TIME_L, exposure & 0xFF);
    
    sensor_write_reg(priv, 0x0104, 0x00);  // GROUP_HOLD_OFF
    
    return 0;
}
```

### 1.3 V4L2 曝光控制项注册

```c
/* 曝光范围: [1, VTS - margin] */
#define EXPOSURE_MARGIN  8

priv->exposure = v4l2_ctrl_new_std(
    &priv->ctrl_handler,
    &sensor_ctrl_ops,
    V4L2_CID_EXPOSURE,
    1,                                              // min
    priv->cur_mode->vts_def - EXPOSURE_MARGIN,      // max
    1,                                              // step
    priv->cur_mode->vts_def - EXPOSURE_MARGIN       // default
);
```

## 2. 增益控制（Gain）

### 2.1 增益类型

| 类型 | 说明 | V4L2 CID |
|------|------|----------|
| **模拟增益 (Analog Gain)** | Sensor ADC 前的信号放大，噪声引入少 | V4L2_CID_ANALOGUE_GAIN |
| **数字增益 (Digital Gain)** | ADC 后的数字乘法，会放大噪声 | V4L2_CID_DIGITAL_GAIN |

### 2.2 增益计算

不同厂商的增益计算方式差异较大：

#### OV 系列（典型）
```
Real Gain = reg_val / 16

reg_val:  0x10 → 1x
          0x20 → 2x
          0x40 → 4x
          0x78 → 7.5x (最大)

寄存器格式: [6:4] 整数部分, [3:0] 小数部分（1/16精度）
```

#### Sony IMX 系列（对数增益）
```
Gain (dB) = reg_val × 0.3

reg_val:  0   → 0 dB  (1x)
          20  → 6 dB  (2x)
          40  → 12 dB (4x)
          80  → 24 dB (16x)

Real Gain = 10^(reg_val × 0.3 / 20)
```

#### Samsung 系列
```
Gain = reg_val / 32

reg_val:  0x0020 → 1x
          0x0040 → 2x
          0x0080 → 4x
```

### 2.3 增益寄存器设置

```c
/* OV 系列模拟增益 */
#define REG_GAIN_H  0x3508
#define REG_GAIN_L  0x3509

static int sensor_set_gain(struct sensor_priv *priv, u32 gain)
{
    int ret;
    
    ret = sensor_write_reg(priv, REG_GAIN_H, (gain >> 8) & 0x07);
    ret |= sensor_write_reg(priv, REG_GAIN_L, gain & 0xFF);
    
    return ret;
}

/* IMX 系列模拟增益 */
#define REG_ANA_GAIN_H  0x0204
#define REG_ANA_GAIN_L  0x0205

static int imx_set_gain(struct sensor_priv *priv, u32 gain)
{
    sensor_write_reg(priv, 0x0104, 0x01);  // Group Hold
    sensor_write_reg(priv, REG_ANA_GAIN_H, (gain >> 8) & 0x03);
    sensor_write_reg(priv, REG_ANA_GAIN_L, gain & 0xFF);
    sensor_write_reg(priv, 0x0104, 0x00);
    return 0;
}
```

## 3. 图像翻转（Flip/Mirror）

### 3.1 翻转类型

```
原始图像：        水平翻转(Mirror):   垂直翻转(Flip):    水平+垂直:
┌───────┐         ┌───────┐         ┌───────┐         ┌───────┐
│ 1 2 3 │         │ 3 2 1 │         │ 7 8 9 │         │ 9 8 7 │
│ 4 5 6 │         │ 6 5 4 │         │ 4 5 6 │         │ 6 5 4 │
│ 7 8 9 │         │ 9 8 7 │         │ 1 2 3 │         │ 3 2 1 │
└───────┘         └───────┘         └───────┘         └───────┘
```

### 3.2 Bayer 顺序变化

**注意**：翻转操作会改变 Bayer 阵列的排列顺序！

```
原始 RGGB:       水平翻转后 GRBG:    垂直翻转后 GBRG:   H+V翻转后 BGGR:
R G R G          G R G R           G B G B           B G B G
G B G B          B G B G           R G R G           G R G R

翻转后必须更新 V4L2 输出的 media bus format！
```

### 3.3 实现示例

```c
/* OV 系列翻转寄存器 (0x3820/0x3821) */
#define REG_TIMING_TC_REG20  0x3820
#define REG_TIMING_TC_REG21  0x3821
#define SENSOR_MIRROR_BIT    BIT(1)
#define SENSOR_FLIP_BIT      BIT(1)

static int sensor_set_hflip(struct sensor_priv *priv, int enable)
{
    return sensor_update_reg(priv, REG_TIMING_TC_REG21,
                             SENSOR_MIRROR_BIT,
                             enable ? SENSOR_MIRROR_BIT : 0);
}

static int sensor_set_vflip(struct sensor_priv *priv, int enable)
{
    return sensor_update_reg(priv, REG_TIMING_TC_REG20,
                             SENSOR_FLIP_BIT,
                             enable ? SENSOR_FLIP_BIT : 0);
}

/* 根据翻转状态返回正确的 Bayer 格式 */
static u32 sensor_get_format_code(struct sensor_priv *priv)
{
    static const u32 codes[2][2] = {
        /* VFLIP=0 */
        { MEDIA_BUS_FMT_SRGGB10_1X10, MEDIA_BUS_FMT_SGRBG10_1X10 },
        /* VFLIP=1 */
        { MEDIA_BUS_FMT_SGBRG10_1X10, MEDIA_BUS_FMT_SBGGR10_1X10 },
    };
    
    int vflip = priv->vflip->val;
    int hflip = priv->hflip->val;
    
    return codes[vflip][hflip];
}
```

## 4. 测试图案（Test Pattern）

### 4.1 常见测试图案

```
┌──────────┐  ┌──────────┐  ┌──────────┐  ┌──────────┐
│ 纯色     │  │ 彩条     │  │ 渐变     │  │ 棋盘     │
│ (Solid)  │  │ (Color   │  │ (Fade)   │  │ (Checker)│
│          │  │  Bar)    │  │          │  │ ▓░▓░▓░   │
│ ████████ │  │ █▓▒░█▓▒░│  │ █▓▒░     │  │ ░▓░▓░▓   │
└──────────┘  └──────────┘  └──────────┘  └──────────┘
```

### 4.2 实现

```c
static const char * const test_pattern_menu[] = {
    "Disabled",
    "Color Bar",
    "Color Bar FADE",
    "Random Data",
    "Black Image",
    "White Image",
};

#define REG_TEST_PATTERN  0x5080  // OV 系列

static int sensor_set_test_pattern(struct sensor_priv *priv, int pattern)
{
    if (pattern)
        return sensor_write_reg(priv, REG_TEST_PATTERN, 0x80 | (pattern - 1));
    else
        return sensor_write_reg(priv, REG_TEST_PATTERN, 0x00);
}

/* 注册 */
v4l2_ctrl_new_std_menu_items(&priv->ctrl_handler, &sensor_ctrl_ops,
                              V4L2_CID_TEST_PATTERN,
                              ARRAY_SIZE(test_pattern_menu) - 1,
                              0, 0, test_pattern_menu);
```

> **测试图案是 Bring Up 中最重要的调试工具之一**：即使 MIPI 物理链路或时序有问题，只要 I2C 正常，就可以通过测试图案确认 Sensor 是否在正常输出数据。

## 5. 白平衡增益（WB Gain）

```c
/* 数字白平衡增益（部分 Sensor 支持） */
#define REG_WB_R_GAIN_H   0x5180
#define REG_WB_R_GAIN_L   0x5181
#define REG_WB_G_GAIN_H   0x5182
#define REG_WB_G_GAIN_L   0x5183
#define REG_WB_B_GAIN_H   0x5184
#define REG_WB_B_GAIN_L   0x5185

static int sensor_set_wb_gain(struct sensor_priv *priv,
                               u16 r_gain, u16 g_gain, u16 b_gain)
{
    sensor_write_reg(priv, REG_WB_R_GAIN_H, r_gain >> 8);
    sensor_write_reg(priv, REG_WB_R_GAIN_L, r_gain & 0xFF);
    sensor_write_reg(priv, REG_WB_G_GAIN_H, g_gain >> 8);
    sensor_write_reg(priv, REG_WB_G_GAIN_L, g_gain & 0xFF);
    sensor_write_reg(priv, REG_WB_B_GAIN_H, b_gain >> 8);
    sensor_write_reg(priv, REG_WB_B_GAIN_L, b_gain & 0xFF);
    return 0;
}
```

## 6. Group Hold（组保持）

### 6.1 概念

Group Hold 机制确保多个寄存器修改在同一帧内同时生效，避免出现曝光和增益不匹配导致的闪烁：

```
不使用 Group Hold:                使用 Group Hold:
帧 N:  曝光=旧值, 增益=旧值      帧 N:  曝光=旧值, 增益=旧值
        ↓ 写入曝光                        ↓ GROUP_HOLD_ON
帧 N+1: 曝光=新值, 增益=旧值 ←闪烁!       ↓ 写入曝光
        ↓ 写入增益                        ↓ 写入增益
帧 N+2: 曝光=新值, 增益=新值              ↓ GROUP_HOLD_OFF
                                   帧 N+1: 曝光=新值, 增益=新值 ← 无闪烁
```

### 6.2 实现

```c
static int sensor_update_exposure_and_gain(struct sensor_priv *priv,
                                           u32 exposure, u32 gain)
{
    /* 启用 Group Hold */
    sensor_write_reg(priv, REG_GROUP_HOLD, 0x01);
    
    /* 写入曝光 */
    sensor_set_exposure(priv, exposure);
    
    /* 写入增益 */
    sensor_set_gain(priv, gain);
    
    /* 释放 Group Hold，在下一帧同时生效 */
    sensor_write_reg(priv, REG_GROUP_HOLD, 0x00);
    
    return 0;
}
```

## 7. 嵌入数据（Embedded Data）

部分高端 Sensor 支持在图像数据帧中嵌入元数据：

```
┌─────────────────────────────────┐
│  Embedded Data Lines (2-4行)    │  ← 包含曝光/增益/温度等元数据
├─────────────────────────────────┤
│                                 │
│       Active Image Data         │  ← 实际图像数据
│       (Width × Height)          │
│                                 │
├─────────────────────────────────┤
│  Embedded Data Lines (可选)     │  ← 帧尾元数据
└─────────────────────────────────┘
```

嵌入数据的用途：
- 确认实际生效的曝光/增益值
- 读取 Sensor 温度
- 获取帧计数器
- 用于 3A 算法精确控制
