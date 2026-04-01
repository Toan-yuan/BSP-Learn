# Audio 驱动知识库

## 概述

本知识库系统性地涵盖 Linux 内核音频驱动开发的完整知识体系，从硬件基础到驱动框架，从 Codec 驱动编写到音频 BringUp 全流程，适合嵌入式 Linux 音频驱动工程师学习和参考。

## 目录结构

```
audio/
├── README.md                              ← 本文件
│
├── 01-基础知识/
│   ├── 01-音频硬件架构.md                  # 音频子系统硬件组成
│   ├── 02-音频信号基础.md                  # 模拟/数字音频、采样、量化
│   └── 03-音频接口协议.md                  # I2S/PCM/TDM/PDM/SoundWire
│
├── 02-驱动框架/
│   ├── 01-ALSA框架详解.md                  # ALSA 核心架构与设备模型
│   ├── 02-ASoC框架详解.md                  # ASoC 三层架构设计
│   └── 03-音频控件与DAPM.md                # Kcontrol、DAPM 电源管理
│
├── 03-Codec驱动开发/
│   ├── 01-Codec驱动结构.md                 # Codec 驱动整体结构与注册
│   ├── 02-DAI与格式配置.md                 # DAI 接口定义与格式协商
│   ├── 03-音量与通路控制.md                # Mixer、MUX、PGA 控件实现
│   └── 04-时钟与电源管理.md                # MCLK/BCLK/PLL、Bias Level
│
├── 04-音频Pipeline与路由/
│   ├── 01-DAPM原理详解.md                  # Widget、Route、Path 机制
│   ├── 02-音频路由配置.md                  # Machine 驱动路由连接
│   └── 03-多通道与TDM.md                   # 多通道音频、TDM Slot 分配
│
├── 05-BringUp流程/
│   ├── 01-BringUp准备工作.md               # 文档准备、硬件验证
│   ├── 02-DTS配置详解.md                   # 音频相关 DTS 节点配置
│   ├── 03-驱动代码适配.md                  # Codec 驱动移植与适配
│   ├── 04-点亮验证流程.md                  # I2C/I2S/播放/录音验证
│   ├── 05-BringUp-Checklist.md             # 完整检查清单
│   └── 06-实战案例-ES8388-BringUp.md       # ES8388 on RK3588 实战
│
├── 06-调试与问题排查/
│   ├── 01-常用调试工具.md                  # aplay/arecord/amixer/tinymix
│   ├── 02-常见问题与解决方案.md             # 无声、杂音、爆音等
│   ├── 03-Log分析技巧.md                   # dmesg/ftrace 音频调试
│   └── 04-实战问题案例集.md                # 真实问题排查案例
│
├── 07-平台参考/
│   ├── 01-Qualcomm-Audio架构.md            # QDSP/SLIMBUS/WCD Codec
│   ├── 02-MTK-Audio架构.md                 # AFE/ADDA/MT6359 Codec
│   └── 03-其他平台参考.md                  # Rockchip/Allwinner/NXP
│
└── 08-参考资料/
    └── 参考链接与文档.md                    # 官方文档/内核源码/社区
```

## 学习路径

### 入门路径（1-2 周）
1. `01-基础知识/` → 了解音频硬件和信号基础
2. `02-驱动框架/01-ALSA框架详解.md` → 理解 ALSA 核心概念
3. `06-调试与问题排查/01-常用调试工具.md` → 掌握基本调试命令

### 进阶路径（2-4 周）
1. `02-驱动框架/02-ASoC框架详解.md` → 深入 ASoC 架构
2. `03-Codec驱动开发/` → 完整 Codec 驱动开发
3. `04-音频Pipeline与路由/` → DAPM 与路由机制
4. `05-BringUp流程/` → 实际项目 BringUp

### 高级路径（4-8 周）
1. `02-驱动框架/03-音频控件与DAPM.md` → 深入 DAPM 实现
2. `04-音频Pipeline与路由/03-多通道与TDM.md` → 复杂音频拓扑
3. `07-平台参考/` → 平台专属架构
4. 阅读内核源码 `sound/soc/codecs/` 中的驱动实现

## 关键概念速查

| 概念 | 说明 |
|------|------|
| ALSA | Advanced Linux Sound Architecture，Linux 音频子系统 |
| ASoC | ALSA System on Chip，面向嵌入式的 ALSA 子框架 |
| Codec | 编解码器芯片，完成模拟↔数字转换 |
| DAI | Digital Audio Interface，数字音频接口（I2S/PCM/TDM） |
| DAPM | Dynamic Audio Power Management，动态音频电源管理 |
| Machine Driver | 板级驱动，连接 Platform 和 Codec |
| Platform Driver | SoC 端音频驱动，管理 DMA 和 DAI |
| Codec Driver | Codec 芯片驱动，管理 ADC/DAC 和音频控件 |
| Widget | DAPM 电源管理单元 |
| Route | DAPM 音频路径连接 |
| Kcontrol | 内核音频控件（音量、开关、选择器等） |
| MCLK | Master Clock，主时钟 |
| BCLK | Bit Clock，位时钟 |
| LRCK/WCLK | Left-Right Clock / Word Clock，帧同步时钟 |
