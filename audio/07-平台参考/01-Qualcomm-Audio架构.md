# Qualcomm 音频架构参考

## 一、整体数据路径：APPS → ADSP/LPASS → Codec

**APPS**（经 TinyALSA/HAL）将 PCM/压缩流交给子系统，经 **ADSP（Hexagon）** 或 **LPASS** 内固件做混音、效果与路由，再经 **数字接口** 到 **外置或集成 Codec** 做 D/A、A/D。

Linux 侧常见组合为：`snd_soc` 机器驱动 + Codec/Platform/CPU DAI 驱动，与 **QDSP6** 上的 **ADSP 音频服务** 协同；VoIP、语音通话、降噪等往往 heavily 依赖 DSP 侧 **AFE（Audio Front End）** 与 **ASM/ADM** 管理的会话与设备拓扑。

## 二、QDSP6（Hexagon）与音频处理

**QDSP6** 即 **Hexagon** 代际；音频固件跑在 **aDSP**（QuRT 等）上，承担低功耗与实时信号处理，减轻 AP 负载。

BringUp 需确认 **ADSP 固件** 与内核 **APR/QMI** 等通路；用户态 **Audio HAL** 与 **AGM**（新平台）或旧栈配合，方能完成播放/录音建链。

## 三、AFE / ASM / ADM 简述

- **AFE（Audio Front End）**：DSP 侧 **模拟/数字前端抽象**，管理 **Mi2S、TDM、SLIMbus、SoundWire** 等物理接口的时钟、端口、数字增益与部分路由；与 **Codec 数字侧** 对接。
- **ASM（Audio Stream Manager）**：偏 **流与会话** 管理，如打开/关闭播放或捕获会话、绑定格式与 buffer，常与 **压缩解码、PCM 路径** 配合。
- **ADM（Audio Device Manager）**：偏 **设备与拓扑**，如扬声器/耳机/蓝牙 A2DP 等设备节点的枚举、切换与 **图（graph）** 级连接。

三者与 **ACDB（音频校准数据库）**、**AGM** 等一起决定 **实际音频图**；调试时若 Linux ASoC 侧正常而无声，需同时查 **DSP 图是否建链、端口是否 enable**。

## 四、WCD Codec 系列（WCD9380 / WCD9385 / WCD9395）

**WCD** 为 Qualcomm 常与 **PMIC + Codec** 搭配的 **外部音频 Codec** 产品线，负责 **耳机/扬声器驱动、麦克风 PGA、ADC/DAC、DRE、Class-D** 等。

**WCD9380/9385/9395**：通道与 SNR 以手册为准；BringUp 核对 **供电、I2C/SoundWire 地址、中断/复位**。驱动见 `sound/soc/codecs/wcd938x.c`、`wcd939x` 等，**machine** 用 **DAPM** 连 **MICBIAS、HPH、SPK**。

## 五、SoundWire 与 SLIMbus

- **SLIMbus**：较早的 **多通道、低引脚** 串行总线，用于 **Codec 与 SoC** 之间传输多路音频与控制；部分老平台仍以 **SLIMbus** 为主。
- **SoundWire（MIPI SoundWire）**：新一代 **单线或少数线** 承载 **音频 + 控制 + 中断**，可 **菊花链** 多从设备；新 WCD 与 PMIC 音频常走 SoundWire。

内核中对应 **SoundWire 子系统**（`drivers/soundwire/`）与 **SoC 侧 controller**；DTS 需描述 **link 频率、mclk、从设备属性**，与 **Codec driver** 的 `soundwire` 绑定一致。

## 六、Qualcomm ASoC 驱动结构（sound/soc/qcom/）

典型布局包括：

- **Machine 驱动**：如 `sm8150.c`、`lahaina.c` 等，描述 **CPU DAI ↔ Codec DAI** 的链接、**DAPM 路由**、**时钟主从**。
- **Platform / CPU DAI**：如 **LPASS 侧 I2S/TDM/SLIMbus** 的 **DAI ops** 与 **DMA**（`lpass-*`、`q6routing` 等与平台相关）。
- **DSP 相关**：`q6dsp`、`q6routing`、`q6asm` 等（名称随内核版本变化），负责与 **ADSP** 侧音频服务交互。

学习建议：**跟一条播放路径**——`snd_soc_card` 的 **dai_link** → **Codec DAI**，并对照 **用户态设备** 与 **DSP session**。

## 七、Qualcomm 音频 DTS 配置特点

**sound** 节点 `compatible` 指向 machine，含 **dai-link** 或 phandle 引用 CPU/Codec；**mclk/bclk/lrclk** 与 **pinctrl**（I2S/TDM/SoundWire）须一致。**SoundWire** 子节点写 **reg、#sound-dai-cells**；与 **I2C** 并存时注意 **probe 顺序**。各代 SoC 命名差异大，以 **当前内核 binding 与参考 DTS** 为准。

## 八、BringUp 要点与调试命令

**要点**：电源域与时序（Codec **AVDD/DVDD/MICBIAS**）、**MCLK** 是否在播放前稳定、**SoundWire/SLIMbus 枚举** 是否成功、**ADSP 固件加载** 与 **ACDB** 是否匹配机型。

**常用调试**：

```text
# 声卡与控件
cat /proc/asound/cards
amixer -c 0 contents
amixer -c 0 scontrols

# 播放/录音快速验证
aplay -l
arecord -l
tinyplay /path/to.wav
tinycap /path/to.wav

# 内核日志（按平台过滤）
dmesg | grep -iE "asoc|wcd|slim|soundwire|lpass|adsp|apr"

# Debugfs（若开启）: /sys/kernel/debug/asoc/
```

桌面若用 **PulseAudio/PipeWire**，注意默认声卡与 profile 勿独占设备。

---

*本文档为平台级概览，具体寄存器与固件接口请以芯片手册、LE 文档及当前内核源码为准。*
