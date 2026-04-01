# Camera 接口协议

## 1. MIPI CSI-2（Camera Serial Interface 2）

MIPI CSI-2 是目前 Camera 数据传输的主流接口协议，由 MIPI 联盟制定。

### 1.1 基本架构

```
┌──────────────┐     MIPI CSI-2      ┌──────────────┐
│   Camera     │    D-PHY / C-PHY    │     SoC      │
│   Sensor     │                     │              │
│              │   CLK+/CLK-  ─────► │              │
│  (Transmitter│   Data0+/Data0- ──► │  (Receiver)  │
│    / TX)     │   Data1+/Data1- ──► │    / RX)     │
│              │   Data2+/Data2- ──► │              │
│              │   Data3+/Data3- ──► │              │
└──────────────┘                     └──────────────┘
```

### 1.2 协议分层

```
┌─────────────────────────────┐
│     Application Layer       │  ← 图像数据、元数据
├─────────────────────────────┤
│     Protocol Layer          │  ← 包头、包尾、数据类型、虚拟通道
│  (Packet Header/Footer)     │
├─────────────────────────────┤
│     Lane Management Layer   │  ← 多 Lane 分发与合并
├─────────────────────────────┤
│     PHY Layer               │  ← 物理层（D-PHY / C-PHY）
│  (Differential Signaling)   │
└─────────────────────────────┘
```

### 1.3 D-PHY vs C-PHY

| 特性 | D-PHY | C-PHY |
|------|-------|-------|
| 信号线 | 每 Lane 2 根（差分对） | 每 Lane 3 根（三线组） |
| 编码 | 差分 NRZ | 三线差分，Wire-state 编码 |
| 每 Lane 带宽 | 最高 4.5 Gbps (v2.5) | 最高 6.0 Gsps (v2.0) |
| 每 Lane 有效数据率 | 4.5 Gbps | ~10.6 Gbps |
| 引脚效率 | 2.25 Gbps/pin | ~3.5 Gbps/pin |
| 时钟 | 独立时钟 Lane | 嵌入时钟（无需独立时钟线） |

### 1.4 数据包格式

#### 短包（Short Packet）—— 32 bit
```
┌──────────┬───────────┬────────────┬─────┐
│ Data ID  │ Data Field│   ECC      │     │
│ (8 bit)  │ (16 bit)  │  (8 bit)   │     │
│ VC + DT  │           │            │     │
└──────────┴───────────┴────────────┴─────┘
```
- 用于帧开始（FS）、帧结束（FE）、行开始（LS）、行结束（LE）

#### 长包（Long Packet）—— 可变长度
```
┌──────────────┬──────────────────────────┬──────────┐
│ Packet Header│       Payload            │ Packet   │
│   (32 bit)   │   (可变长度, 图像数据)    │ Footer   │
│  DI+WC+ECC   │                          │(16b CRC) │
└──────────────┴──────────────────────────┴──────────┘
```
- 用于传输实际图像数据

### 1.5 虚拟通道（Virtual Channel）

- CSI-2 支持最多 4 个虚拟通道（VC0 ~ VC3）
- 可以在同一物理链路上传输多路独立数据流
- 典型应用：
  - HDR 场景下长/短曝光分 VC 传输
  - 同一 Sensor 输出不同分辨率数据流
  - 多 Sensor 共享数据链路

### 1.6 数据类型（Data Type）

| Data Type | 值 | 说明 |
|-----------|-----|------|
| RAW8 | 0x2A | 8bit RAW 数据 |
| RAW10 | 0x2B | 10bit RAW 数据（最常用） |
| RAW12 | 0x2C | 12bit RAW 数据 |
| RAW14 | 0x2D | 14bit RAW 数据 |
| RGB888 | 0x24 | 24bit RGB |
| YUV422-8 | 0x1E | YUV422 8bit |
| YUV420-8 | 0x18 | YUV420 8bit |

### 1.7 时序

```
             ┌─── Frame Start (FS, 短包)
             │
             ↓
  FS → [Line 1 数据(长包)] → [Line 2 数据(长包)] → ... → [Line N 数据(长包)] → FE
             │                                                                  │
             │              Blanking Period                                      │
             │◄────────────── Frame Period ─────────────────────────────────────►│
                                                                          ↑
                                                           Frame End (FE, 短包)
```

- **LP（Low Power）状态**：低功耗模式，用于 blanking 期间
- **HS（High Speed）状态**：高速模式，用于数据传输

## 2. I2C 接口

### 2.1 基本特性

- **用途**：配置 Sensor 寄存器（控制通道）
- **速率**：标准模式 100kHz，快速模式 400kHz，高速模式可达 3.4MHz
- **信号线**：SDA（数据）+ SCL（时钟），开漏输出 + 上拉电阻
- **地址**：7bit 或 10bit 设备地址

### 2.2 Sensor I2C 通信格式

#### 写操作（8bit 寄存器地址 + 8bit 数据）
```
START → [Slave Addr + W] → ACK → [Reg Addr] → ACK → [Data] → ACK → STOP
```

#### 写操作（16bit 寄存器地址 + 8bit 数据，常见于高端 Sensor）
```
START → [Slave Addr + W] → ACK → [Reg Addr High] → ACK → [Reg Addr Low] → ACK → [Data] → ACK → STOP
```

#### 读操作（16bit 寄存器地址 + 8bit 数据）
```
START → [Slave Addr + W] → ACK → [Reg Addr H] → ACK → [Reg Addr L] → ACK →
RESTART → [Slave Addr + R] → ACK → [Data] → NACK → STOP
```

### 2.3 典型 Sensor I2C 地址

| Sensor | 写地址 (8bit) | 读地址 (8bit) | 7bit 地址 |
|--------|-------------|-------------|----------|
| IMX586 | 0x34 | 0x35 | 0x1A |
| OV13B10 | 0x20 | 0x21 | 0x10 |
| S5KGN2 | 0x20 | 0x21 | 0x10 |
| GC08A3 | 0x6E | 0x6F | 0x37 |

> 注意：部分 Sensor 支持通过硬件引脚（SID）切换 I2C 地址，用于同平台多 Camera 场景。

## 3. MCLK（Master Clock）

### 3.1 基本概念

- **功能**：由 SoC 提供给 Sensor 的参考时钟
- **典型频率**：6MHz、12MHz、19.2MHz、24MHz、26MHz
- **要求**：
  - 时钟精度和稳定性直接影响 Sensor 输出帧率
  - 抖动（Jitter）要控制在 Sensor 规格范围内
  - 通常由 SoC 的 Camera Clock Generator 或 PLL 生成

### 3.2 时钟与帧率的关系

```
Sensor 内部 PLL 框图：

MCLK → [Pre-divider] → [PLL] → [Post-divider] → Pixel Clock
  │                                                    │
  │    MCLK × PLL_multiplier                          │
  │    ─────────────────────── = Pixel Clock           │
  │    Pre_div × Post_div                              │
  │                                                    │
  └── Frame Rate = Pixel Clock / (HTS × VTS)          │
                                                       │
      HTS = Line Length (水平总像素，含 blanking)       │
      VTS = Frame Length (垂直总行数，含 blanking)      │
```

## 4. GPIO 控制信号

### 4.1 Reset（XCLR / RST_N）

- **功能**：硬件复位 Sensor
- **电平**：通常低电平有效（Active Low）
- **使用**：上电后释放复位，下电前拉低

### 4.2 Power Down / Standby（PWDN / STBY）

- **功能**：使 Sensor 进入低功耗模式
- **电平**：通常高电平有效
- **使用**：不使用 Camera 时拉高以省电

### 4.3 SID（Slave ID Select）

- **功能**：选择 I2C 地址
- **电平**：高/低对应不同 I2C 地址
- **使用**：多 Camera 共用 I2C 总线时区分设备

## 5. 其他接口

### 5.1 SPI 接口
- 部分 Sensor 支持 SPI 作为控制接口（替代 I2C）
- 速率比 I2C 高，适合大批量寄存器配置
- 较少使用

### 5.2 MIPI CSI-3 / CSI-A
- 更新一代的 Camera 接口标准
- 支持更高带宽和更灵活的拓扑
- 目前尚未大规模普及

### 5.3 并行接口（Parallel Interface）
- 传统 Camera 接口，使用 8/10/12 根数据线 + 同步信号
- 信号：D[0:N]、PCLK、HSYNC、VSYNC
- 已逐步被 MIPI CSI 取代，但在低成本方案中仍有使用

```
并行接口信号：
PCLK   ─┐┌─┐┌─┐┌─┐┌─┐┌─
         └┘ └┘ └┘ └┘ └┘

VSYNC  ──┐     ┌──────────  帧同步
          └─────┘

HSYNC  ─┐ ┌─┐ ┌─┐ ┌──────  行同步
         └─┘ └─┘ └─┘

DATA   ═╤═╤═╤═╤═╤═╤═══════  像素数据
```

## 6. 带宽计算

### 6.1 像素数据率计算公式

```
数据率 (bps) = 宽 × 高 × 位深 × 帧率 × (1 + blanking开销)

示例：1080P 30fps RAW10
= 1920 × 1080 × 10 × 30 × 1.1（约10% blanking开销）
= 684,288,000 bps ≈ 684 Mbps

所需 Lane 数（D-PHY 2.0, 每 Lane 2.5Gbps）：
684 / 2500 ≈ 0.27 → 1 Lane 即可
```

### 6.2 典型配置参考

| 分辨率 | 帧率 | 位深 | 数据率 | 建议 Lane |
|--------|------|------|--------|----------|
| 1080P | 30fps | RAW10 | ~684Mbps | 1-2 Lane |
| 4K | 30fps | RAW10 | ~2.7Gbps | 2-4 Lane |
| 12MP | 30fps | RAW10 | ~3.96Gbps | 4 Lane |
| 48MP | 30fps | RAW10 | ~15.8Gbps | 4 Lane C-PHY |
| 108MP | 15fps | RAW10 | ~17.8Gbps | 4 Lane C-PHY |
