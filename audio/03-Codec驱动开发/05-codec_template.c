// SPDX-License-Identifier: GPL-2.0-only
/*
 * TODO: Replace "codec_template" with your codec marketing name in comments/strings.
 *
 * Linux ASoC Codec driver template (I2C + regmap).
 * Customize register map, DAPM graph, DAI caps, and power sequencing per datasheet.
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/bitops.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>
#include <linux/slab.h>

#include <sound/core.h>
#include <sound/pcm.h>
#include <sound/pcm_params.h>
#include <sound/soc.h>
#include <sound/tlv.h>

/* -------------------------------------------------------------------------- */
/* 2. Register address macros (TODO: align with vendor datasheet)             */
/* -------------------------------------------------------------------------- */

#define REG_CODEC_RESET		0x00
#define REG_CODEC_ID		0x01
#define REG_POWER_CTRL0		0x02
#define REG_POWER_CTRL1		0x03
#define REG_CLK_CTRL0		0x04
#define REG_CLK_CTRL1		0x05
#define REG_PLL_CTRL0		0x06
#define REG_PLL_CTRL1		0x07
#define REG_PLL_CTRL2		0x08
#define REG_I2S_FMT		0x09
#define REG_DAC_CTRL0		0x0A
#define REG_DAC_CTRL1		0x0B
#define REG_ADC_CTRL0		0x0C
#define REG_ADC_CTRL1		0x0D
#define REG_MIXER_L		0x10
#define REG_MIXER_R		0x11
#define REG_PGA_IN1		0x12
#define REG_PGA_IN2		0x13
#define REG_HP_VOL_L		0x14
#define REG_HP_VOL_R		0x15
#define REG_SPK_VOL		0x16
#define REG_ADC_VOL_L		0x18
#define REG_ADC_VOL_R		0x19
#define REG_STATUS		0xFE
#define REG_MAX			0xFF

#define RESET_MAGIC		0x5A	/* TODO: chip-specific soft reset value */

/* Bit masks TODO */
#define PWR_CODEC_EN		BIT(0)
#define PWR_PLL_EN		BIT(1)
#define PWR_DAC_EN		BIT(2)
#define PWR_ADC_EN		BIT(3)

/* -------------------------------------------------------------------------- */
/* 3. regmap_config                                                           */
/* -------------------------------------------------------------------------- */

static bool codec_volatile_register(struct device *dev, unsigned int reg)
{
	switch (reg) {
	case REG_CODEC_RESET:
	case REG_STATUS:
		return true;
	default:
		return false;
	}
}

static bool codec_readable_register(struct device *dev, unsigned int reg)
{
	/* TODO: mark write-only or reserved ranges as non-readable */
	if (reg > REG_MAX)
		return false;
	return true;
}

static bool codec_writeable_register(struct device *dev, unsigned int reg)
{
	/* TODO: read-only ID/status */
	if (reg == REG_CODEC_ID || reg == REG_STATUS)
		return false;
	return true;
}

static const struct regmap_config codec_regmap_config = {
	.reg_bits = 8,
	.val_bits = 8,
	.max_register = REG_MAX,
	.cache_type = REGCACHE_RBTREE,
	.volatile_reg = codec_volatile_register,
	.readable_reg = codec_readable_register,
	.writeable_reg = codec_writeable_register,
};

/* -------------------------------------------------------------------------- */
/* 4. Private data                                                            */
/* -------------------------------------------------------------------------- */

struct codec_priv {
	struct regmap *regmap;
	struct clk *mclk;
	struct gpio_desc *reset_gpio;
	struct regulator_bulk_data supplies[4]; /* TODO: count + names */
	unsigned int fmt;
	unsigned int sysclk;
	unsigned int pll_in;
	/* TODO: add jack detection, additional clocks, etc. */
};

/* -------------------------------------------------------------------------- */
/* 5. I2C register access helpers (optional thin wrappers)                    */
/* -------------------------------------------------------------------------- */

static int codec_read(struct codec_priv *priv, unsigned int reg, unsigned int *val)
{
	return regmap_read(priv->regmap, reg, val);
}

static int codec_write(struct codec_priv *priv, unsigned int reg, unsigned int val)
{
	return regmap_write(priv->regmap, reg, val);
}

static int codec_update_bits(struct codec_priv *priv, unsigned int reg,
			     unsigned int mask, unsigned int val)
{
	return regmap_update_bits(priv->regmap, reg, mask, val);
}

/* -------------------------------------------------------------------------- */
/* 6. Power sequence                                                          */
/* -------------------------------------------------------------------------- */

static int codec_power_on(struct snd_soc_component *component)
{
	struct codec_priv *priv = snd_soc_component_get_drvdata(component);
	int ret;

	/* TODO: order per datasheet: AVDD before DVDD, etc. */
	ret = regulator_bulk_enable(ARRAY_SIZE(priv->supplies), priv->supplies);
	if (ret)
		return ret;

	if (priv->reset_gpio) {
		gpiod_set_value_cansleep(priv->reset_gpio, 0);
		usleep_range(1000, 2000);
		gpiod_set_value_cansleep(priv->reset_gpio, 1);
		usleep_range(5000, 10000);
	}

	/* TODO: optional register soft reset */
	ret = codec_write(priv, REG_CODEC_RESET, RESET_MAGIC);
	if (ret)
		goto err_supply;

	if (priv->mclk) {
		ret = clk_prepare_enable(priv->mclk);
		if (ret)
			goto err_supply;
	}

	return 0;

err_supply:
	regulator_bulk_disable(ARRAY_SIZE(priv->supplies), priv->supplies);
	return ret;
}

static void codec_power_off(struct snd_soc_component *component)
{
	struct codec_priv *priv = snd_soc_component_get_drvdata(component);

	if (priv->mclk)
		clk_disable_unprepare(priv->mclk);

	/* TODO: mute outputs / safe shutdown sequence */
	codec_update_bits(priv, REG_POWER_CTRL0,
			  PWR_CODEC_EN | PWR_DAC_EN | PWR_ADC_EN, 0);

	if (priv->reset_gpio)
		gpiod_set_value_cansleep(priv->reset_gpio, 0);

	regulator_bulk_disable(ARRAY_SIZE(priv->supplies), priv->supplies);
}

/* -------------------------------------------------------------------------- */
/* 7. TLV dB scales (TODO: match datasheet dB/step)                           */
/* -------------------------------------------------------------------------- */

static const DECLARE_TLV_DB_SCALE(dac_tlv_db, -12750, 50, 1);
static const DECLARE_TLV_DB_SCALE(adc_tlv_db, -1200, 50, 0);
static const DECLARE_TLV_DB_SCALE(pga_tlv_db, -1200, 75, 0);

/* -------------------------------------------------------------------------- */
/* 8. snd_kcontrol_new controls                                               */
/* -------------------------------------------------------------------------- */

static const struct snd_kcontrol_new codec_controls[] = {
	SOC_DOUBLE_R_TLV("DAC Playback Volume", REG_HP_VOL_L, REG_HP_VOL_R,
			   0, 0xff, 0, dac_tlv_db),
	SOC_DOUBLE_R_TLV("ADC Capture Volume", REG_ADC_VOL_L, REG_ADC_VOL_R,
			   0, 0xff, 0, adc_tlv_db),
	SOC_DOUBLE_R_TLV("PGA Capture Volume", REG_PGA_IN1, REG_PGA_IN2,
			   0, 0x3f, 0, pga_tlv_db),
	SOC_SINGLE("DAC Switch", REG_DAC_CTRL0, 0, 1, 0),
	SOC_SINGLE("ADC Switch", REG_ADC_CTRL0, 0, 1, 0),
	/* TODO: SOC_ENUM for input mux / sample width / de-emphasis */
};

/* -------------------------------------------------------------------------- */
/* 9. DAPM widgets                                                            */
/* -------------------------------------------------------------------------- */

static const struct snd_soc_dapm_widget codec_dapm_widgets[] = {
	SND_SOC_DAPM_INPUT("LIN1"),
	SND_SOC_DAPM_INPUT("LIN2"),
	SND_SOC_DAPM_INPUT("MIC1"),
	SND_SOC_DAPM_INPUT("MIC2"),

	SND_SOC_DAPM_PGA("PGA1", REG_POWER_CTRL1, 0, 0, NULL, 0),
	SND_SOC_DAPM_PGA("PGA2", REG_POWER_CTRL1, 1, 0, NULL, 0),

	SND_SOC_DAPM_ADC("ADC", NULL, REG_POWER_CTRL0, 3, 0),
	SND_SOC_DAPM_DAC("DAC", NULL, REG_POWER_CTRL0, 2, 0),

	SND_SOC_DAPM_MIXER("Left Mixer", REG_MIXER_L, 0, 0, NULL, 0),
	SND_SOC_DAPM_MIXER("Right Mixer", REG_MIXER_R, 0, 0, NULL, 0),

	/* TODO: SND_SOC_DAPM_MUX / SND_SOC_DAPM_SUPPLY for PLL, charge pump, etc. */

	SND_SOC_DAPM_OUTPUT("HPOUTL"),
	SND_SOC_DAPM_OUTPUT("HPOUTR"),
	SND_SOC_DAPM_OUTPUT("SPKOUT"),
};

/* -------------------------------------------------------------------------- */
/* 10. DAPM routes                                                            */
/* -------------------------------------------------------------------------- */

static const struct snd_soc_dapm_route codec_dapm_routes[] = {
	{ "PGA1", NULL, "MIC1" },
	{ "PGA2", NULL, "MIC2" },
	{ "ADC", NULL, "PGA1" },
	{ "ADC", NULL, "PGA2" },
	{ "Left Mixer", NULL, "DAC" },
	{ "Right Mixer", NULL, "DAC" },
	{ "HPOUTL", NULL, "Left Mixer" },
	{ "HPOUTR", NULL, "Right Mixer" },
	{ "SPKOUT", NULL, "Right Mixer" },
	/* TODO: add LIN->mixer, output mux->SPK, sidetone, etc. */
};

/* -------------------------------------------------------------------------- */
/* 11. snd_soc_dai_ops                                                        */
/* -------------------------------------------------------------------------- */

static int codec_set_fmt(struct snd_soc_dai *dai, unsigned int fmt)
{
	struct codec_priv *priv = snd_soc_component_get_drvdata(dai->component);
	unsigned int iface = 0;

	/* TODO: program REG_I2S_FMT from fmt (DSP_A/B, L/R, I2S) */
	switch (fmt & SND_SOC_DAIFMT_FORMAT_MASK) {
	case SND_SOC_DAIFMT_I2S:
		iface |= 0x00; /* TODO */
		break;
	case SND_SOC_DAIFMT_DSP_A:
		iface |= 0x01; /* TODO */
		break;
	default:
		return -EINVAL;
	}

	priv->fmt = fmt;
	return codec_update_bits(priv, REG_I2S_FMT, 0x0F, iface);
}

static int codec_hw_params(struct snd_soc_dai *dai,
			   struct snd_pcm_hw_params *params)
{
	struct codec_priv *priv = snd_soc_component_get_drvdata(dai->component);
	unsigned int width = params_width(params);
	unsigned int rate = params_rate(params);

	/* TODO: set BCLK/LRCLK ratio, word length, master/slave */
	dev_dbg(dai->dev, "TODO hw_params: %u Hz, %u bits\n", rate, width);
	return 0;
}

static int codec_set_sysclk(struct snd_soc_dai *dai, int clk_id,
			    unsigned int freq, int dir)
{
	struct codec_priv *priv = snd_soc_component_get_drvdata(dai->component);

	priv->sysclk = freq;
	/* TODO: select MCLK source / divider in REG_CLK_CTRL* */
	return 0;
}

static int codec_set_pll(struct snd_soc_dai *dai, int pll_id, int source,
			 unsigned int freq_in, unsigned int freq_out)
{
	struct codec_priv *priv = snd_soc_component_get_drvdata(dai->component);

	priv->pll_in = freq_in;
	/* TODO: compute N/M/K and write REG_PLL_CTRL* */
	dev_dbg(dai->dev, "TODO pll: in=%u out=%u\n", freq_in, freq_out);
	return 0;
}

static int codec_mute_stream(struct snd_soc_dai *dai, int mute, int stream)
{
	struct codec_priv *priv = snd_soc_component_get_drvdata(dai->component);
	unsigned int mask = stream == SNDRV_PCM_STREAM_PLAYBACK ? PWR_DAC_EN : PWR_ADC_EN;

	return codec_update_bits(priv, REG_POWER_CTRL0, mask, mute ? 0 : mask);
}

static const struct snd_soc_dai_ops codec_dai_ops = {
	.set_fmt	= codec_set_fmt,
	.hw_params	= codec_hw_params,
	.set_sysclk	= codec_set_sysclk,
	.set_pll	= codec_set_pll,
	.mute_stream	= codec_mute_stream,
};

/* -------------------------------------------------------------------------- */
/* 12. snd_soc_dai_driver                                                     */
/* -------------------------------------------------------------------------- */

static struct snd_soc_dai_driver codec_dai = {
	.name = "codec-template-hifi",
	.playback = {
		.stream_name	= "Playback",
		.channels_min	= 1,
		.channels_max	= 2,
		.rates		= SNDRV_PCM_RATE_8000_96000,
		.formats	= SNDRV_PCM_FMTBIT_S16_LE |
				  SNDRV_PCM_FMTBIT_S24_LE, /* TODO */
	},
	.capture = {
		.stream_name	= "Capture",
		.channels_min	= 1,
		.channels_max	= 2,
		.rates		= SNDRV_PCM_RATE_8000_48000,
		.formats	= SNDRV_PCM_FMTBIT_S16_LE,
	},
	.ops = &codec_dai_ops,
};

/* -------------------------------------------------------------------------- */
/* 13. set_bias_level                                                         */
/* -------------------------------------------------------------------------- */

static int codec_set_bias_level(struct snd_soc_component *component,
				enum snd_soc_bias_level level)
{
	struct codec_priv *priv = snd_soc_component_get_drvdata(component);

	switch (level) {
	case SND_SOC_BIAS_ON:
		break;
	case SND_SOC_BIAS_PREPARE:
		break;
	case SND_SOC_BIAS_STANDBY:
		codec_update_bits(priv, REG_POWER_CTRL0, PWR_CODEC_EN, PWR_CODEC_EN);
		break;
	case SND_SOC_BIAS_OFF:
		codec_update_bits(priv, REG_POWER_CTRL0, PWR_CODEC_EN, 0);
		break;
	}
	return 0;
}

/* -------------------------------------------------------------------------- */
/* 14. snd_soc_component_driver                                             */
/* -------------------------------------------------------------------------- */

static int codec_component_probe(struct snd_soc_component *component)
{
	/* TODO: optional init sequence not tied to bias */
	return codec_power_on(component);
}

static void codec_component_remove(struct snd_soc_component *component)
{
	codec_power_off(component);
}

static const struct snd_soc_component_driver soc_component_dev_codec = {
	.probe			= codec_component_probe,
	.remove			= codec_component_remove,
	.set_bias_level		= codec_set_bias_level,
	.controls		= codec_controls,
	.num_controls		= ARRAY_SIZE(codec_controls),
	.dapm_widgets		= codec_dapm_widgets,
	.num_dapm_widgets	= ARRAY_SIZE(codec_dapm_widgets),
	.dapm_routes		= codec_dapm_routes,
	.num_dapm_routes	= ARRAY_SIZE(codec_dapm_routes),
	.idle_bias_on		= 1,
	.use_pmdown_time	= 1,
	.endianness		= 1,
};

/* -------------------------------------------------------------------------- */
/* 15. I2C probe / remove                                                     */
/* -------------------------------------------------------------------------- */

static int codec_i2c_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct codec_priv *priv;
	unsigned int val;
	int ret;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	i2c_set_clientdata(client, priv);

	priv->regmap = devm_regmap_init_i2c(client, &codec_regmap_config);
	if (IS_ERR(priv->regmap))
		return PTR_ERR(priv->regmap);

	/* TODO: supply names must match DT / board design */
	priv->supplies[0].supply = "avdd";
	priv->supplies[1].supply = "dvdd";
	priv->supplies[2].supply = "hpvdd";
	priv->supplies[3].supply = "micvdd";
	ret = devm_regulator_bulk_get(dev, ARRAY_SIZE(priv->supplies),
				      priv->supplies);
	if (ret)
		return dev_err_probe(dev, ret, "Failed to get regulators\n");

	priv->mclk = devm_clk_get_optional(dev, "mclk");
	if (IS_ERR(priv->mclk))
		return PTR_ERR(priv->mclk);

	priv->reset_gpio = devm_gpiod_get_optional(dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(priv->reset_gpio))
		return PTR_ERR(priv->reset_gpio);

	ret = regulator_bulk_enable(ARRAY_SIZE(priv->supplies), priv->supplies);
	if (ret)
		return ret;

	if (priv->mclk) {
		ret = clk_prepare_enable(priv->mclk);
		if (ret)
			goto err_reg;
	}

	ret = codec_read(priv, REG_CODEC_ID, &val);
	if (ret) {
		dev_err(dev, "Failed to read chip ID: %d\n", ret);
		goto err_clk;
	}
	/* TODO: compare val with expected chip ID mask */
	dev_info(dev, "Codec ID register: 0x%02x\n", val);

	if (priv->mclk)
		clk_disable_unprepare(priv->mclk);
	regulator_bulk_disable(ARRAY_SIZE(priv->supplies), priv->supplies);

	ret = devm_snd_soc_register_component(dev, &soc_component_dev_codec,
					      &codec_dai, 1);
	if (ret)
		return ret;

	/* TODO: if codec is also regmap IRQ based, register here */
	return 0;

err_clk:
	if (priv->mclk)
		clk_disable_unprepare(priv->mclk);
err_reg:
	regulator_bulk_disable(ARRAY_SIZE(priv->supplies), priv->supplies);
	return ret;
}

static void codec_i2c_remove(struct i2c_client *client)
{
	/* devm_* unwinds; add explicit cleanup here if needed */
}

/* -------------------------------------------------------------------------- */
/* 16. of_match_table / i2c_device_id                                         */
/* -------------------------------------------------------------------------- */

static const struct of_device_id codec_of_match[] = {
	{ .compatible = "vendor,codec-template" }, /* TODO */
	{ }
};
MODULE_DEVICE_TABLE(of, codec_of_match);

static const struct i2c_device_id codec_i2c_id[] = {
	{ "codec_template", 0 }, /* TODO */
	{ }
};
MODULE_DEVICE_TABLE(i2c, codec_i2c_id);

static struct i2c_driver codec_i2c_driver = {
	.driver = {
		.name = "codec_template", /* TODO */
		.of_match_table = codec_of_match,
	},
	.probe_new = codec_i2c_probe,
	.remove = codec_i2c_remove,
	.id_table = codec_i2c_id,
};

/* -------------------------------------------------------------------------- */
/* 17. module_i2c_driver                                                      */
/* -------------------------------------------------------------------------- */

module_i2c_driver(codec_i2c_driver);

MODULE_AUTHOR("TODO: Your Name");
MODULE_DESCRIPTION("TODO: ASoC driver for XYZ Codec");
MODULE_LICENSE("GPL");
