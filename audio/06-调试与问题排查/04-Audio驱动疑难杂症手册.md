# Audio 驱动实战调试与疑难杂症手册

本文面向 Linux ASoC 与 Android Audio 通路（Codec ↔ DAI ↔ DMA ↔ HAL/Policy）的 bring-up 与问题定位，覆盖常用 ALSA 工具、`/proc/asound` 信息、内核日志关键词，以及无声、POP、失真等典型故障的闭环处理。建议与 machine driver、DTS、`snd_soc_card` 绑定关系文档一起使用。

---

## 一、常用调试工具

### 1.1 tinymix / amixer：查看与设置所有控件

**tinymix**（Android 常见，tinyalsa 套件）

```bash
# 列出所有控件及当前值
tinymix

# 按控件名或编号查看
tinymix "Headphone Volume"
tinymix 1

# 设置（示例：整数枚举或音量）
tinymix "Headphone Volume" 4
tinymix "DAC Switch" 1
```

**amixer**（完整 ALSA 用户态）

```bash
# 列出声卡 0 全部控件
amixer -c0 scontrols
amixer -c0 controls

# 查看某控件
amixer -c0 get "PCM Playback Volume"

# 设置音量（左右声道示例）
amixer -c0 set "PCM Playback Volume" 80%,80%

# 开关类
amixer -c0 set "Headphone Switch" on
```

**要点**：控件名与 `dapm`/`snd_soc_*` 在驱动中注册的 `snd_kcontrol_new` 一致；多声卡时用 `-c N` 指定。无声问题优先确认 **DAC/SPK/MIC** 路径上关键 switch 是否为 `on`。

### 1.2 tinyplay / tinycap / tinypcminfo

**tinypcminfo**：查看 PCM 设备能力（格式、通道、速率）。

```bash
tinypcminfo -D 0 -d 0
```

**tinyplay**：播放 WAV（需格式与设备支持一致）。

```bash
tinyplay /sdcard/test.wav -D 0 -d 0 -r 48000 -b 16 -c 2
```

**tinycap**：录音测试。

```bash
tinycap /sdcard/rec.wav -D 0 -d 0 -r 48000 -b 16 -c 2 -t 10
```

参数说明（常见）：`-D` card、`-d` device、`-r` sample rate、`-b` bit depth、`-c` channels、`-t` 秒数。

### 1.3 aplay / arecord

**aplay 播放**

```bash
# 列出 PCM 设备
aplay -l

# 指定声卡与设备
aplay -D plughw:0,0 /usr/share/sounds/alsa/Front_Center.wav

# 原始 PCM（需与硬件完全一致）
aplay -D hw:0,0 -f S16_LE -c 2 -r 48000 raw.pcm
```

**arecord 录音**

```bash
arecord -l
arecord -D hw:0,0 -f S16_LE -c 2 -r 48000 -d 5 out.wav
```

**参数要点**：`hw` 不做重采样；`plughw` 经 plug 插件自动转换格式，适合快速验证通路是否「有声音」，但与性能/延迟测试需用 `hw` 对齐真实场景。

### 1.4 /proc/asound/ 目录结构

| 路径 | 作用 |
|------|------|
| `/proc/asound/cards` | 声卡列表与简短名称 |
| `/proc/asound/devices` | 设备节点与类型（playback/capture/control） |
| `/proc/asound/pcm` | PCM 流与硬件参数概要 |
| `/proc/asound/card0/id` | 声卡 ID 字符串 |
| `/proc/asound/card0/codec#0` | （若存在）codec 寄存器 dump，依驱动实现 |

```bash
cat /proc/asound/cards
cat /proc/asound/pcm
```

### 1.5 alsa-info.sh

官方诊断脚本，收集声卡、模块、控件、`/proc/asound` 等，生成报告便于邮件/工单。

```bash
# 通常需下载或系统自带
alsa-info.sh --no-upload --output ~/alsa-info.txt
```

无网络环境使用 `--no-upload` 仅生成本地文件。

---

## 二、关键日志解读

### 2.1 ASoC：dai_link probe 成功 / 失败

**成功**：出现 `asoc`/`snd_soc` 相关 `registered`、`linked`，`dai_link` 名称与 machine 驱动中 `snd_soc_dai_link` 数组一致。

**失败常见日志**

- `Failed to get IRQ` / `dma request failed`：DMA 或中断资源 DTS 错误。
- `Unknown codec` / `failed to find codec`：`codec_name`、`cpu_dai_name` 与组件名不匹配。
- `deferred probe`：依赖的 clock/regulator 未就绪。

### 2.2 Codec I2C 通信

- `i2c read/write failed`、`error -6`：地址错误、无应答、总线被占用。
- `Invalid device ID`：probe 读 chip id 与硬件不符（上电顺序、错误从地址）。

### 2.3 DAPM 路径：widget power up / down

内核日志（需打开 `dynamic debug` 或驱动 pr_debug）中可见：

- `dapm: ...` `power up sequence`、`power down sequence`
- 某 widget 长期未 `POWER_ON`：多为路由未连接或 `snd_soc_dapm_sync` 前缺少 `snd_soc_dapm_enable_pin`

无声时对比「有声场景」与「无声场景」的 widget 状态差异。

### 2.4 DMA：underrun / overrun

- **underrun (XRUN)**：playback 侧应用供数不足，buffer 空，常见日志 `underrun`/`Broken pipe`。
- **overrun**：capture 侧未及时取走数据，buffer 满。

与 `period_size`、`buffer_size`、`start_threshold` 及 CPU 负载相关。

### 2.5 高通 ADSP 日志关键词

在 logcat / slogger / 厂商工具中关注：

- `ADSP`、`AFE`、`ADM`、`ACDB`（参数加载）、`SLPI`（依平台）
- `apr` 通信失败、版本不匹配、`DSP crashed`

通话与 VoIP 常与 ADSP 固件、ACDB 路由强相关。

---

## 三、疑难杂症排查（现象 → 日志 → 排查 → 解决）

### 3.1 无声

| 项目 | 内容 |
|------|------|
| **现象** | 播放无输出，电平条不动或固定。 |
| **日志** | DAPM 未走到 `HP`/`SPK`；控件 `Mute` 为 1；DMA 未 start。 |
| **排查** | ① `amixer`/`tinymix` 确认 DAC/PCM 音量与 mute；② `aplay -vvv` 看是否 XRUN；③ 检查 routing：`Playback` 到 `DAC` 到 `HP Out` 是否 `connected`。 |
| **解决** | 修正 `snd_soc_dapm_route`；默认控件初值；确保 `snd_soc_card` 中 `late_probe` 打开必要开关。 |

### 3.2 POP 音 / 底噪

| 项目 | 内容 |
|------|------|
| **现象** | 起停瞬间「嘭」声，或空闲嘶声。 |
| **日志** | 上下电时序打印顺序异常；部分 codec 会打 `pop` 相关 debug。 |
| **排查** | ① 是否先开 DAC 后开耳机放大；② `soft mute`/`zero cross` 是否启用；③ 耦合电容与参考地。 |
| **解决** | 调整 DAPM 事件顺序（`PRE_PMD`/`POST_PMU`）；加长 mute 延时；硬件上加大旁路电容或改差分布线。 |

### 3.3 破音 / 失真

| 项目 | 内容 |
|------|------|
| **现象** | 声音发劈、 clipping。 |
| **日志** | 较少直接打印；或伴随 underrun。 |
| **排查** | ① 数字增益 * 模拟增益是否溢出；② 播放采样率与 `hw_params` 不一致导致错误重采样；③ DMA buffer 过小导致频繁中断与抖动。 |
| **解决** | 降低 PGA/DAC digital volume；统一 44.1/48k 链路；调大 `buffer`/`period` 做实验。 |

### 3.4 录音问题

| 项目 | 内容 |
|------|------|
| **现象** | 无波形、单声道错、音量极小。 |
| **日志** | `MICBIAS` 未 power；`ADC` muted。 |
| **排查** | ① `tinycap`/`arecord` 指定正确 `-c`/`-r`；② 查 `IN1`/`DMIC` 路由；③ MICBIAS 电压与极性（驻极体麦）。 |
| **解决** | 打开 `Mic Bias` widget；修正 `mux` 到正确 ADC；DTS 中 `micbias` 供电与 GPIO。 |

### 3.5 通话异常

| 项目 | 内容 |
|------|------|
| **现象** | 对方听不到、回声大、断续。 |
| **日志** | ADSP `AFE` 端口错误；`ECNS` 未绑定；`voice` usecase 未切换。 |
| **排查** | 区分上行（MIC→modem）与下行（modem→SPK）；查 ACDB 中 voice topology；回声与 AEC/NS 模块是否启用。 |
| **解决** | 修正 voice DAI 与 TDM 时隙；更新 ACDB；高通侧用厂商工具验证 ADSP 图。 |

### 3.6 蓝牙音频切换（SCO / A2DP）

| 项目 | 内容 |
|------|------|
| **现象** | 连上蓝牙后无声或仍从扬声器出。 |
| **日志** | `AudioPolicy` `setForceUse`、`A2DP`、`SCO` state；`BluetoothA2dp` 断连。 |
| **排查** | ① 策略路由是否切到 `BT A2DP`/`SCO`；② `offload` 与 `compress` 路径是否支持当前编码；③ HFP 窄带 8k/16k 与 codec 能力。 |
| **解决** | 修正 `audio_policy_configuration.xml` 与 `mixer_paths` 中蓝牙设备映射；确保蓝牙协议栈上报连接状态与 HAL 一致。 |

---

## 四、平台特有调试

### 4.1 高通

- **QDSP6 / ADSP 日志**：通过 `adb logcat` 过滤厂商 tag，或 `sdcard` 上 `diag` 配置（依项目）。
- **WCD 寄存器 dump**：部分平台 `sysfs` 或 `msm-cdc` 相关节点可 dump codec；或使用内部 `cdc_*` 调试命令（以 BSP 文档为准）。
- **agmctl**（较新音频架构）：图管理、session 查询，用于验证 AGM 图与设备拓扑。

```bash
# 示例：查看 agm 相关命令帮助（版本不同参数不同）
agmctl --help
```

### 4.2 MTK

- **`/proc/driver/audio_debug`**（路径以实际 BSP 为准）：可开关内核音频 debug、dump 寄存器或状态，需 root 与对应 Kconfig。

使用前阅读平台 release note，避免在生产固件长期打开高噪声日志。

---

## 五、小结

音频问题优先 **「控件 → DAPM 路由 → DAI/DMA 参数 → 平台固件/策略」** 四层缩小范围：**tinymix/amixer** 与 **aplay/arecord** 验证 Linux 层；**logcat + ADSP** 验证 Android 语音与 Effects；蓝牙与通话务必结合 **AudioPolicy** 与 **ACDB/AGM** 整体查看。将每次问题沉淀为「现象—日志—排查—解决」四要素，可显著提升多人协作效率。

---

*文档版本：实战向速查；控件名与 proc 节点请以具体 codec 驱动与 BSP 为准。*
