# Qualcomm Camera 架构

## 1. 整体架构概览

Qualcomm 平台的 Camera 系统分为用户空间和内核空间两大部分。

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
│  │              CamX / Chi-CDK                   │       │
│  │   ┌─────────┐  ┌───────────┐  ┌──────────┐  │       │
│  │   │ CamX    │  │  Chi-CDK  │  │  OEM     │  │       │
│  │   │ (Core)  │  │  (Custom  │  │  Nodes   │  │       │
│  │   │         │  │  Driver   │  │          │  │       │
│  │   │ Pipeline│  │  Kit)     │  │ 自定义   │  │       │
│  │   │ Manager │  │           │  │ 处理节点  │  │       │
│  │   └─────────┘  └───────────┘  └──────────┘  │       │
│  └───────────────────────┬──────────────────────┘       │
│                          │ ioctl / mmap                  │
├──────────────────────────┼──────────────────────────────┤
│                     内核空间                             │
│                          │                               │
│  ┌───────────────────────▼──────────────────────┐       │
│  │            Camera KMD (Kernel Mode Driver)    │       │
│  │                                               │       │
│  │  ┌────────┐ ┌──────┐ ┌──────┐ ┌──────────┐  │       │
│  │  │ CRM    │ │ IFE  │ │ BPS  │ │   IPE    │  │       │
│  │  │(Camera │ │      │ │      │ │          │  │       │
│  │  │Request │ │      │ │      │ │          │  │       │
│  │  │Manager)│ │      │ │      │ │          │  │       │
│  │  └────────┘ └──────┘ └──────┘ └──────────┘  │       │
│  │                                               │       │
│  │  ┌─────────┐ ┌────────┐ ┌──────────────┐    │       │
│  │  │ CSID    │ │ CSIPHY │ │ Sensor/      │    │       │
│  │  │         │ │        │ │ Actuator/    │    │       │
│  │  │         │ │        │ │ Flash Driver │    │       │
│  │  └─────────┘ └────────┘ └──────────────┘    │       │
│  └──────────────────────────────────────────────┘       │
└─────────────────────────────────────────────────────────┘
```

## 2. 关键硬件模块

### 2.1 CSIPHY（CSI Physical Layer）

- 接收 Sensor 通过 MIPI CSI-2 发出的数据
- 支持 D-PHY / C-PHY
- 负责物理层信号接收和时钟恢复

### 2.2 CSID（CSI Decoder）

- 解析 MIPI CSI-2 协议包
- 提取数据包和虚拟通道信息
- 输出解码后的像素数据给 IFE/SFE

### 2.3 IFE（Image Front End）

- ISP 前端实时处理
- 功能：BPC、BLC、LSC、Demosaic、Color Correction 等
- 输出：经过基本 ISP 处理的 YUV 数据
- 支持多路输出（Full/DS4/DS16 等下采样）

### 2.4 BPS（Bayer Processing Segment）

- 离线（offline）Bayer 处理
- 用于拍照场景的高质量 RAW 处理
- 功能类似 IFE 但支持更复杂的处理

### 2.5 IPE（Image Processing Engine）

- 后端图像处理
- 包含 NPS（Noise Processing Segment）和 PPS（Post Processing Segment）
- 功能：高级降噪（MFNR/MFSR）、锐化、色彩增强

### 2.6 SFE（Sensor Front End）- 新一代

- 替代部分 IFE 功能
- Fetch from memory 能力
- 更灵活的数据流管理

## 3. CamX / Chi-CDK 架构

### 3.1 CamX 核心

```
CamX Pipeline 示例（拍照）：

Sensor → CSIPHY → CSID → IFE → BPS → IPE → JPEG → Output
                            │
                            └── Stats (AE/AF/AWB)
                                    │
                                    ▼
                              3A Algorithm
```

### 3.2 Chi-CDK（Customizable Driver Kit）

- OEM 可自定义的 Camera Pipeline 框架
- 通过 XML 配置文件定义 Pipeline 拓扑
- 支持自定义 Node 插入 Pipeline

### 3.3 关键概念

| 概念 | 说明 |
|------|------|
| **Pipeline** | 数据处理流水线，由多个 Node 连接组成 |
| **Node** | 处理节点，如 Sensor、IFE、IPE 等 |
| **Port** | Node 的输入/输出端口 |
| **Link** | Port 之间的连接 |
| **UseCase** | 使用场景（预览/拍照/录像等）的 Pipeline 定义 |
| **Session** | 一次 Camera 会话 |
| **Request** | 一次帧处理请求 |

## 4. Qualcomm Sensor 驱动特点

### 4.1 驱动位置

```
# 内核 Sensor 驱动
kernel/msm-X.XX/drivers/media/platform/msm/camera/
├── cam_sensor_module/
│   ├── cam_sensor/          # Sensor 驱动
│   ├── cam_actuator/        # VCM 驱动
│   ├── cam_flash/           # 闪光灯驱动
│   ├── cam_eeprom/          # EEPROM 驱动
│   └── cam_ois/             # OIS 驱动
├── cam_isp/                 # ISP 驱动
│   ├── isp_hw_mgr/
│   ├── cam_ife_hw_mgr/
│   └── ...
└── cam_req_mgr/             # Request Manager
```

### 4.2 Sensor 配置方式

Qualcomm 平台的 Sensor 配置通常在用户空间通过 XML/JSON 描述：

```xml
<!-- sensor_config.xml 示例 -->
<SensorDriver>
  <SlaveInfo>
    <SlaveAddress>0x20</SlaveAddress>
    <I2CFrequencyMode>FAST</I2CFrequencyMode>
    <SensorID>0x560D</SensorID>
    <SensorIDRegAddress>0x300A</SensorIDRegAddress>
  </SlaveInfo>
  
  <PowerSequence>
    <PowerSetting>VANA 2800 0</PowerSetting>
    <PowerSetting>VDIG 1050 0</PowerSetting>
    <PowerSetting>VIO 1800 0</PowerSetting>
    <PowerSetting>MCLK 24000000 1</PowerSetting>
    <PowerSetting>RESET HIGH 5</PowerSetting>
  </PowerSequence>
  
  <ResolutionInfo>
    <Resolution>
      <OutputWidth>4208</OutputWidth>
      <OutputHeight>3120</OutputHeight>
      <FrameRate>30.0</FrameRate>
      <NumLanes>4</NumLanes>
      <OutputFormat>RAW10</OutputFormat>
    </Resolution>
  </ResolutionInfo>
</SensorDriver>
```

## 5. Qualcomm Bring Up 要点

```
1. 确认 DTSI 中 Camera 相关节点
   - cam_cci (Camera Control Interface, I2C)
   - csiphy
   - csid
   - ife
   - bps, ipe

2. 创建 Sensor 驱动 XML 配置
   - 或修改已有 Sensor 配置

3. 配置 chi-cdk usecase XML
   - 定义 Pipeline 拓扑

4. 编译用户空间 Camera 库
   - CamX / Chi-CDK

5. 验证流程
   - adb shell dumpsys media.camera
   - 使用 Camera App 或 CTS 测试
```

## 6. 常用调试命令

```bash
# 查看 Camera 设备列表
adb shell dumpsys media.camera

# Camera 日志
adb logcat -s CamX Chi Camera2 CameraService

# ISP 调试
adb shell cat /sys/kernel/debug/camera/ife*

# Sensor 调试
adb shell cat /sys/kernel/debug/camera/sensor*

# 抓取 Camera trace
adb shell "echo 1 > /d/tracing/events/camera/enable"
```
