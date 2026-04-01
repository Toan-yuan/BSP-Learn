# Bring Up 准备工作

## 1. 什么是 Camera Bring Up

Camera Bring Up 是指在新硬件平台上首次点亮 Camera 模组，使其能够正常出图的过程。这是 Camera 驱动开发中最关键也最具挑战性的工作之一。

### Bring Up 整体流程概览

```
┌─────────────────────────────────────────────────────────┐
│                Camera Bring Up 流程                      │
│                                                          │
│  1. 准备工作 ──► 2. 硬件确认 ──► 3. DTS 配置             │
│                                      │                   │
│  4. 驱动适配 ◄──────────────────────┘                   │
│       │                                                  │
│  5. I2C 通信验证 ──► 6. MIPI 链路验证 ──► 7. 出图验证   │
│                                                │         │
│  8. 功能完善 ◄─────────────────────────────────┘        │
│       │                                                  │
│  9. 稳定性测试 ──► 10. 性能优化 ──► Done                │
└─────────────────────────────────────────────────────────┘
```

## 2. 资料收集

### 2.1 必需资料清单

| 资料 | 来源 | 用途 |
|------|------|------|
| **Sensor Datasheet** | Sensor 厂商 | 寄存器定义、时序要求、电气参数 |
| **Sensor 初始化序列** | Sensor FAE | 各分辨率/帧率的寄存器配置 |
| **模组规格书** | 模组厂 | 模组引脚定义、电源要求、FPC 接口 |
| **硬件原理图** | 硬件工程师 | Camera 接口电路、电源设计、GPIO 分配 |
| **SoC 参考手册** | SoC 厂商 | CSI 控制器、MCLK、I2C 等资源 |
| **平台 BSP 代码** | SoC 厂商 | 参考驱动和 DTS 示例 |
| **Sensor 驱动参考** | 内核/厂商 | 已有的类似 Sensor 驱动代码 |
| **VCM Datasheet** | VCM 厂商 | 对焦马达参数（如有） |

### 2.2 Sensor 厂商提供的关键信息

```
从 Sensor FAE 获取以下信息：

1. Chip ID 寄存器地址和期望值
   例：Reg 0x300A = 0x56, Reg 0x300B = 0x48 → Chip ID = 0x5648

2. I2C 从设备地址
   例：7bit 地址 0x10，8bit 写地址 0x20，读地址 0x21

3. 上电时序要求
   例：IOVDD → AVDD → DVDD → MCLK → Reset（各间隔时间）

4. MCLK 频率要求
   例：24 MHz 或 19.2 MHz

5. 初始化寄存器列表
   例：全局初始化 + 各分辨率模式配置

6. MIPI 参数
   例：2 Lane / 4 Lane，每 Lane 速率，数据格式 RAW10
```

## 3. 硬件确认

### 3.1 原理图审查要点

```
审查要点 Checklist：

□ Camera 电源
  ├── AVDD (2.8V) 电源来源和控制方式（LDO/GPIO）
  ├── DVDD (1.05V/1.2V) 电源来源
  ├── IOVDD (1.8V) 电源来源
  └── AFVDD (2.8V) VCM 电源（如有）

□ MCLK 连接
  ├── SoC 的哪个 MCLK 输出连接到 Sensor
  └── 确认频率能力

□ I2C 连接
  ├── 使用的 I2C 总线编号
  ├── 上拉电阻值（通常 2.2K~4.7KΩ）
  └── 总线上是否有其他设备

□ MIPI CSI 连接
  ├── 使用的 CSI 端口编号
  ├── Lane 数量（2 Lane / 4 Lane）
  ├── Lane 顺序（是否有 Lane Swap）
  └── Clock Lane 位置

□ GPIO 连接
  ├── Reset 引脚连接的 GPIO 编号
  ├── Power Down 引脚连接的 GPIO 编号
  └── SID（I2C 地址选择）引脚状态

□ FPC 连接器
  └── 引脚排列是否与模组匹配
```

### 3.2 硬件测试

```bash
# 在正式编写驱动前，先通过简单测试确认硬件连接正常

# 1. 检查 I2C 总线
i2cdetect -y <bus_number>
# 预期看到 Sensor 的 I2C 地址

# 2. 检查电源
cat /sys/class/regulator/*/name
cat /sys/class/regulator/*/microvolts

# 3. 检查 GPIO
cat /sys/kernel/debug/gpio
# 确认 reset/pwdn GPIO 状态

# 4. 检查 MCLK
cat /sys/kernel/debug/clk/clk_summary
# 确认 camera clock 是否可用
```

## 4. 开发环境搭建

### 4.1 内核编译环境

```bash
# 确保以下内核配置已开启
CONFIG_MEDIA_SUPPORT=y
CONFIG_MEDIA_CAMERA_SUPPORT=y
CONFIG_VIDEO_V4L2=y
CONFIG_VIDEO_V4L2_SUBDEV_API=y
CONFIG_MEDIA_CONTROLLER=y
CONFIG_I2C=y

# 对应平台的 CSI/ISP 驱动
# 例如 Rockchip:
CONFIG_VIDEO_ROCKCHIP_ISP1=y
CONFIG_PHY_ROCKCHIP_DPHY_RX0=y

# Sensor 驱动（如果已有的话）
CONFIG_VIDEO_IMX219=m   # 或 =y
```

### 4.2 调试工具准备

```bash
# 确保设备上安装以下工具

# V4L2 工具集
apt install v4l-utils    # 提供 v4l2-ctl, media-ctl
# 或交叉编译 v4l-utils

# I2C 工具
apt install i2c-tools    # 提供 i2cdetect, i2ctransfer, i2cget, i2cset

# 图像查看
apt install yavta        # V4L2 采集测试工具
# 或使用 GStreamer
```

## 5. 信息收集表（模板）

在开始 Bring Up 前，填写以下信息表：

```
==================== Camera Bring Up 信息表 ====================

项目名称：_________________
日期：_________________

【Sensor 信息】
Sensor 型号：_________________（如 OV13B10）
Chip ID：____________________（如 0x560D）
I2C 地址（7bit）：____________（如 0x10）
MIPI Lane 数：_______________（如 4 Lane）
MIPI 数据格式：______________（如 RAW10）
MCLK 频率：_________________（如 24 MHz）

【硬件连接】
I2C Bus 编号：_______________（如 i2c-4）
CSI Port：__________________（如 CSI-2 Port 0）
Reset GPIO：________________（如 GPIO3_A4, Active Low）
PWDN GPIO：_________________（如 GPIO3_A5, Active High）
MCLK Source：_______________（如 clk_cif_out）

【电源配置】
AVDD：_____V，来源：________（如 LDO5, GPIO 控制）
DVDD：_____V，来源：________
IOVDD：____V，来源：________
AFVDD：____V，来源：________（如适用）

【支持模式】
Mode 1：_____×_____ @_____fps（如 4208×3120 @30fps）
Mode 2：_____×_____ @_____fps（如 2104×1560 @60fps）
Mode 3：_____×_____ @_____fps（如 1920×1080 @60fps）

【对焦马达】（如适用）
VCM 型号：__________________
VCM I2C 地址：______________
VCM 行程范围：______________

=====================================================
```

## 6. 常见 Bring Up 难点预估

| 难点 | 可能的问题 | 预防措施 |
|------|-----------|---------|
| I2C 不通 | 电源未上、地址错误、总线硬件问题 | 先用 i2cdetect 确认 |
| MIPI 无数据 | Lane 配置错误、时钟不匹配 | 先开 test pattern |
| 图像花屏 | Bayer 格式不匹配、DMA 配置错误 | 检查数据格式和大小 |
| 图像偏色 | 白平衡/CCM 未配置 | 先使用灰色世界 AWB |
| 帧率异常 | PLL 配置错误 | 核对 MCLK 和 PLL 参数 |
| 启动崩溃 | DTS 配置错误 | 逐步验证 DTS 节点 |
