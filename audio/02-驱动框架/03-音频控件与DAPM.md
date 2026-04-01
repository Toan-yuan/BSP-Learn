# 音频控件（Kcontrol）与 DAPM 详解

## 1. Kcontrol 基础（ASoC 宏）

ASoC 在通用 `snd_kcontrol` 之上提供宏，将 **Codec 寄存器位域** 与 **mixer 控件** 绑定：

| 宏 | 用途 |
|----|------|
| **SOC_SINGLE** | 单寄存器单域（音量、开关） |
| **SOC_DOUBLE** | 双声道对称两域 |
| **SOC_ENUM** | mux 枚举（多选一） |
| **SOC_SINGLE_TLV** / **SOC_DOUBLE_TLV** | 带 TLV 描述（音量 dB 刻度） |
| **SND_SOC_BYTES** | 任意字节块（如 EQ 系数） |

示例（单声道音量 + TLV）：

```c
static const DECLARE_TLV_DB_SCALE(dac_tlv, -12750, 50, 1);

static const struct snd_kcontrol_new wm8960_snd_controls[] = {
SOC_DOUBLE_R_TLV("Playback Volume", WM8960_LDVOL, WM8960_RDVOL,
                 0, 255, 0, dac_tlv),
SOC_SINGLE("Speaker Boost", WM8960_CLASSD1, 4, 3, 0),
};
```

`SND_SOC_BYTES` 典型用于需一次性读写多寄存器的场景，**info/get/put** 需自行处理长度与合法性。

### 1.1 SOC_ENUM 与 mux 控件

```c
static const char *const inmux_text[] = {
    "Mic", "Line", "DMic",
};

static SOC_ENUM_SINGLE_DECL(inmux_enum, REG_INMUX, 0, inmux_text);

static const struct snd_kcontrol_new codec_mux_controls[] = {
    SOC_ENUM("Input Mux", inmux_enum),
};
```

枚举项顺序必须与 **寄存器编码** 一致；用户空间 **`amixer`** 将显示字符串而非裸数值，便于调试。

## 2. TLV 与 dB 刻度

**TLV（Type-Length-Value）** 存放在用户空间可见的元数据中，供 **amixer** 等显示 dB。常见类型：`SNDRV_CTL_TLVT_DB_SCALE`（线性步进 dB）、`SNDRV_CTL_TLVT_DB_MINMAX` 等。`DECLARE_TLV_DB_SCALE(min, step, mute)` 中 **min** 为起始 dB（×100 后的整数），**step** 单位为 **0.01 dB**。驱动中音量步进与寄存器映射需一致，否则 UI 显示与实际增益不符。

```bash
# 查看带 dB 刻度的控件
amixer -c0 get "Playback Volume"
amixer -c0 contents | grep -A2 Volume
```

## 3. DAPM 概述

**DAPM（Dynamic Audio Power Management）** 目标：仅对 **当前音频路径上** 的 Widget（DAC、mixer、偏置电源等）上电，空闲路径关闭，降低 Codec 与板级功耗。与盲目 `suspend` 不同，DAPM 随 **stream 启停** 与 **路由切换** 细粒度更新。

## 4. Widget 类型（语义）

| 类型 | 作用 |
|------|------|
| **input/output** | 外部引脚或抽象端点 |
| **adc/dac** | 模数/数模转换块 |
| **pga** | 可编程增益 |
| **mixer** | 多路混合 |
| **mux/demux** | 选择与分配 |
| **supply/regulator** | 电源轨 |
| **clock** | 时钟域 |
| **dai_in/dai_out** | DAI 边界 |
| **aif_in/aif_out** | 音频接口与 Codec 内部总线 |

**`SND_SOC_DAPM_REGULATOR_SUPPLY`** 可与 **regulator** 框架联动，在路径激活时 **enable** LDO；**`SND_SOC_DAPM_CLOCK_SUPPLY`** 则用于门控 **MCLK/BCLK** 相关时钟节点。嵌入式板上 **Mic Bias** 常建模为 **supply** 或 **switch**，以便仅在录音路径建立后打开偏置，降低噪声与功耗。

## 5. 定义宏（节选）

```c
SND_SOC_DAPM_INPUT("Mic In")
SND_SOC_DAPM_OUTPUT("HPLOUT")
SND_SOC_DAPM_DAC("Left DAC", "Left Playback", WM8960_POWER1, 7, 0)
SND_SOC_DAPM_ADC("Left ADC", "Left Capture", WM8960_POWER1, 5, 0)
SND_SOC_DAPM_MIXER("Left Mixer", WM8960_ADDCTL1, 5, 0, ...)
SND_SOC_DAPM_MUX("Left Line Mux", WM8960_ADDCTL2, 2, 0, &line_mux)
SND_SOC_DAPM_PGA("Left PGA", WM8960_POWER3, 5, 0, NULL, 0)
SND_SOC_DAPM_SUPPLY("SPKVDD", WM8960_POWER1, 1, 0, NULL, 0)
```

宏参数通常含 **寄存器、移位、掩码** 或子控件数组，用于把 **电源位** 与图节点绑定。

## 6. Route 定义

```c
static const struct snd_soc_dapm_route audio_map[] = {
    /* sink, control, source */
    {"Left DAC", NULL, "Left Playback"},
    {"Left Mixer", NULL, "Left DAC"},
    {"HPLOUT", NULL, "Left Mixer"},
    {"Left ADC", NULL, "Left Line Mux"},
    {"Left Line Mux", "Line In", "LINEINL"},
};
```

**`SND_SOC_DAPM_ROUTE`** 与 `snd_soc_dapm_route` 等价宏习惯：**sink ← control ← source**。`control` 可为 `NULL`（直连）或 mux/pga 名。

## 7. 路径遍历与电源决策（概念）

当应用 **打开 PCM**、**切换 mux** 或 **改变 mixer 连接** 时，DAPM 会做一次 **图更新**：从当前 **处于连接状态** 的 sink（如 `HPLOUT`）向 source 回溯，或从 **激活的 ADC/DAC stream** 向外扩展，得到 **连通子图**。子图中的 Widget 若带有 **电源寄存器位**（`SND_SOC_DAPM_DAC` 等宏绑定的位），核心会按依赖顺序执行 **power up**；脱离子图的节点则 **power down**。

**共享节点**（例如两路 playback 共用一个 mixer）通过 **引用计数** 维护：仅当所有指向它的路径都断开时才允许下电。若驱动 **漏连 route** 或 **stream 名与 DAPM DAC/ADC 名不一致**，会出现“有声但功耗不降”或“路径不通无输出”的现象，排查时应优先核对 **`dapm_routes` 三元组** 与 **`snd_soc_dai_driver` 的 stream name**。

## 8. DAPM 事件回调

可在 Widget 或驱动中注册 **dapm event**：

- **SND_SOC_DAPM_PRE_PMU**：上电测量前（Mic 偏置等）
- **SND_SOC_DAPM_POST_PMU**：上电后
- **SND_SOC_DAPM_PRE_PMD** / **POST_PMD**：下电前后

用于 **pop 噪声抑制**、**延时**、**外部放大器使能顺序**。

## 9. Bias Level

Codec 驱动实现 `set_bias_level`：

- **SND_SOC_BIAS_ON**：全功能运行。
- **SND_SOC_BIAS_PREPARE**：过渡。
- **SND_SOC_BIAS_STANDBY**：低功耗保留快速唤醒。
- **SND_SOC_BIAS_OFF**：最低功耗。

DAPM 决策与 **bias** 协同：整卡待机时常落到 **STANDBY/OFF**，具体策略与 Codec 能力相关。

## 10. 完整 Codec DAPM 配置示例（麦克风到 ADC、DAC 到耳机）

下列为 **教学向缩略** 写法，寄存器名与位域需替换为目标 Codec 数据手册值；重点展示 **widgets + routes + component 注册** 三件套如何拼成可工作图。

```c
#define REG_PWR      0x01
#define REG_MIC      0x10
#define REG_MICBIAS  0x11
#define REG_HPMIX    0x20

/* 1) DAPM Widget 表 */
static const struct snd_soc_dapm_widget codec_dapm_widgets[] = {
    SND_SOC_DAPM_INPUT("MICP"),
    SND_SOC_DAPM_INPUT("MICN"),
    SND_SOC_DAPM_MICBIAS("Mic Bias", REG_MICBIAS, 0, 0),

    SND_SOC_DAPM_PGA("Mic PGA", REG_MIC, 4, 1, NULL, 0),

    SND_SOC_DAPM_ADC("ADC", "Capture", REG_PWR, 0, 0),
    SND_SOC_DAPM_AIF_OUT("AIF_OUT", "Capture", 0, SND_SOC_NOPM, 0, 0),

    SND_SOC_DAPM_AIF_IN("AIF_IN", "Playback", 0, SND_SOC_NOPM, 0, 0),
    SND_SOC_DAPM_DAC("DAC", "Playback", REG_PWR, 1, 0),

    SND_SOC_DAPM_MIXER("HP Mixer", REG_HPMIX, 0, 0, NULL, 0),
    SND_SOC_DAPM_OUTPUT("HPOUTL"),
    SND_SOC_DAPM_OUTPUT("HPOUTR"),
};

/* 2) Route：sink, control, source */
static const struct snd_soc_dapm_route codec_dapm_routes[] = {
    {"Mic PGA", NULL, "MICP"},
    {"ADC", NULL, "Mic PGA"},
    {"AIF_OUT", NULL, "ADC"},

    {"DAC", NULL, "AIF_IN"},
    {"HP Mixer", NULL, "DAC"},
    {"HPOUTL", NULL, "HP Mixer"},
    {"HPOUTR", NULL, "HP Mixer"},
};

/* 3) 挂到 snd_soc_component_driver */
static const struct snd_soc_component_driver soc_codec_dev_demo = {
    .controls           = codec_snd_controls,
    .num_controls       = ARRAY_SIZE(codec_snd_controls),
    .dapm_widgets       = codec_dapm_widgets,
    .num_dapm_widgets   = ARRAY_SIZE(codec_dapm_widgets),
    .dapm_routes        = codec_dapm_routes,
    .num_dapm_routes    = ARRAY_SIZE(codec_dapm_routes),
    .set_bias_level     = codec_set_bias_level,
};
```

**麦克风 → ADC**：物理 `MICP/MICN` 经 **PGA** 进 **ADC**，再由 **AIF_OUT** 与 SoC 侧 **capture DAI** 关联（stream 名 **`"Capture"`** 须与 `snd_soc_dai_driver` 中 capture stream name 相同）。

**DAC → 耳机**：**AIF_IN** 接收 **playback** 流 → **DAC** → **HP Mixer** → **HPOUT**。若耳机放大器需独立 **supply** 或 **switch**，应在图中增加 `SND_SOC_DAPM_SUPPLY` / `SND_SOC_DAPM_SWITCH` 并在 route 中插入，以免 DAC 已开而耳放未开导致音量异常。

## 11. DAPM 调试（/sys/kernel/debug/asoc/）

```bash
mount -t debugfs none /sys/kernel/debug 2>/dev/null
ls /sys/kernel/debug/asoc/

find /sys/kernel/debug/asoc -maxdepth 3 -type f 2>/dev/null | head

amixer -c0 contents > /tmp/amixer.before
aplay -D hw:0,0 /path/to.wav
sleep 1
amixer -c0 contents > /tmp/amixer.after
diff -u /tmp/amixer.before /tmp/amixer.after
```

内核需开启 **CONFIG_DEBUG_FS**；部分发行版限制 **debugfs** 挂载。若 **`/sys/kernel/debug/asoc`** 为空，检查 **`CONFIG_SND_SOC`** 及是否编译 ASoC 相关 debug 选项。

---

**小结**：SOC_SINGLE/DOUBLE/ENUM/TLV/BYTES 覆盖绝大多数寄存器型控件；TLV 让步进与 dB 显示对齐；DAPM 以 Widget 类型刻画信号链与电源边界，Route 定义连通性，核心按路径与引用计数做上/下电；PRE/POST PMU/PMD 与 Bias 协同抑制 pop 并支持系统待机；完整 Codec 示例需保证 **stream 名、route、寄存器位** 三者一致；**debugfs + amixer** 为一线调试手段。
