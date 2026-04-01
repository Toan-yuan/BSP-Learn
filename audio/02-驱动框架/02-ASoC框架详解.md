# ASoC（ALSA System on Chip）框架详解

## 1. 设计动机

**嵌入式 SoC 音频**与桌面 PCI/USB 声卡差异显著：CPU 侧多为 **I2S/PDM** 与专用 **DMA**，编解码器常为独立 **I2C/SPI** 芯片；板级上麦克风、耳机、扬声器连接各不相同。若沿用单一巨型驱动，会导致 **代码无法复用**（换 Codec 即复制整驱动）、**DAPM 与电源**难以精细控制。ASoC 将音频栈拆为 **Platform（SoC 侧）**、**Codec**、**Machine（板级）** 三层，通过 **DAI Link** 描述连接关系，并支持动态路由与 **regmap** 统一寄存器访问。

## 2. 三层架构

### 2.1 Platform Driver

负责 **CPU DAI**（位宽、时钟、帧格式）与 **DMA 引擎**（周期中断、`snd_dmaengine_pcm` 等）。向 ASoC 注册：

- **`struct snd_soc_dai_driver`**：描述 CPU 侧 DAI 能力、时钟主从、`probe`/`ops`。
- **`struct snd_soc_component_driver`**：DMA 相关 `ops`、可选 `pcm_new`、组件级 suspend/resume。

典型文件位于 `sound/soc/<vendor>/<chip>-i2s.c` 与 `*-dma.c`。

### 2.2 Codec Driver

负责 **Codec DAI**、**mixer 控件**、**DAPM** 图。同样提供 `snd_soc_dai_driver`（Codec DAI）与 `snd_soc_component_driver`（控件、DAPM、`set_bias_level`）。寄存器访问常通过 **regmap** 完成，避免散落裸 `i2c_write`。

### 2.3 Machine Driver

**板级专属**：指定哪颗 Codec、哪条 Platform、如何连线（`snd_soc_dai_link`），以及可选的 **时钟、GPIO、固定电压**。不重复实现 DMA，只 **绑定** 已有组件。

## 3. 关键数据结构关系

```
snd_soc_card
    ├── snd_soc_dai_link[]     (codec_name, platform_name, cpu_dai_name, codec_dai_name, ...)
    ├── 实例化的 snd_soc_pcm_runtime（运行时绑定）
    └── 关联多个 snd_soc_component / snd_soc_dai

snd_soc_dai_link → 连接 cpu_dai ↔ codec_dai
snd_soc_dai      → 隶属于某个 component（Platform 或 Codec）
snd_soc_component → Platform 或 Codec 驱动注册的对象
```

理解要点：**DAI** 是“数字音频接口”逻辑实体；**component** 是驱动注册单元，可包含多个 DAI（少见）或单个 DAI。

下图为常见绑定关系的简化示意（实际由 ASoC 核心在 `snd_soc_instantiate_card` 等路径中完成解析）：

```
                    snd_soc_card
                         |
                 snd_soc_dai_link
                    /            \
         snd_soc_dai(CPU)    snd_soc_dai(Codec)
                |                    |
    snd_soc_component      snd_soc_component
         (Platform)             (Codec)
                |                    |
         DMAEngine /           regmap +
         snd_pcm_ops           DAPM + kcontrols
```

## 4. DAI Link 定义与配置

```c
static struct snd_soc_dai_link my_dai_links[] = {
    {
        .name           = "HiFi",
        .stream_name    = "HiFi",
        .codec_name     = "wm8960.1-001a",   /* 与 codec 的 I2C 设备名一致 */
        .platform_name  = "30200000.sai",    /* 与 DT 中 SAI 节点名一致 */
        .cpu_dai_name   = "30200000.sai-hifi",
        .codec_dai_name = "wm8960-hifi",
        .dai_fmt        = SND_SOC_DAIFMT_I2S |
                          SND_SOC_DAIFMT_NB_NF |
                          SND_SOC_DAIFMT_CBP_CFP,
        .ops            = &my_machine_ops,   /* 可选：startup/shutdown/clk */
    },
};
```

- **`dai_fmt`**：由 **格式**（如 `SND_SOC_DAIFMT_I2S` / `DSP_A`）、**时钟相位**（`NB_NF` 等，BCLK/LRCLK 是否反相）、**主从**（`CBP_CFP`：Codec BCLK/Frame 为从，CPU 输出位时钟与帧时钟）组合而成；与硬件原理图、Codec 要求必须一致，否则会出现无声或错位。
- **`ops`**：板级微调：`startup`、`shutdown`、`hw_params`、`mute_stream` 等，用于在 **固定 MCLK、外接晶振、GPIO 功放使能** 与 **采样率切换** 之间做最后仲裁。

### 4.1 Machine `snd_soc_ops` 示例

```c
static int my_hw_params(struct snd_pcm_substream *substream,
                        struct snd_pcm_hw_params *params)
{
    struct snd_soc_pcm_runtime *rtd = snd_soc_substream_to_rtd(substream);
    struct snd_soc_dai *codec_dai = snd_soc_rtd_to_codec(rtd, 0);
    unsigned int rate = params_rate(params);

    /* 例：通知 Codec DAI 配置 PLL 或分频 */
    return snd_soc_dai_set_sysclk(codec_dai, 0, 12288000, SND_SOC_CLOCK_IN);
}

static const struct snd_soc_ops my_machine_ops = {
    .hw_params = my_hw_params,
};
```

## 5. 初始化与 probe 顺序（概念）

1. **Machine** `probe`：分配 `snd_soc_card`，填充 `dai_link`、`dai_link_num`。
2. ASoC 核心根据 `codec_name` / `platform_name` **查找已注册的 component**。
3. **Codec / Platform** 驱动先于或后于 Machine 加载均可；未就绪时 defer。
4. **`snd_soc_register_card`**：完成绑定、创建 PCM 与控件，向 ALSA 注册 `snd_card`。

实际顺序依赖模块加载与 DT，常见现象是 Machine `probe` 返回 `-EPROBE_DEFER` 直至 Codec/CPU 驱动就绪。调试时可 **`dmesg | grep -i asoc`** 观察 `deferred` 与 `Registered card` 日志。使用 **设备树** 时，`codec_name` / `platform_name` 必须与 **`snd_soc_component` 注册名** 一致（常来自 `dev_name()` 或 `of_node` 全名），否则链接失败。

## 6. Component 模型与 ops

`struct snd_soc_component_driver` 提供：

- **`probe` / `remove`**：组件级生命周期。
- **`suspend` / `resume`**：电源管理。
- **`ops`（pcm）**：部分 Platform 将 DMA 操作挂在此处。
- **`controls` / `dapm_widgets` / `dapm_routes`**：Codec 侧常见。
- **`open` / `close`（可选）**：在 FE/BE 打开时做引用计数或时钟门控。

Platform 侧若使用 **`snd_dmaengine_pcm_platform_register`**，DMA 的 `pointer`、`prepare`、`trigger` 等会由通用层与 `dmaengine` 描述符对接，驱动主要提供 **`snd_dmaengine_dai_dma_data`**（通道、地址、突发长度）。Codec 侧 `component_driver` 则侧重 **寄存器默认值、复位序列、DAPM**。

ASoC 将 ALSA 的 `snd_pcm_ops` 与 DMA 引擎封装后，对用户空间仍表现为标准 PCM 设备节点。

## 7. 运行时音频路径（与 ALSA 一致）

用户空间打开 PCM → **`hw_params`**（协商速率、格式、通道）→ **`prepare`**（缓冲、DMA 描述符）→ **`trigger(START)`** → 周期中断中更新硬件指针 → **`trigger(STOP)`** → **`close`**。ASoC 在 Machine/FE（Front End）层可能增加 **routing** 与 **DAPM** 同步，但 **mmap/read/write** 语义仍由 ALSA PCM 核心保证。

## 8. regmap 在 ASoC 中的应用

```c
static const struct regmap_config wm8960_regmap = {
    .reg_bits = 7,
    .val_bits = 9,
    .max_register = WM8960_MAX_REGISTER,
    /* cache, volatile, patch 等 */
};

/* probe 中 */
data->regmap = devm_regmap_init_i2c(i2c, &wm8960_regmap);
codec = devm_snd_soc_register_component(&i2c->dev,
        &soc_component_dev_wm8960, &wm8960_dai, 1);
```

**收益**：可读写的缓存、调试接口、与 DAPM 控件更新共享同一套寄存器语义，减少竞态。

## 9. 最小 Machine 驱动骨架

```c
static struct snd_soc_card snd_soc_my_card = {
    .name         = "my-audio",
    .owner        = THIS_MODULE,
    .dai_link     = my_dai_links,
    .num_links    = ARRAY_SIZE(my_dai_links),
};

static int my_audio_probe(struct platform_device *pdev)
{
    struct snd_soc_card *card = &snd_soc_my_card;

    card->dev = &pdev->dev;
    return devm_snd_soc_register_card(&pdev->dev, card);
}

static const struct of_device_id my_audio_dt_ids[] = {
    { .compatible = "vendor,my-audio" },
    { }
};
MODULE_DEVICE_TABLE(of, my_audio_dt_ids);

static struct platform_driver my_audio_driver = {
    .driver = {
        .name = "my-audio",
        .of_match_table = my_audio_dt_ids,
    },
    .probe = my_audio_probe,
};
module_platform_driver(my_audio_driver);
```

设备树中需有对应 **Codec**、**SAI/I2S** 节点及 `sound` 简单卡或 Machine 兼容串。

## 10. 调试命令

```bash
# 挂载 debugfs（若未自动挂载）
mount -t debugfs none /sys/kernel/debug

# 全局 ASoC 视图（具体文件名随内核版本略有差异）
ls /sys/kernel/debug/asoc/
cat /sys/kernel/debug/asoc/components
cat /sys/kernel/debug/asoc/dais

# 播放/录音验证（与纯 ALSA 相同）
aplay -D hw:0,0 /usr/share/sounds/alsa/Front_Center.wav
arecord -D hw:0,0 -f S16_LE -c2 -r48000 -d3 /tmp/t.wav
```

若需确认 **哪条 dai_link 生效**，可结合 **`/proc/asound/pcm`** 与驱动里 `snd_soc_card` 的 `name` 对照；**regmap** 调试可打开 `CONFIG_REGMAP_DEBUGFS` 查看寄存器缓存与读写记录（注意性能与安全，生产环境勿开启）。

---

**小结**：ASoC 通过 Platform + Codec + Machine 分离实现复用；`snd_soc_dai_link` 描述物理与逻辑连接；`dai_fmt` 与 `machine_ops` 承担板级时钟与格式责任；初始化依赖组件注册顺序与 defer；`snd_soc_component_driver` 统一 Platform DMA 与 Codec 控件/DAPM；regmap 降低寄存器访问碎片化；对用户空间而言底层仍是标准 ALSA PCM/Control。
