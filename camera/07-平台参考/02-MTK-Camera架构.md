# MTK Camera 架构

## 1. 整体架构概览

MediaTek 平台的 Camera 系统同样分为用户空间和内核空间。

```
┌─────────────────────────────────────────────────────────┐
│                     用户空间                             │
│                                                          │
│  ┌──────────────────────────────────────────────┐       │
│  │            Android Camera Framework           │       │
│  │  Camera2 API → CameraService → Camera HAL    │       │
│  └───────────────────────┬──────────────────────┘       │
│                          │                               │
│  ┌───────────────────────▼──────────────────────┐       │
│  │          MTK Camera HAL3 / MTKCAM             │       │
│  │                                               │       │
│  │  ┌──────────┐  ┌──────────┐  ┌────────────┐ │       │
│  │  │ Pipeline │  │  3A HAL  │  │  ISP HAL   │ │       │
│  │  │ Model    │  │          │  │  (Tuning)  │ │       │
│  │  └──────────┘  └──────────┘  └────────────┘ │       │
│  └───────────────────────┬──────────────────────┘       │
│                          │                               │
├──────────────────────────┼──────────────────────────────┤
│                     内核空间                             │
│                          │                               │
│  ┌───────────────────────▼──────────────────────┐       │
│  │               imgsensor driver                │       │
│  │  (Sensor 驱动框架，管理所有 Sensor)            │       │
│  └───────────────────────┬──────────────────────┘       │
│                          │                               │
│  ┌───────────────────────▼──────────────────────┐       │
│  │                ISP Driver                     │       │
│  │  ┌──────────┐  ┌──────────┐  ┌────────────┐ │       │
│  │  │ SENINF   │  │ CAM (RAW)│  │ DIP/MDP    │ │       │
│  │  │ (CSI RX) │  │ (ISP P1) │  │ (ISP P2)   │ │       │
│  │  └──────────┘  └──────────┘  └────────────┘ │       │
│  └──────────────────────────────────────────────┘       │
└─────────────────────────────────────────────────────────┘
```

## 2. 关键硬件模块

### 2.1 SENINF（Sensor Interface）

- MIPI CSI-2 接收器
- 支持多路 CSI 输入
- 负责数据解包和分发

### 2.2 CAM（ISP P1 - Pass 1）

- ISP 第一阶段（实时处理）
- 功能：OB（黑电平）、BPC（坏点校正）、LSC、AWB 统计等
- 输出 RAW 或半处理数据
- 产生 3A 统计信息

### 2.3 DIP（Digital Image Processing）/ MDP

- ISP 第二阶段（离线处理）
- 功能：NR、Sharpening、Tone Mapping、Resize 等
- 可对 P1 输出数据进行更精细的处理

### 2.4 MRAW（Mini RAW）

- 部分平台独有
- 用于辅助数据流（如 PD data）

## 3. MTK Sensor 驱动结构

### 3.1 驱动目录结构

```
vendor/mediatek/proprietary/custom/
├── mtXXXX/                           # 平台代号
│   └── hal/
│       └── imgsensor/                # Sensor 配置
│           └── ver1/
│               └── imgsensor_custom_config.h

drivers/misc/mediatek/imgsensor/
├── src/
│   ├── common/v1_1/                  # 公共框架
│   │   ├── imgsensor.c               # Sensor 驱动核心
│   │   ├── imgsensor_hw.c            # 硬件控制
│   │   └── imgsensor_i2c.c           # I2C 操作
│   └── mt6xxx/                       # 平台相关
│       └── camera_hw/
│           └── imgsensor_cfg_table.c  # Sensor 配置表
└── inc/                              # 头文件
    └── kd_imgsensor.h
```

### 3.2 Sensor 驱动文件

```
drivers/misc/mediatek/imgsensor/src/common/v1_1/
└── ov13b10_mipi_raw/                 # 以 Sensor 命名
    ├── ov13b10mipiraw_Sensor.c       # 主驱动文件
    ├── ov13b10mipiraw_Sensor.h       # 头文件
    └── ov13b10_setting.h             # 寄存器设置
```

### 3.3 MTK Sensor 驱动接口

MTK 有自己的 Sensor 驱动框架，与上游 V4L2 有所不同：

```c
/* MTK Sensor 操作集 */
static struct SENSOR_FUNCTION_STRUCT sensor_func = {
    .SensorOpen = open,              // 打开 Sensor
    .SensorGetInfo = get_info,       // 获取 Sensor 信息
    .SensorGetResolution = get_resolution, // 获取分辨率
    .SensorFeatureControl = feature_control, // 功能控制
    .SensorControl = control,        // 模式控制
    .SensorClose = close,            // 关闭 Sensor
};

/* feature_control 是核心接口，处理各种控制命令 */
static kal_uint32 feature_control(
    MSDK_SENSOR_FEATURE_ENUM FeatureId,
    MUINT8 *pFeaturePara,
    MUINT32 *pFeatureParaLen)
{
    switch (FeatureId) {
    case SENSOR_FEATURE_GET_PERIOD:
        // 获取 HTS/VTS
        break;
    case SENSOR_FEATURE_SET_SHUTTER:
        // 设置曝光
        break;
    case SENSOR_FEATURE_SET_GAIN:
        // 设置增益
        break;
    case SENSOR_FEATURE_SET_VIDEO_MODE:
        // 设置视频模式
        break;
    // ...
    }
}
```

## 4. MTK Bring Up 流程

### 4.1 步骤

```
1. 添加 Sensor 驱动源文件
   → drivers/misc/mediatek/imgsensor/src/common/v1_1/xxx_sensor/

2. 注册到 Sensor 配置表
   → imgsensor_cfg_table.c 中添加 Sensor 条目

3. 配置 DTS
   → Sensor 电源、GPIO、MCLK 等

4. 配置 Sensor 列表
   → custom/mtXXXX/hal/imgsensor/ 中配置

5. 编译验证
   → 先验证 I2C 通信
   → 再验证出图

6. ISP Tuning（调优）
   → 使用 MTK ISP Tuning Tool
```

### 4.2 DTS 配置示例

```dts
/* MTK 平台 Camera DTS 配置 */
&i2c2 {
    camera_main: camera_main {
        compatible = "mediatek,camera_main";
        reg = <0x10>;
        
        /* 电源控制使用 MTK 特有的 pinctrl */
        pinctrl-names = "cam_default", "cam_on", "cam_off";
        pinctrl-0 = <&camera_pins_default>;
        pinctrl-1 = <&camera_pins_on>;
        pinctrl-2 = <&camera_pins_off>;
        
        /* 或使用 regulator */
        vcama-supply = <&mt_pmic_vcama1_ldo_reg>;
        vcamd-supply = <&mt_pmic_vcamd_ldo_reg>;
        vcamio-supply = <&mt_pmic_vcamio_ldo_reg>;
        
        /* MCLK */
        clocks = <&topckgen CLK_TOP_CAMTG_SEL>;
        clock-names = "cam_mclk";
        
        /* Sensor 配置 */
        cam-sensor-id = <0>;
        sensor-position = <0>;  /* 0:后摄 1:前摄 */
    };
};
```

## 5. 常用调试

```bash
# Sensor 状态
cat /proc/driver/imgsensor

# ISP 调试信息
cat /proc/driver/isp_debug

# Camera 日志 (Android)
adb logcat -s mtk_cam imgsensor ISP_MGR

# Sensor I2C 调试
echo "sensor_id 0x560d" > /proc/driver/imgsensor
cat /proc/driver/imgsensor
```
