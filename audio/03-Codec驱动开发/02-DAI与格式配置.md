# DAI 与音频格式配置

## 1. DAI（Digital Audio Interface）概念

**DAI** 指 Codec 与 SoC（或 DSP）之间的数字音频链路，通常包含 **BCLK（位时钟）**、**LRCK/WS（帧同步）**、**SDATA（串行数据）**，部分方案还有 **MCLK（主时钟）**。ASoC 中每个逻辑接口用一个 `struct snd_soc_dai` 表示，其静态描述来自 `struct snd_soc_dai_driver`：名称、playback/capture 能力、`snd_soc_dai_ops` 回调。

Machine 层的 `dai_fmt` 在 `startup` 前由框架传入 Codec 与 CPU 两侧 `set_fmt`，保证主从、数据格式、时钟极性一致。

## 2. `snd_soc_dai_driver` 定义要点

```c
static struct snd_soc_dai_driver foo_dai[] = {
	{
		.name = "foo-hifi",
		.id = 0,
		.playback = {
			.stream_name = "HiFi Playback",
			.channels_min = 1,
			.channels_max = 8,
			.rates = SNDRV_PCM_RATE_8000_192000,
			.formats = SNDRV_PCM_FMTBIT_S16_LE |
				    SNDRV_PCM_FMTBIT_S24_LE |
				    SNDRV_PCM_FMTBIT_S32_LE,
		},
		.capture = {
			.stream_name = "HiFi Capture",
			.channels_min = 1,
			.channels_max = 2,
			.rates = SNDRV_PCM_RATE_8000_96000,
			.formats = SNDRV_PCM_FMTBIT_S16_LE |
				    SNDRV_PCM_FMTBIT_S24_LE,
		},
		.ops = &foo_dai_ops,
		.symmetric_rate = 1,  /* 播放与捕获同频时约束 */
	},
};
```

- **name**：DAPM 与调试中可见，machine 的 `codec_dai_name` 需匹配。
- **capabilities**：限制 `hw_params` 合法组合，与芯片真实能力一致，避免用户空间选到硬件不支持的参数。
- **ops**：`set_fmt`、`hw_params`、`mute_stream` 等；未实现的回调勿填野指针。

## 3. `snd_soc_dai_ops` 回调详解

### 3.1 `set_fmt`

`fmt` 由若干掩码拼接：**格式**（I2S/LJ/RJ/DSP）、**时钟主从**（Codec 为 BCLK/LRCK 的 provider 或 consumer）、**帧/位时钟极性**（NB_NF、IB_IF 等）。

```c
static int foo_set_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	struct snd_soc_component *c = dai->component;
	struct regmap *map = snd_soc_component_get_drvdata(c);
	unsigned int aif = 0;

	switch (fmt & SND_SOC_DAIFMT_FORMAT_MASK) {
	case SND_SOC_DAIFMT_I2S:
		aif |= FMT_I2S;
		break;
	case SND_SOC_DAIFMT_LEFT_J:
		aif |= FMT_LJ;
		break;
	case SND_SOC_DAIFMT_RIGHT_J:
		aif |= FMT_RJ;
		break;
	case SND_SOC_DAIFMT_DSP_A:
		aif |= FMT_DSP_A; /* 1 BCLK 延迟的 PCM */
		break;
	case SND_SOC_DAIFMT_DSP_B:
		aif |= FMT_DSP_B;
		break;
	default:
		return -EINVAL;
	}

	switch (fmt & SND_SOC_DAIFMT_CLOCK_PROVIDER_MASK) {
	case SND_SOC_DAIFMT_CBP_CFP:
		/* Codec 为 BCLK/LRCK 从设备：SoC 输出时钟 */
		aif |= AIF_SLAVE;
		break;
	case SND_SOC_DAIFMT_CBC_CFC:
		/* Codec 为主设备 */
		aif |= AIF_MASTER;
		break;
	default:
		return -EINVAL;
	}

	switch (fmt & SND_SOC_DAIFMT_INV_MASK) {
	case SND_SOC_DAIFMT_NB_NF:
		aif |= BCLK_NORM | LRCK_NORM;
		break;
	case SND_SOC_DAIFMT_IB_NF:
		aif |= BCLK_INV | LRCK_NORM;
		break;
	case SND_SOC_DAIFMT_NB_IF:
		aif |= BCLK_NORM | LRCK_INV;
		break;
	case SND_SOC_DAIFMT_IB_IF:
		aif |= BCLK_INV | LRCK_INV;
		break;
	default:
		return -EINVAL;
	}

	return regmap_update_bits(map, REG_AIF_CTRL, AIF_MASK, aif);
}
```

**主从含义**：`CBP_CFP` 表示 **Codec BCLK provider = false**（即从），**Codec frame provider = false**；即 BCLK/LRCK 由 **CPU 侧** 驱动。实际项目以 SoC 手册与 Codec 手册共同约定，machine 里 `dai_fmt` 必须与之一致。

### 3.2 `set_sysclk`

用于告知 Codec 当前 **MCLK 或根时钟频率** 及 **时钟源索引**（PLLIN、MCLK1、MCLK2 等）。

```c
static int foo_set_sysclk(struct snd_soc_dai *dai, int clk_id,
			  unsigned int freq, int dir)
{
	struct foo_priv *priv = snd_soc_component_get_drvdata(dai->component);

	priv->sysclk = freq;
	priv->clk_src = clk_id;

	/* 示例：选择 MCLK 源寄存器 */
	switch (clk_id) {
	case FOO_CLK_MCLK1:
		regmap_update_bits(priv->regmap, REG_CLK, CLK_SRC_MASK, CLK_SRC_MCLK1);
		break;
	case FOO_CLK_PLL:
		regmap_update_bits(priv->regmap, REG_CLK, CLK_SRC_MASK, CLK_SRC_PLL);
		break;
	default:
		return -EINVAL;
	}
	return 0;
}
```

### 3.3 `set_pll`

当内部 PLL 需锁定到 MCLK 的某分频比以产生 **整数或小数倍频** 的系统时钟时，在 `set_pll` 中写倍频/分频寄存器。`freq` 为目标频率，`source` 为参考源编号。

```c
static int foo_set_pll(struct snd_soc_dai *dai, int pll_id, int source,
		       unsigned int freq_in, unsigned int freq_out)
{
	struct foo_priv *priv = snd_soc_component_get_drvdata(dai->component);
	u64 n, k;
	u32 m;

	if (pll_id != 0)
		return -EINVAL;

	/* 示例：freq_out = freq_in * (N + K/2^20) / M —— 依芯片公式替换 */
	m = 2;
	n = div_u64((u64)freq_out * m, freq_in);
	k = ...; /* 小数环路由芯片定义 */

	regmap_write(priv->regmap, REG_PLL_M, m);
	regmap_write(priv->regmap, REG_PLL_N, (u32)n);
	regmap_write(priv->regmap, REG_PLL_K_HI, upper_32_bits(k));
	regmap_write(priv->regmap, REG_PLL_K_LO, lower_32_bits(k));
	regmap_update_bits(priv->regmap, REG_PLL_CTRL, PLL_EN, PLL_EN);
	return 0;
}
```

### 3.4 `hw_params`

根据 **采样率、位宽、通道数** 配置 OSR、滤波器、TDM 宽度、BCLK 分频等。

```c
static int foo_hw_params(struct snd_pcm_substream *substream,
			 struct snd_pcm_hw_params *params,
			 struct snd_soc_dai *dai)
{
	struct foo_priv *priv = snd_soc_component_get_drvdata(dai->component);
	unsigned int rate = params_rate(params);
	unsigned int width = params_width(params);
	unsigned int channels = params_channels(params);
	u8 dfs = 0;
	int bclk_ratio;

	switch (width) {
	case 16:
		dfs = DFS_16BIT;
		break;
	case 24:
	case 32:
		dfs = DFS_32BIT;
		break;
	default:
		return -EINVAL;
	}

	bclk_ratio = width * channels; /* I2S 每帧位数，TDM 时需乘 slot 数 */
	if (priv->sysclk % (rate * bclk_ratio)) {
		dev_err(priv->dev, "cannot derive BCLK from sysclk\n");
		return -EINVAL;
	}

	regmap_update_bits(priv->regmap, REG_DFS, DFS_MASK, dfs);
	regmap_write(priv->regmap, REG_SR, sr_lookup(rate));
	regmap_write(priv->regmap, REG_BCLK_DIV,
		     div_u32(priv->sysclk, rate * bclk_ratio) - 1);
	return 0;
}
```

### 3.5 `set_tdm_slot`

TDM 模式下指定 **slot 宽度、slot 数量、tx/rx mask**。

```c
static int foo_set_tdm_slot(struct snd_soc_dai *dai, unsigned int tx_mask,
			    unsigned int rx_mask, int slots, int slot_width)
{
	struct regmap *map = snd_soc_component_get_drvdata(dai->component);
	unsigned int reg = 0;

	if (slots < 2 || slots > 8)
		return -EINVAL;
	if (slot_width != 16 && slot_width != 32)
		return -EINVAL;

	reg |= (slots - 1) << SLOT_NUM_SHIFT;
	reg |= (slot_width == 32) ? SLOT_W32 : SLOT_W16;
	regmap_write(map, REG_TDM_CFG, reg);
	regmap_write(map, REG_TDM_TXMSK, tx_mask);
	regmap_write(map, REG_TDM_RXMSK, rx_mask);
	return 0;
}
```

### 3.6 `mute_stream` / `digital_mute`

播放启停时软静音，避免 **pop 噪声**。可挂在 DAPM 事件或 `mute_stream`。

```c
static int foo_mute_stream(struct snd_soc_dai *dai, int mute, int stream)
{
	struct regmap *map = snd_soc_component_get_drvdata(dai->component);

	if (stream != SNDRV_PCM_STREAM_PLAYBACK)
		return 0;

	return regmap_update_bits(map, REG_DAC_CTRL, DAC_MUTE,
				  mute ? DAC_MUTE : 0);
}
```

## 4. `dai_fmt` 标志位（与 machine 一致）

常用宏（位于 `include/sound/soc-dai.h`）：

| 掩码 | 含义 |
|------|------|
| `SND_SOC_DAIFMT_I2S` / `LEFT_J` / `RIGHT_J` | 对齐方式 |
| `SND_SOC_DAIFMT_DSP_A` / `DSP_B` | PCM 模式相位 |
| `SND_SOC_DAIFMT_CBP_CFP` | Codec 为 BCLK/Frame 从设备 |
| `SND_SOC_DAIFMT_CBC_CFC` | Codec 为 BCLK/Frame 主设备 |
| `SND_SOC_DAIFMT_NB_NF` 等 | BCLK/LRCK 极性 |

Machine 示例：

```c
.dai_fmt = SND_SOC_DAIFMT_I2S | SND_SOC_DAIFMT_NB_NF |
	   SND_SOC_DAIFMT_CBP_CFP,
```

## 5. 时钟配置实战：BCLK 分频与 PLL 参数表

若 **Codec 作从设备**，BCLK 常由 SoC 根据 `mclk_ratio` 或 `bclk_ratio` 产生。关系近似为：

\[
\text{BCLK} = \text{LRCK} \times N_{\text{slot}} \times W_{\text{slot}}
\]

其中立体声 I2S 常取 \(N_{\text{slot}}=2\)，\(W_{\text{slot}}=\) 每通道有效位宽（常扩展到 32bit BCLK 周期）。

**PLL 参数表示例**（虚构芯片，仅说明用法）：

| MCLK (kHz) | 目标内部 fs 基频 | N | M | 输出 (Hz) |
|------------|------------------|---|---|-----------|
| 12288      | 48k 族           | 1 | 4 | 12288000/4 再经后续分频得到 48k |
| 11289600   | 44.1k 族         | … | … | 与手册表格一致 |

驱动中常用 **查表**：

```c
static const struct pll_preset {
	unsigned int rate;
	u8 n, m, post;
} pll_table[] = {
	{ 48000,  4, 1, 2 },
	{ 44100,  7, 2, 3 },
	{ 96000,  4, 1, 1 },
};

static int foo_pll_apply(struct foo_priv *priv, unsigned int rate)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(pll_table); i++) {
		if (pll_table[i].rate == rate) {
			regmap_write(priv->regmap, REG_PLL_N, pll_table[i].n);
			regmap_write(priv->regmap, REG_PLL_M, pll_table[i].m);
			regmap_write(priv->regmap, REG_PLL_POST, pll_table[i].post);
			return 0;
		}
	}
	return -EINVAL;
}
```

**无 MCLK** 时，部分 Codec 允许 **BCLK 作为 PLL 参考**；需在 `set_sysclk` 中识别 `SND_SOC_CLOCK_IN` 类用法并在 `hw_params` 后根据实际 BCLK 更新 PLL（具体以芯片支持为准）。

## 6. 多 DAI 支持

一颗芯片可有 **HIFI DAI + Voice DAI** 或 **AIF1/AIF2**。做法：`snd_soc_dai_driver foo_dai[]` 声明多个元素，**不同 `.name`**，并在 `set_fmt`/`hw_params` 内用 `dai->id` 或 `dai->name` 分支操作不同寄存器组。

```c
static int foo_set_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	if (dai->id == 0)
		return foo_aif1_set_fmt(dai, fmt);
	if (dai->id == 1)
		return foo_aif2_set_fmt(dai, fmt);
	return -EINVAL;
}

static struct snd_soc_dai_driver foo_dai[] = {
	{ .name = "foo-aif1", .id = 0, .playback = { ... }, .ops = &ops },
	{ .name = "foo-aif2", .id = 1, .capture  = { ... }, .ops = &ops },
};
```

Machine 中为不同 `link` 指定对应 `codec_dai_name`。

## 7. 完整的 `set_fmt` + `hw_params` 组合示例

```c
static const unsigned int foo_rates[] = {
	8000, 11025, 16000, 22050, 32000, 44100, 48000, 96000,
};

static const struct snd_pcm_hw_constraint_list foo_rate_constraints = {
	.count = ARRAY_SIZE(foo_rates),
	.list = foo_rates,
};

static int foo_startup(struct snd_pcm_substream *substream,
		       struct snd_soc_dai *dai)
{
	return snd_pcm_hw_constraint_list(substream->runtime, 0,
					  SNDRV_PCM_HW_PARAM_RATE,
					  &foo_rate_constraints);
}

static const struct snd_soc_dai_ops foo_dai_ops = {
	.startup = foo_startup,
	.set_fmt = foo_set_fmt,
	.set_sysclk = foo_set_sysclk,
	.set_pll = foo_set_pll,
	.hw_params = foo_hw_params,
	.set_tdm_slot = foo_set_tdm_slot,
	.mute_stream = foo_mute_stream,
};
```

## 8. `startup`/`shutdown` 与硬件约束

除 `hw_params` 外，**`startup`** 常用于安装 **`snd_pcm_hw_constraint`**，限制 **通道、rate、period** 组合，避免用户空间选用 **芯片不支持** 的参数而在 `hw_params` 才报错。**`shutdown`** 可做 **统计清零** 或 **撤销动态分配**（尽量少在 shutdown 里做重 I2C 写，以免与 **并发 DAPM** 冲突）。若 Codec 在 **特定 BCLK/LRCK 比** 下才能工作，应在 `startup` 里约束 **`SNDRV_PCM_HW_PARAM_FRAME_BITS`** 或自定义 rule，与 SoC 侧 **对称约束** 配合。

```c
static int foo_startup(struct snd_pcm_substream *substream,
		       struct snd_soc_dai *dai)
{
	/* 示例：强制立体声播放为 2 通道，避免 TDM 模式误用 */
	if (substream->stream == SNDRV_PCM_STREAM_PLAYBACK)
		snd_pcm_hw_constraint_minmax(substream->runtime, 0,
					       SNDRV_PCM_HW_PARAM_CHANNELS,
					       2, 2);
	/* 可选：regmap_read 读一次状态寄存器，验证总线与芯片已唤醒 */
	return 0;
}
```

## 9. `symmetric_rates` 与全双工场景

`dai_driver` 中设置 **`symmetric_rate = 1`** 时，框架会约束 **播放与捕获使用同一采样率**，适用于 **共享 AIF 时钟** 的 Codec。若硬件 **播放与捕获可异步**（双 PLL 或独立接口），则 **勿置位**，否则会导致 **一方无法以独立 rate 打开流**。全双工调试时，若出现 **一侧 underrun 另一侧仍跑**，需检查 **BCLK 主从** 是否与 **I2S 控制器文档** 一致，以及 **`set_fmt` 是否在两侧均被调用成功**。

## 10. 格式标志与硬件波形对应关系（实践备忘）

**I2S** 下，MSB 在 **LRCK 翻转后的第二个 BCLK** 边沿有效（具体以 **Philips 标准与芯片说明** 为准）。**Left_J** 无 **1 BCLK 延迟**，**DSP_A/B** 对应 **PCM 早期/晚期帧同步**。若示波器上 **左右声道反相或错位**，优先调整 **`SND_SOC_DAIFMT_INV_MASK`** 与 **DSP 模式选择**，而不是盲目改 **通道 swap**。**RJ** 需明确 **位宽与有效位对齐**，否则易出现 **直流偏置或动态范围损失**。

## 11. Machine 侧 `set_sysclk` 与 Codec 回调的协作

Machine 或 **通用板级代码** 常在 `hw_params` 前后调用 **`snd_soc_dai_set_sysclk`**，将 **MCLK 频率** 传入 Codec。Codec 的 **`set_sysclk`** 应 **缓存 freq** 并写 **时钟源寄存器**；真正的 **分频比** 往往在 **`hw_params`** 中根据 **rate** 计算。若 SoC 侧 **动态调整 MCLK**（如 `clk_set_rate`），Codec 驱动须 **重新校验** 既有 PLL 表项是否仍适用，必要时在 **params 变更路径** 中 **重配 PLL**。

---

**小结**：DAI 驱动把 **machine 约定的 fmt** 落到寄存器，把 **流的 rate/format/channels** 映射为 **分频、数据格式、TDM 槽位**；**startup 约束** 可减少无效参数组合；**symmetric_rate** 反映 **时钟共享** 事实；示波器与 **DAIFMT 各位** 对应关系是 bring-up 必备技能。多 DAI 用 **数组 + id** 区分接口；时钟与 PLL 以 **手册公式 + 查表** 最稳妥。与 `sound/soc/codecs/` 中成熟驱动及本板 **SoC DAI 驱动** 对照阅读，可快速对齐 **主从、MCLK 与 TDM** 方案。
