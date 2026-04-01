# Codec 驱动在 ASoC 中的结构与实现

## 1. Codec 驱动在 ASoC 中的角色

ALSA SoC（ASoC）将音频子系统拆分为 **Platform（DMA/CPU DAI）**、**Machine（板级连接）** 与 **Codec（ADC/DAC/混音/功放等）** 三层。Codec 驱动负责：通过 I2C/SPI 等总线访问芯片寄存器；向 ASoC 注册 **component**（现代内核统一用 `snd_soc_component` 表示 Codec 侧逻辑）；提供 **DAI**（数字音频接口）操作、**kcontrol** 音量/路由、**DAPM** 电源与通路图；并在 **bias** 与 **runtime PM** 中管理上下电时序。

Machine 驱动通过 `snd_soc_card` 把 Codec 的 DAI 与 CPU DAI 用 `dai_link` 绑在一起；用户空间看到的声卡是三层协作的结果，Codec 驱动不直接创建声卡设备节点，而是通过 component 接入 DAI 与控件体系。

## 2. 整体结构：私有数据与 I2C/SPI Client 驱动

典型做法是在模块内定义 **私有结构体**，保存 `struct device *`、`struct regmap *`、`struct snd_soc_component *` 指针、GPIO、复位脚、时钟句柄及芯片型号等。I2C 设备通过 `struct i2c_driver` 的 `probe`/`remove` 与 `of_match_table`/`id_table` 匹配；SPI 则使用 `struct spi_driver`。

```c
/* 典型私有数据结构（节选） */
struct my_codec_priv {
	struct device *dev;
	struct regmap *regmap;
	struct gpio_desc *reset_gpio;
	struct clk *mclk;
	unsigned int sysclk;
	u8 variant;
};

static const struct regmap_config my_codec_regmap = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = 0xff,
	.cache_type = REGCACHE_RBTREE,
	.volatile_reg = my_codec_volatile_reg,
	.writeable_reg = my_codec_writeable_reg,
	.readable_reg = my_codec_readable_reg,
};
```

`regmap` 抽象了 MMIO/I2C/SPI 访问，便于缓存、调试与批量写；ASoC 强烈推荐 Codec 使用 regmap 与 `snd_soc_component` 集成。

## 3. `snd_soc_component_driver` 详解

`struct snd_soc_component_driver` 描述 Codec 侧行为，常见字段包括：

| 字段 | 作用 |
|------|------|
| `probe` / `remove` | component 绑定/解绑时分配释放与 Codec 相关的软件资源 |
| `suspend` / `resume` | 系统休眠唤醒时保存/恢复关键状态（可与 regcache 配合） |
| `controls` | `snd_kcontrol_new` 数组，音量、枚举、开关等 |
| `dapm_widgets` / `dapm_routes` | DAPM 图：电源域、MUX、Mixer、端点 |
| `set_bias_level` | `SND_SOC_BIAS_ON/PREPARE/STANDBY/OFF` 四级偏置，对应上电/待机/下电序列 |
| `ignore_pmdown_time` | 是否忽略 DAPM 下电延时（部分 Codec 需严格时序则勿随意置位） |
| `use_pmdown_time` | 与 DAPM 下电时间配合 |

`probe` 中通常只做 **不依赖 DAI 已就绪** 的初始化；与采样率相关的配置放在 `hw_params` 等 DAI ops 中。

## 4. Codec Probe 流程（I2C 典型顺序）

1. **I2C probe 入口**：校验 `id`/设备树、分配 `my_codec_priv`。
2. **资源获取**：`devm_gpiod_get_optional`、`devm_clk_get_optional`、解析 `assigned-clocks` 等。
3. **regmap 初始化**：`devm_regmap_init_i2c(i2c, &my_codec_regmap)`，失败则返回负错误码。
4. **芯片硬件复位**：拉低/拉高 RESET 脚或写软复位寄存器，满足 datasheet 最小脉宽。
5. **ID 验证**：读取芯片 ID/版本寄存器，与期望值比对，防止误识别。
6. **component 注册**：`devm_snd_soc_register_component(dev, &soc_component_dev, dai_drv, num_dai)`，将 `snd_soc_dai_driver` 一并注册。

```c
static int my_codec_i2c_probe(struct i2c_client *i2c,
			      const struct i2c_device_id *id)
{
	struct device *dev = &i2c->dev;
	struct my_codec_priv *priv;
	int ret;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;
	priv->dev = dev;
	i2c_set_clientdata(i2c, priv);

	priv->regmap = devm_regmap_init_i2c(i2c, &my_codec_regmap);
	if (IS_ERR(priv->regmap))
		return PTR_ERR(priv->regmap);

	priv->reset_gpio = devm_gpiod_get_optional(dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(priv->reset_gpio))
		return PTR_ERR(priv->reset_gpio);

	if (priv->reset_gpio) {
		gpiod_set_value_cansleep(priv->reset_gpio, 0);
		usleep_range(1000, 2000);
		gpiod_set_value_cansleep(priv->reset_gpio, 1);
		usleep_range(10000, 11000);
	}

	ret = regmap_read(priv->regmap, MY_CODEC_REG_ID, &priv->variant);
	if (ret)
		return ret;
	if ((priv->variant & MY_ID_MASK) != MY_ID_EXPECT)
		return -ENODEV;

	return devm_snd_soc_register_component(dev, &my_codec_component_drv,
					       my_codec_dai,
					       ARRAY_SIZE(my_codec_dai));
}
```

## 5. Remove 与资源释放

使用 `devm_*` 系列 API 时，**remove 往往只需清除非 devm 状态**；若曾 `clk_prepare_enable`，需在 `remove` 或 `component_remove` 中 `clk_disable_unprepare`。`devm_snd_soc_register_component` 会在设备卸载时自动注销 component。若有 **工作队列、mutex 保护的延迟操作**，须在 `remove` 中取消并等待完成，避免 UAF。

## 6. 完整 Codec 驱动框架示例（200+ 行）

下列示例串联 **regmap、component、dai、dapm、bias** 等关键部分，便于对照内核真实驱动裁剪。

```c
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/regmap.h>
#include <sound/soc.h>
#include <sound/tlv.h>

/* 示例 TLV：-127.5dB ~ 0dB，步进 0.5dB（需与芯片手册一致） */
DECLARE_TLV_DB_SCALE(dac_tlv, -12750, 50, 0);

#define MY_RESET		0x00
#define MY_PWR1			0x10
#define MY_PWR2			0x11
#define MY_AIF			0x20
#define MY_VOL_DAC		0x30

struct my_codec_priv {
	struct regmap *regmap;
};

static const struct reg_sequence my_codec_reset_tbl[] = {
	{ MY_RESET, 0x00 },
	{ MY_RESET, 0x80 },
};

static int my_dai_hw_params(struct snd_pcm_substream *substream,
			    struct snd_pcm_hw_params *params,
			    struct snd_soc_dai *dai)
{
	struct snd_soc_component *component = dai->component;
	struct regmap *map = snd_soc_component_get_drvdata(component);
	unsigned int rate = params_rate(params);
	unsigned int width = params_width(params);
	u8 aif = 0;

	switch (params_format(params)) {
	case SNDRV_PCM_FORMAT_S16_LE:
		aif |= 0x0;
		break;
	case SNDRV_PCM_FORMAT_S24_LE:
		aif |= 0x2;
		break;
	default:
		return -EINVAL;
	}

	regmap_update_bits(map, MY_AIF, 0x30, aif);
	/* 根据 rate/width 写分频寄存器（示例占位） */
	if (rate == 48000 && width == 16)
		regmap_write(map, 0x21, 0x40);
	return 0;
}

static int my_dai_set_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	struct snd_soc_component *component = dai->component;
	struct regmap *map = snd_soc_component_get_drvdata(component);
	unsigned int iface = 0;

	switch (fmt & SND_SOC_DAIFMT_FORMAT_MASK) {
	case SND_SOC_DAIFMT_I2S:
		iface |= 0x00;
		break;
	case SND_SOC_DAIFMT_DSP_A:
		iface |= 0x08;
		break;
	default:
		return -EINVAL;
	}

	switch (fmt & SND_SOC_DAIFMT_CLOCK_PROVIDER_MASK) {
	case SND_SOC_DAIFMT_CBC_CFC:
		iface |= 0x40; /* codec BCLK/LRCK provider */
		break;
	case SND_SOC_DAIFMT_CBP_CFP:
		iface |= 0x00;
		break;
	default:
		return -EINVAL;
	}

	return regmap_update_bits(map, MY_AIF, 0x78, iface);
}

static const struct snd_soc_dai_ops my_dai_ops = {
	.hw_params = my_dai_hw_params,
	.set_fmt = my_dai_set_fmt,
};

static struct snd_soc_dai_driver my_dai[] = {
	{
		.name = "my-codec-hifi",
		.playback = {
			.stream_name = "Playback",
			.channels_min = 1,
			.channels_max = 2,
			.rates = SNDRV_PCM_RATE_48000,
			.formats = SNDRV_PCM_FMTBIT_S16_LE | SNDRV_PCM_FMTBIT_S24_LE,
		},
		.capture = {
			.stream_name = "Capture",
			.channels_min = 1,
			.channels_max = 2,
			.rates = SNDRV_PCM_RATE_48000,
			.formats = SNDRV_PCM_FMTBIT_S16_LE,
		},
		.ops = &my_dai_ops,
	},
};

static const char * const mux_text[] = { "Line", "Mic", "DMic" };
static SOC_ENUM_SINGLE_DECL(mux_enum, MY_PWR2, 0, mux_text);

static const struct snd_kcontrol_new my_controls[] = {
	SOC_SINGLE_TLV("DAC Playback Volume", MY_VOL_DAC, 0, 127, 0, dac_tlv),
	SOC_ENUM("Input Mux", mux_enum),
};

static const struct snd_soc_dapm_widget my_dapm_widgets[] = {
	SND_SOC_DAPM_SUPPLY("AVDD", MY_PWR1, 0, 0, NULL, 0),
	SND_SOC_DAPM_DAC("DAC", NULL, MY_PWR1, 1, 0),
	SND_SOC_DAPM_OUTPUT("OUT"),
};

static const struct snd_soc_dapm_route my_dapm_routes[] = {
	{ "DAC", NULL, "AVDD", NULL },
	{ "OUT", NULL, "DAC", NULL },
};

static int my_set_bias_level(struct snd_soc_component *component,
			     enum snd_soc_bias_level level)
{
	struct regmap *map = snd_soc_component_get_drvdata(component);

	switch (level) {
	case SND_SOC_BIAS_ON:
	case SND_SOC_BIAS_PREPARE:
		regmap_update_bits(map, MY_PWR1, 0x01, 0x01);
		break;
	case SND_SOC_BIAS_STANDBY:
		regmap_update_bits(map, MY_PWR1, 0x01, 0x00);
		break;
	case SND_SOC_BIAS_OFF:
		regmap_write(map, MY_PWR1, 0x00);
		break;
	}
	return 0;
}

static int my_component_probe(struct snd_soc_component *component)
{
	struct my_codec_priv *priv = dev_get_drvdata(component->dev);
	struct regmap *map = priv->regmap;

	snd_soc_component_set_drvdata(component, map);
	snd_soc_component_init_regmap(component, map);
	return regmap_multi_reg_write(map, my_codec_reset_tbl,
				      ARRAY_SIZE(my_codec_reset_tbl));
}

static void my_component_remove(struct snd_soc_component *component)
{
	/* 可选：关断所有模块 */
}

static struct snd_soc_component_driver my_component_drv = {
	.name = "my-codec",
	.probe = my_component_probe,
	.remove = my_component_remove,
	.set_bias_level = my_set_bias_level,
	.controls = my_controls,
	.num_controls = ARRAY_SIZE(my_controls),
	.dapm_widgets = my_dapm_widgets,
	.num_dapm_widgets = ARRAY_SIZE(my_dapm_widgets),
	.dapm_routes = my_dapm_routes,
	.num_dapm_routes = ARRAY_SIZE(my_dapm_routes),
	.suspend_bias_off = 1,
	.idle_bias_on = 1,
};

static bool my_volatile(struct device *dev, unsigned int reg)
{
	return reg == MY_RESET;
}

static const struct regmap_config my_regmap_cfg = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = 0x7f,
	.cache_type = REGCACHE_RBTREE,
	.volatile_reg = my_volatile,
};

static int my_i2c_probe(struct i2c_client *i2c,
			const struct i2c_device_id *id)
{
	struct my_codec_priv *priv;
	int ret;
	unsigned int val;

	priv = devm_kzalloc(&i2c->dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;
	i2c_set_clientdata(i2c, priv);

	priv->regmap = devm_regmap_init_i2c(i2c, &my_regmap_cfg);
	if (IS_ERR(priv->regmap))
		return PTR_ERR(priv->regmap);

	ret = regmap_read(priv->regmap, MY_RESET, &val);
	if (ret)
		return ret;

	dev_set_drvdata(&i2c->dev, priv);
	return devm_snd_soc_register_component(&i2c->dev, &my_component_drv,
					       my_dai, ARRAY_SIZE(my_dai));
}

static const struct i2c_device_id my_i2c_id[] = {
	{ "my-codec", 0 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, my_i2c_id);

static struct i2c_driver my_i2c_driver = {
	.driver = {
		.name = "my-codec",
	},
	.probe = my_i2c_probe,
	.id_table = my_i2c_id,
};
module_i2c_driver(my_i2c_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Example ASoC codec skeleton");
```

说明：`snd_soc_component_init_regmap` 将 regmap 挂到 component 上，便于 DAPM 与通用读写；`dac_tlv` 需在文件中用 `DECLARE_TLV_DB_SCALE` 等定义（见音量专题文档）。

## 7. 内核参考驱动（sound/soc/codecs/）

学习与对照时建议阅读：

- **wm8960.c**：经典 I2C Codec，`snd_soc_component_driver` + 简单 DAPM，适合理解基础控件与 bias。
- **es8316.c**：常用低功耗 Codec，regmap、多路电源与 jack 相关逻辑清晰。
- **rt5682.c**：较新驱动，含 jack 检测、多 DAI、丰富控件，适合看复杂状态机。
- **cs42l42.c**：I2C + 完整 DAPM/路由，偏 Hi-Fi 类配置，适合研究通路精细控制。

阅读时重点对照：**probe 里 regmap 与 ID 检测**、`dai_ops` 与 `set_fmt`/`hw_params`、**DAPM widget 命名与 route 与 machine 端 `snd_soc_dapm_link_*` 的衔接**。

## 8. SPI 总线上的 Codec 与 `devm_regmap_init_spi`

部分高分辨率 DAC 或多通道 Codec 使用 SPI。与 I2C 相比，SPI 往往 **时钟更高、吞吐更大**，但需正确配置 **mode（CPOL/CPHA）** 与 **最大频率**。regmap 侧使用 `devm_regmap_init_spi(spi, cfg)`，`reg_bits`/`val_bits` 仍与协议无关，由芯片手册决定。Probe 流程与 I2C 平行：**分配私有数据 → 初始化 regmap → 复位与读 ID → `devm_snd_soc_register_component`**。若 SPI 控制器在 suspend 时关闭，须在 **`suspend`/`resume`** 或 **runtime PM** 中保证 **首次寄存器访问前总线已恢复**，否则会出现 **probe 成功但播放时 I/O 错误** 的现象。

```c
static int my_codec_spi_probe(struct spi_device *spi)
{
	struct my_codec_priv *priv;
	int ret;

	priv = devm_kzalloc(&spi->dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;
	spi_set_drvdata(spi, priv);

	spi->bits_per_word = 8;
	spi->mode = SPI_MODE_0;
	ret = spi_setup(spi);
	if (ret)
		return ret;

	priv->regmap = devm_regmap_init_spi(spi, &my_codec_regmap);
	if (IS_ERR(priv->regmap))
		return PTR_ERR(priv->regmap);

	dev_set_drvdata(&spi->dev, priv);
	return devm_snd_soc_register_component(&spi->dev, &my_component_drv,
					       my_dai, ARRAY_SIZE(my_dai));
}
```

## 9. `regmap` 缓存、`volatile_reg` 与调试

`cache_type` 常取 **`REGCACHE_RBTREE`** 或 **`REGCACHE_FLAT`**（寄存器数量很少时）。对 **只读状态、上电即变、或读后清标志** 的寄存器，应在 **`volatile_reg`** 中返回 true，避免缓存与硬件不一致。对 **只写寄存器**（写脉冲类）可配合 **`writeable_reg`** 限制误读。开启内核 **`CONFIG_REGMAP`** 相关 debugfs 后，可在运行时查看 **寄存器缓存与硬件差异**；配合 **`regmap_bulk_write`** 可减少耳机上电序列中的 **总线抖动**。

```c
static bool my_codec_volatile_reg(struct device *dev, unsigned int reg)
{
	switch (reg) {
	case REG_IRQ_STS:
	case REG_HP_DET:
		return true;
	default:
		return false;
	}
}
```

## 10. 常见 Probe 失败与排查思路

**I2C `-ENODEV`（ID 不匹配）**：检查 **地址、复位时序、电源时序**；确认 **probe 前 AVDD 已稳定**。**`-EPROBE_DEFER`**：时钟或 regulator 尚未注册，应 **返回 DEFER** 而非吞掉错误。**regmap 初始化失败**：核对 **`max_register`** 与 **7 位/8 位地址** 及 **I2C 控制器仲裁**。**component 注册后无声**：多为 **machine 未绑定** 或 **dai_name 拼写不一致**，需在 `snd_soc_card` 的 `dai_link` 中逐项核对。旧内核中的 **`snd_soc_codec_driver` 已逐步被 component 模型取代**，新驱动应 **避免复制过时模板**，以 **`snd_soc_component_driver` + `devm_snd_soc_register_component`** 为准。

---

**小结**：Codec 驱动在 ASoC 中通过 **component + dai + regmap** 接入体系；probe 顺序强调 **总线设备 → regmap → 硬件复位与 ID → 注册 component**；`snd_soc_component_driver` 集中承载控件、DAPM、bias 与生命周期回调。SPI 与 I2C 仅在 **总线适配层** 不同，上层 **DAI/DAPM/bias** 逻辑可高度复用。结合 **volatile 寄存器标注、缓存策略与 debugfs**，可显著缩短 bring-up 周期。掌握上述骨架后，再对照 **wm8960、es8316、rt5682、cs42l42** 等参考实现填充寄存器与电源时序，即可稳定落地产品驱动。
