// SPDX-License-Identifier: GPL-2.0
/*
 * Camera Sensor Driver Template
 *
 * 使用说明：
 *   1. 全局替换 "template_sensor" 为你的 Sensor 名称（如 "ov13b10"）
 *   2. 全局替换 "TEMPLATE_SENSOR" 为大写名称（如 "OV13B10"）
 *   3. 替换 Chip ID、I2C 地址、寄存器定义
 *   4. 替换初始化寄存器列表（从 FAE 获取）
 *   5. 调整 Mode 定义和控制项参数
 *   6. 调整上电时序
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/pm_runtime.h>
#include <linux/regmap.h>
#include <linux/regulator/consumer.h>

#include <media/media-entity.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-event.h>
#include <media/v4l2-fwnode.h>
#include <media/v4l2-subdev.h>

/* ============================================================
 * Sensor 寄存器定义 — 根据 Datasheet 修改
 * ============================================================ */

/* Chip ID */
#define TEMPLATE_SENSOR_CHIP_ID_H_REG   0x300A
#define TEMPLATE_SENSOR_CHIP_ID_L_REG   0x300B
#define TEMPLATE_SENSOR_CHIP_ID         0xXXXX  /* TODO: 替换为实际 Chip ID */

/* Mode Select */
#define TEMPLATE_SENSOR_REG_MODE_SELECT 0x0100
#define TEMPLATE_SENSOR_MODE_STANDBY    0x00
#define TEMPLATE_SENSOR_MODE_STREAMING  0x01

/* Software Reset */
#define TEMPLATE_SENSOR_REG_SW_RESET    0x0103
#define TEMPLATE_SENSOR_SW_RESET_VAL    0x01

/* Group Hold */
#define TEMPLATE_SENSOR_REG_GROUP_HOLD  0x0104

/* Exposure (示例: 16bit，具体格式参考 datasheet) */
#define TEMPLATE_SENSOR_REG_EXPOSURE_H  0x0202
#define TEMPLATE_SENSOR_REG_EXPOSURE_L  0x0203
#define TEMPLATE_SENSOR_EXPOSURE_MIN    4
#define TEMPLATE_SENSOR_EXPOSURE_MARGIN 8

/* Analog Gain */
#define TEMPLATE_SENSOR_REG_AGAIN_H     0x0204
#define TEMPLATE_SENSOR_REG_AGAIN_L     0x0205
#define TEMPLATE_SENSOR_AGAIN_MIN       0x0010
#define TEMPLATE_SENSOR_AGAIN_MAX       0x00F0
#define TEMPLATE_SENSOR_AGAIN_STEP      1
#define TEMPLATE_SENSOR_AGAIN_DEFAULT   0x0010

/* Digital Gain */
#define TEMPLATE_SENSOR_REG_DGAIN_H     0x020E
#define TEMPLATE_SENSOR_REG_DGAIN_L     0x020F
#define TEMPLATE_SENSOR_DGAIN_MIN       0x0100
#define TEMPLATE_SENSOR_DGAIN_MAX       0x0FFF
#define TEMPLATE_SENSOR_DGAIN_STEP      1
#define TEMPLATE_SENSOR_DGAIN_DEFAULT   0x0100

/* VTS (Frame Length Lines) */
#define TEMPLATE_SENSOR_REG_VTS_H       0x0340
#define TEMPLATE_SENSOR_REG_VTS_L       0x0341

/* HTS (Line Length Pixels) */
#define TEMPLATE_SENSOR_REG_HTS_H       0x0342
#define TEMPLATE_SENSOR_REG_HTS_L       0x0343

/* Test Pattern */
#define TEMPLATE_SENSOR_REG_TEST_PATTERN 0x0600

/* Flip/Mirror */
#define TEMPLATE_SENSOR_REG_ORIENTATION 0x0101
#define TEMPLATE_SENSOR_HFLIP_BIT       BIT(0)
#define TEMPLATE_SENSOR_VFLIP_BIT       BIT(1)

/* MCLK */
#define TEMPLATE_SENSOR_MCLK_FREQ       24000000

/* ============================================================
 * 寄存器初始化列表 — 从 FAE 获取并替换
 * ============================================================ */

static const struct reg_sequence template_sensor_global_regs[] = {
	/* TODO: 替换为 FAE 提供的全局初始化寄存器列表 */
	{ 0x0103, 0x01 },  /* Software Reset */
	/* 注意：reset 后需要延时，regmap_multi_reg_write 不支持延时
	 * 如需延时，拆分为多次写入并在中间加 msleep */
};

static const struct reg_sequence template_sensor_mode0_regs[] = {
	/* TODO: 替换为 Mode 0 (全分辨率) 的寄存器列表 */
	/* 包含：PLL 配置、窗口设置、timing 参数等 */
};

static const struct reg_sequence template_sensor_mode1_regs[] = {
	/* TODO: 替换为 Mode 1 (如 1080p) 的寄存器列表 */
};

/* ============================================================
 * Mode 定义
 * ============================================================ */

struct template_sensor_mode {
	u32 width;
	u32 height;
	u32 hts;
	u32 vts_def;
	u32 vts_min;
	u32 link_freq_index;
	u32 bpp;
	const struct reg_sequence *reg_list;
	u32 num_regs;
};

/* TODO: 根据实际情况计算 link frequency */
static const s64 template_sensor_link_freq_menu[] = {
	360000000,  /* Mode 0: 全分辨率 */
	180000000,  /* Mode 1: 1080p */
};

static const struct template_sensor_mode template_sensor_modes[] = {
	/* Mode 0: 全分辨率 */
	{
		.width = 4208,       /* TODO: 替换为实际输出宽度 */
		.height = 3120,      /* TODO: 替换为实际输出高度 */
		.hts = 4704,         /* TODO: 替换为实际 HTS */
		.vts_def = 3200,     /* TODO: 替换为实际 VTS */
		.vts_min = 3200,
		.link_freq_index = 0,
		.bpp = 10,
		.reg_list = template_sensor_mode0_regs,
		.num_regs = ARRAY_SIZE(template_sensor_mode0_regs),
	},
	/* Mode 1: 1920x1080 */
	{
		.width = 1920,
		.height = 1080,
		.hts = 2500,
		.vts_def = 1280,
		.vts_min = 1200,
		.link_freq_index = 1,
		.bpp = 10,
		.reg_list = template_sensor_mode1_regs,
		.num_regs = ARRAY_SIZE(template_sensor_mode1_regs),
	},
};

/* Test Pattern Menu */
static const char * const template_sensor_test_pattern_menu[] = {
	"Disabled",
	"Color Bar",
	"Color Bar FADE",
	"Random Data",
	"Black",
	"White",
};

/* ============================================================
 * 私有数据结构
 * ============================================================ */

#define TEMPLATE_SENSOR_NUM_SUPPLIES  3

static const char * const template_sensor_supply_names[] = {
	"avdd",    /* Analog 2.8V */
	"dvdd",    /* Digital Core 1.2V */
	"dovdd",   /* IO 1.8V */
};

struct template_sensor_priv {
	struct i2c_client *client;
	struct regmap *regmap;

	struct v4l2_subdev subdev;
	struct media_pad pad;

	struct clk *mclk;
	u32 mclk_freq;
	struct gpio_desc *reset_gpio;
	struct gpio_desc *pwdn_gpio;
	struct regulator_bulk_data supplies[TEMPLATE_SENSOR_NUM_SUPPLIES];

	struct v4l2_ctrl_handler ctrl_handler;
	struct v4l2_ctrl *pixel_rate;
	struct v4l2_ctrl *link_freq;
	struct v4l2_ctrl *exposure;
	struct v4l2_ctrl *anal_gain;
	struct v4l2_ctrl *digi_gain;
	struct v4l2_ctrl *hblank;
	struct v4l2_ctrl *vblank;
	struct v4l2_ctrl *hflip;
	struct v4l2_ctrl *vflip;
	struct v4l2_ctrl *test_pattern;

	const struct template_sensor_mode *cur_mode;
	bool streaming;

	struct mutex mutex;
};

static inline struct template_sensor_priv *
to_template_sensor(struct v4l2_subdev *sd)
{
	return container_of(sd, struct template_sensor_priv, subdev);
}

/* ============================================================
 * regmap 配置
 * ============================================================ */

static const struct regmap_config template_sensor_regmap_config = {
	.reg_bits = 16,
	.val_bits = 8,
	.max_register = 0xFFFF,
	.reg_format_endian = REGMAP_ENDIAN_BIG,
	.val_format_endian = REGMAP_ENDIAN_BIG,
};

/* ============================================================
 * I2C 辅助读写函数
 * ============================================================ */

static int template_sensor_read_reg(struct template_sensor_priv *priv,
				    u16 reg, u8 *val)
{
	unsigned int regval;
	int ret;

	ret = regmap_read(priv->regmap, reg, &regval);
	if (ret) {
		dev_err(&priv->client->dev,
			"failed to read reg 0x%04x: %d\n", reg, ret);
		return ret;
	}

	*val = regval & 0xFF;
	return 0;
}

static int template_sensor_write_reg(struct template_sensor_priv *priv,
				     u16 reg, u8 val)
{
	int ret;

	ret = regmap_write(priv->regmap, reg, val);
	if (ret)
		dev_err(&priv->client->dev,
			"failed to write reg 0x%04x = 0x%02x: %d\n",
			reg, val, ret);

	return ret;
}

static int template_sensor_write_reg16(struct template_sensor_priv *priv,
				       u16 reg, u16 val)
{
	int ret;

	ret = template_sensor_write_reg(priv, reg, (val >> 8) & 0xFF);
	ret |= template_sensor_write_reg(priv, reg + 1, val & 0xFF);

	return ret;
}

static int template_sensor_write_reg_list(struct template_sensor_priv *priv,
					  const struct reg_sequence *regs,
					  u32 num_regs)
{
	return regmap_multi_reg_write(priv->regmap, regs, num_regs);
}

/* ============================================================
 * 电源控制 — 根据 Datasheet 时序调整
 * ============================================================ */

static int template_sensor_power_on(struct template_sensor_priv *priv)
{
	struct device *dev = &priv->client->dev;
	int ret;

	ret = regulator_bulk_enable(TEMPLATE_SENSOR_NUM_SUPPLIES,
				    priv->supplies);
	if (ret) {
		dev_err(dev, "failed to enable regulators: %d\n", ret);
		return ret;
	}
	usleep_range(1000, 1500);

	ret = clk_prepare_enable(priv->mclk);
	if (ret) {
		dev_err(dev, "failed to enable mclk: %d\n", ret);
		goto err_reg;
	}
	usleep_range(1000, 1500);

	if (priv->pwdn_gpio)
		gpiod_set_value_cansleep(priv->pwdn_gpio, 0);

	if (priv->reset_gpio) {
		gpiod_set_value_cansleep(priv->reset_gpio, 0);
		usleep_range(5000, 6000);
	}

	return 0;

err_reg:
	regulator_bulk_disable(TEMPLATE_SENSOR_NUM_SUPPLIES, priv->supplies);
	return ret;
}

static void template_sensor_power_off(struct template_sensor_priv *priv)
{
	if (priv->reset_gpio)
		gpiod_set_value_cansleep(priv->reset_gpio, 1);

	if (priv->pwdn_gpio)
		gpiod_set_value_cansleep(priv->pwdn_gpio, 1);

	clk_disable_unprepare(priv->mclk);
	regulator_bulk_disable(TEMPLATE_SENSOR_NUM_SUPPLIES, priv->supplies);
}

/* ============================================================
 * Chip ID 检测
 * ============================================================ */

static int template_sensor_check_chip_id(struct template_sensor_priv *priv)
{
	struct device *dev = &priv->client->dev;
	u8 id_h, id_l;
	u16 chip_id;
	int ret;

	ret = template_sensor_read_reg(priv,
				       TEMPLATE_SENSOR_CHIP_ID_H_REG, &id_h);
	if (ret)
		return ret;

	ret = template_sensor_read_reg(priv,
				       TEMPLATE_SENSOR_CHIP_ID_L_REG, &id_l);
	if (ret)
		return ret;

	chip_id = ((u16)id_h << 8) | id_l;

	if (chip_id != TEMPLATE_SENSOR_CHIP_ID) {
		dev_err(dev, "chip id mismatch: expected 0x%04x, got 0x%04x\n",
			TEMPLATE_SENSOR_CHIP_ID, chip_id);
		return -ENODEV;
	}

	dev_info(dev, "chip id: 0x%04x\n", chip_id);
	return 0;
}

/* ============================================================
 * Sensor 控制功能
 * ============================================================ */

static int template_sensor_set_exposure(struct template_sensor_priv *priv,
					u32 exposure)
{
	return template_sensor_write_reg16(priv,
					   TEMPLATE_SENSOR_REG_EXPOSURE_H,
					   exposure);
}

static int template_sensor_set_gain(struct template_sensor_priv *priv,
				    u32 gain)
{
	return template_sensor_write_reg16(priv,
					   TEMPLATE_SENSOR_REG_AGAIN_H, gain);
}

static int template_sensor_set_digital_gain(struct template_sensor_priv *priv,
					    u32 dgain)
{
	return template_sensor_write_reg16(priv,
					   TEMPLATE_SENSOR_REG_DGAIN_H, dgain);
}

static int template_sensor_set_vts(struct template_sensor_priv *priv, u32 vts)
{
	return template_sensor_write_reg16(priv,
					   TEMPLATE_SENSOR_REG_VTS_H, vts);
}

static int template_sensor_set_test_pattern(struct template_sensor_priv *priv,
					    int pattern)
{
	return template_sensor_write_reg(priv,
					TEMPLATE_SENSOR_REG_TEST_PATTERN,
					pattern ? (0x80 | (pattern - 1)) : 0);
}

static int template_sensor_set_flip(struct template_sensor_priv *priv)
{
	u8 val = 0;

	if (priv->hflip->val)
		val |= TEMPLATE_SENSOR_HFLIP_BIT;
	if (priv->vflip->val)
		val |= TEMPLATE_SENSOR_VFLIP_BIT;

	return template_sensor_write_reg(priv,
					 TEMPLATE_SENSOR_REG_ORIENTATION, val);
}

/* ============================================================
 * V4L2 Control Ops
 * ============================================================ */

static int template_sensor_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct template_sensor_priv *priv =
		container_of(ctrl->handler,
			     struct template_sensor_priv, ctrl_handler);
	int ret = 0;

	if (!pm_runtime_get_if_in_use(&priv->client->dev))
		return 0;

	/* Group Hold on */
	template_sensor_write_reg(priv, TEMPLATE_SENSOR_REG_GROUP_HOLD, 0x01);

	switch (ctrl->id) {
	case V4L2_CID_EXPOSURE:
		ret = template_sensor_set_exposure(priv, ctrl->val);
		break;
	case V4L2_CID_ANALOGUE_GAIN:
		ret = template_sensor_set_gain(priv, ctrl->val);
		break;
	case V4L2_CID_DIGITAL_GAIN:
		ret = template_sensor_set_digital_gain(priv, ctrl->val);
		break;
	case V4L2_CID_VBLANK:
		ret = template_sensor_set_vts(priv,
			priv->cur_mode->height + ctrl->val);
		break;
	case V4L2_CID_HFLIP:
	case V4L2_CID_VFLIP:
		ret = template_sensor_set_flip(priv);
		break;
	case V4L2_CID_TEST_PATTERN:
		ret = template_sensor_set_test_pattern(priv, ctrl->val);
		break;
	default:
		ret = -EINVAL;
		break;
	}

	/* Group Hold off */
	template_sensor_write_reg(priv, TEMPLATE_SENSOR_REG_GROUP_HOLD, 0x00);

	pm_runtime_put(&priv->client->dev);
	return ret;
}

static const struct v4l2_ctrl_ops template_sensor_ctrl_ops = {
	.s_ctrl = template_sensor_s_ctrl,
};

/* ============================================================
 * V4L2 Control 初始化
 * ============================================================ */

static int template_sensor_init_controls(struct template_sensor_priv *priv)
{
	struct v4l2_ctrl_handler *handler = &priv->ctrl_handler;
	const struct template_sensor_mode *mode = priv->cur_mode;
	u64 pixel_rate;
	int ret;

	v4l2_ctrl_handler_init(handler, 12);

	/* Read-only: Link Frequency */
	priv->link_freq = v4l2_ctrl_new_int_menu(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_LINK_FREQ,
		ARRAY_SIZE(template_sensor_link_freq_menu) - 1,
		0, template_sensor_link_freq_menu);
	if (priv->link_freq)
		priv->link_freq->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	/* Read-only: Pixel Rate */
	pixel_rate = (u64)mode->hts * mode->vts_def * 30; /* TODO: 计算实际值 */
	priv->pixel_rate = v4l2_ctrl_new_std(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_PIXEL_RATE, pixel_rate, pixel_rate, 1, pixel_rate);
	if (priv->pixel_rate)
		priv->pixel_rate->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	/* Read-only: HBlank */
	priv->hblank = v4l2_ctrl_new_std(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_HBLANK,
		mode->hts - mode->width,
		mode->hts - mode->width,
		1, mode->hts - mode->width);
	if (priv->hblank)
		priv->hblank->flags |= V4L2_CTRL_FLAG_READ_ONLY;

	/* VBlank (可写，用于控制帧率) */
	priv->vblank = v4l2_ctrl_new_std(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_VBLANK,
		mode->vts_min - mode->height,
		0xFFFF - mode->height,
		1,
		mode->vts_def - mode->height);

	/* Exposure */
	priv->exposure = v4l2_ctrl_new_std(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_EXPOSURE,
		TEMPLATE_SENSOR_EXPOSURE_MIN,
		mode->vts_def - TEMPLATE_SENSOR_EXPOSURE_MARGIN,
		1,
		mode->vts_def - TEMPLATE_SENSOR_EXPOSURE_MARGIN);

	/* Analog Gain */
	priv->anal_gain = v4l2_ctrl_new_std(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_ANALOGUE_GAIN,
		TEMPLATE_SENSOR_AGAIN_MIN,
		TEMPLATE_SENSOR_AGAIN_MAX,
		TEMPLATE_SENSOR_AGAIN_STEP,
		TEMPLATE_SENSOR_AGAIN_DEFAULT);

	/* Digital Gain */
	priv->digi_gain = v4l2_ctrl_new_std(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_DIGITAL_GAIN,
		TEMPLATE_SENSOR_DGAIN_MIN,
		TEMPLATE_SENSOR_DGAIN_MAX,
		TEMPLATE_SENSOR_DGAIN_STEP,
		TEMPLATE_SENSOR_DGAIN_DEFAULT);

	/* Horizontal Flip */
	priv->hflip = v4l2_ctrl_new_std(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_HFLIP, 0, 1, 1, 0);

	/* Vertical Flip */
	priv->vflip = v4l2_ctrl_new_std(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_VFLIP, 0, 1, 1, 0);

	/* Test Pattern */
	priv->test_pattern = v4l2_ctrl_new_std_menu_items(
		handler, &template_sensor_ctrl_ops,
		V4L2_CID_TEST_PATTERN,
		ARRAY_SIZE(template_sensor_test_pattern_menu) - 1,
		0, 0, template_sensor_test_pattern_menu);

	if (handler->error) {
		ret = handler->error;
		dev_err(&priv->client->dev,
			"failed to init controls: %d\n", ret);
		v4l2_ctrl_handler_free(handler);
		return ret;
	}

	priv->subdev.ctrl_handler = handler;
	return 0;
}

/* ============================================================
 * V4L2 Subdev Pad Ops
 * ============================================================ */

static int template_sensor_enum_mbus_code(
	struct v4l2_subdev *sd,
	struct v4l2_subdev_state *state,
	struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->index > 0)
		return -EINVAL;

	/* TODO: 根据 Sensor 实际 Bayer 排列修改 */
	code->code = MEDIA_BUS_FMT_SRGGB10_1X10;
	return 0;
}

static int template_sensor_enum_frame_size(
	struct v4l2_subdev *sd,
	struct v4l2_subdev_state *state,
	struct v4l2_subdev_frame_size_enum *fse)
{
	if (fse->index >= ARRAY_SIZE(template_sensor_modes))
		return -EINVAL;

	if (fse->code != MEDIA_BUS_FMT_SRGGB10_1X10)
		return -EINVAL;

	fse->min_width = template_sensor_modes[fse->index].width;
	fse->max_width = template_sensor_modes[fse->index].width;
	fse->min_height = template_sensor_modes[fse->index].height;
	fse->max_height = template_sensor_modes[fse->index].height;

	return 0;
}

static const struct template_sensor_mode *
template_sensor_find_mode(u32 width, u32 height)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(template_sensor_modes); i++) {
		if (template_sensor_modes[i].width == width &&
		    template_sensor_modes[i].height == height)
			return &template_sensor_modes[i];
	}

	return &template_sensor_modes[0];
}

static void template_sensor_update_controls(
	struct template_sensor_priv *priv,
	const struct template_sensor_mode *mode)
{
	u64 pixel_rate = (u64)mode->hts * mode->vts_def * 30;

	__v4l2_ctrl_s_ctrl_int64(priv->pixel_rate, pixel_rate);
	__v4l2_ctrl_s_ctrl(priv->link_freq, mode->link_freq_index);
	__v4l2_ctrl_modify_range(priv->hblank,
				 mode->hts - mode->width,
				 mode->hts - mode->width,
				 1, mode->hts - mode->width);
	__v4l2_ctrl_modify_range(priv->vblank,
				 mode->vts_min - mode->height,
				 0xFFFF - mode->height,
				 1, mode->vts_def - mode->height);
	__v4l2_ctrl_modify_range(priv->exposure,
				 TEMPLATE_SENSOR_EXPOSURE_MIN,
				 mode->vts_def - TEMPLATE_SENSOR_EXPOSURE_MARGIN,
				 1,
				 mode->vts_def - TEMPLATE_SENSOR_EXPOSURE_MARGIN);
}

static int template_sensor_set_fmt(
	struct v4l2_subdev *sd,
	struct v4l2_subdev_state *state,
	struct v4l2_subdev_format *fmt)
{
	struct template_sensor_priv *priv = to_template_sensor(sd);
	const struct template_sensor_mode *mode;
	struct v4l2_mbus_framefmt *framefmt;

	mode = template_sensor_find_mode(fmt->format.width,
					 fmt->format.height);

	fmt->format.width = mode->width;
	fmt->format.height = mode->height;
	fmt->format.code = MEDIA_BUS_FMT_SRGGB10_1X10;
	fmt->format.field = V4L2_FIELD_NONE;
	fmt->format.colorspace = V4L2_COLORSPACE_RAW;
	fmt->format.ycbcr_enc = V4L2_YCBCR_ENC_DEFAULT;
	fmt->format.quantization = V4L2_QUANTIZATION_FULL_RANGE;
	fmt->format.xfer_func = V4L2_XFER_FUNC_NONE;

	if (fmt->which == V4L2_SUBDEV_FORMAT_TRY) {
		framefmt = v4l2_subdev_state_get_format(state, fmt->pad);
		*framefmt = fmt->format;
	} else {
		priv->cur_mode = mode;
		template_sensor_update_controls(priv, mode);
	}

	return 0;
}

static int template_sensor_get_fmt(
	struct v4l2_subdev *sd,
	struct v4l2_subdev_state *state,
	struct v4l2_subdev_format *fmt)
{
	struct template_sensor_priv *priv = to_template_sensor(sd);

	if (fmt->which == V4L2_SUBDEV_FORMAT_TRY) {
		struct v4l2_mbus_framefmt *framefmt;

		framefmt = v4l2_subdev_state_get_format(state, fmt->pad);
		fmt->format = *framefmt;
	} else {
		fmt->format.width = priv->cur_mode->width;
		fmt->format.height = priv->cur_mode->height;
		fmt->format.code = MEDIA_BUS_FMT_SRGGB10_1X10;
		fmt->format.field = V4L2_FIELD_NONE;
		fmt->format.colorspace = V4L2_COLORSPACE_RAW;
	}

	return 0;
}

/* ============================================================
 * V4L2 Subdev Video Ops
 * ============================================================ */

static int template_sensor_s_stream(struct v4l2_subdev *sd, int enable)
{
	struct template_sensor_priv *priv = to_template_sensor(sd);
	int ret;

	mutex_lock(&priv->mutex);

	if (enable) {
		ret = pm_runtime_resume_and_get(&priv->client->dev);
		if (ret < 0)
			goto unlock;

		/* 写入全局初始化 */
		ret = template_sensor_write_reg_list(priv,
			template_sensor_global_regs,
			ARRAY_SIZE(template_sensor_global_regs));
		if (ret)
			goto err_pm;

		msleep(10); /* Reset 延时 */

		/* 写入当前 mode 的寄存器 */
		ret = template_sensor_write_reg_list(priv,
			priv->cur_mode->reg_list,
			priv->cur_mode->num_regs);
		if (ret)
			goto err_pm;

		/* 应用所有控制项 */
		ret = __v4l2_ctrl_handler_setup(&priv->ctrl_handler);
		if (ret)
			goto err_pm;

		/* Start streaming */
		ret = template_sensor_write_reg(priv,
			TEMPLATE_SENSOR_REG_MODE_SELECT,
			TEMPLATE_SENSOR_MODE_STREAMING);
		if (ret)
			goto err_pm;

		priv->streaming = true;
	} else {
		template_sensor_write_reg(priv,
			TEMPLATE_SENSOR_REG_MODE_SELECT,
			TEMPLATE_SENSOR_MODE_STANDBY);

		priv->streaming = false;
		pm_runtime_put(&priv->client->dev);
	}

	mutex_unlock(&priv->mutex);
	return 0;

err_pm:
	pm_runtime_put(&priv->client->dev);
unlock:
	mutex_unlock(&priv->mutex);
	return ret;
}

/* ============================================================
 * V4L2 Subdev Internal Ops
 * ============================================================ */

static int template_sensor_init_state(struct v4l2_subdev *sd,
				      struct v4l2_subdev_state *state)
{
	struct v4l2_mbus_framefmt *framefmt;

	framefmt = v4l2_subdev_state_get_format(state, 0);
	framefmt->width = template_sensor_modes[0].width;
	framefmt->height = template_sensor_modes[0].height;
	framefmt->code = MEDIA_BUS_FMT_SRGGB10_1X10;
	framefmt->field = V4L2_FIELD_NONE;
	framefmt->colorspace = V4L2_COLORSPACE_RAW;

	return 0;
}

/* ============================================================
 * Ops 注册
 * ============================================================ */

static const struct v4l2_subdev_core_ops template_sensor_core_ops = {
	.log_status = v4l2_ctrl_subdev_log_status,
	.subscribe_event = v4l2_ctrl_subdev_subscribe_event,
	.unsubscribe_event = v4l2_event_subdev_unsubscribe,
};

static const struct v4l2_subdev_video_ops template_sensor_video_ops = {
	.s_stream = template_sensor_s_stream,
};

static const struct v4l2_subdev_pad_ops template_sensor_pad_ops = {
	.enum_mbus_code = template_sensor_enum_mbus_code,
	.enum_frame_size = template_sensor_enum_frame_size,
	.get_fmt = template_sensor_get_fmt,
	.set_fmt = template_sensor_set_fmt,
};

static const struct v4l2_subdev_ops template_sensor_subdev_ops = {
	.core = &template_sensor_core_ops,
	.video = &template_sensor_video_ops,
	.pad = &template_sensor_pad_ops,
};

static const struct v4l2_subdev_internal_ops template_sensor_internal_ops = {
	.init_state = template_sensor_init_state,
};

/* ============================================================
 * Runtime PM
 * ============================================================ */

static int template_sensor_runtime_resume(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct template_sensor_priv *priv = to_template_sensor(sd);

	return template_sensor_power_on(priv);
}

static int template_sensor_runtime_suspend(struct device *dev)
{
	struct i2c_client *client = to_i2c_client(dev);
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct template_sensor_priv *priv = to_template_sensor(sd);

	template_sensor_power_off(priv);
	return 0;
}

/* ============================================================
 * Probe / Remove
 * ============================================================ */

static int template_sensor_get_resources(struct template_sensor_priv *priv)
{
	struct device *dev = &priv->client->dev;
	int i, ret;

	priv->mclk = devm_clk_get(dev, "xclk");
	if (IS_ERR(priv->mclk))
		return dev_err_probe(dev, PTR_ERR(priv->mclk),
				     "failed to get mclk\n");

	ret = clk_set_rate(priv->mclk, TEMPLATE_SENSOR_MCLK_FREQ);
	if (ret)
		return dev_err_probe(dev, ret, "failed to set mclk rate\n");

	for (i = 0; i < TEMPLATE_SENSOR_NUM_SUPPLIES; i++)
		priv->supplies[i].supply = template_sensor_supply_names[i];

	ret = devm_regulator_bulk_get(dev, TEMPLATE_SENSOR_NUM_SUPPLIES,
				      priv->supplies);
	if (ret)
		return dev_err_probe(dev, ret, "failed to get regulators\n");

	priv->reset_gpio = devm_gpiod_get_optional(dev, "reset",
						    GPIOD_OUT_HIGH);
	if (IS_ERR(priv->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(priv->reset_gpio),
				     "failed to get reset gpio\n");

	priv->pwdn_gpio = devm_gpiod_get_optional(dev, "powerdown",
						   GPIOD_OUT_HIGH);
	if (IS_ERR(priv->pwdn_gpio))
		return dev_err_probe(dev, PTR_ERR(priv->pwdn_gpio),
				     "failed to get pwdn gpio\n");

	return 0;
}

static int template_sensor_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct template_sensor_priv *priv;
	int ret;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	priv->client = client;
	mutex_init(&priv->mutex);

	priv->regmap = devm_regmap_init_i2c(client,
					     &template_sensor_regmap_config);
	if (IS_ERR(priv->regmap))
		return dev_err_probe(dev, PTR_ERR(priv->regmap),
				     "failed to init regmap\n");

	ret = template_sensor_get_resources(priv);
	if (ret)
		return ret;

	ret = template_sensor_power_on(priv);
	if (ret)
		return dev_err_probe(dev, ret, "failed to power on\n");

	ret = template_sensor_check_chip_id(priv);
	if (ret)
		goto err_power_off;

	priv->cur_mode = &template_sensor_modes[0];

	ret = template_sensor_init_controls(priv);
	if (ret)
		goto err_power_off;

	v4l2_i2c_subdev_init(&priv->subdev, client,
			     &template_sensor_subdev_ops);
	priv->subdev.internal_ops = &template_sensor_internal_ops;
	priv->subdev.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE |
			      V4L2_SUBDEV_FL_HAS_EVENTS;

	priv->pad.flags = MEDIA_PAD_FL_SOURCE;
	priv->subdev.entity.function = MEDIA_ENT_F_CAM_SENSOR;
	ret = media_entity_pads_init(&priv->subdev.entity, 1, &priv->pad);
	if (ret)
		goto err_ctrl;

	template_sensor_power_off(priv);
	pm_runtime_set_suspended(dev);
	pm_runtime_enable(dev);

	ret = v4l2_async_register_subdev(&priv->subdev);
	if (ret) {
		dev_err(dev, "failed to register subdev: %d\n", ret);
		goto err_entity;
	}

	dev_info(dev, "template_sensor probed successfully\n");
	return 0;

err_entity:
	pm_runtime_disable(dev);
	media_entity_cleanup(&priv->subdev.entity);
err_ctrl:
	v4l2_ctrl_handler_free(&priv->ctrl_handler);
err_power_off:
	template_sensor_power_off(priv);
	return ret;
}

static void template_sensor_remove(struct i2c_client *client)
{
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct template_sensor_priv *priv = to_template_sensor(sd);

	v4l2_async_unregister_subdev(sd);
	media_entity_cleanup(&sd->entity);
	v4l2_ctrl_handler_free(&priv->ctrl_handler);

	pm_runtime_disable(&client->dev);
	if (!pm_runtime_status_suspended(&client->dev))
		template_sensor_power_off(priv);
	pm_runtime_set_suspended(&client->dev);

	mutex_destroy(&priv->mutex);
}

/* ============================================================
 * Module 注册
 * ============================================================ */

static const struct of_device_id template_sensor_of_match[] = {
	{ .compatible = "vendor,template_sensor" },  /* TODO: 修改 compatible */
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, template_sensor_of_match);

static const struct dev_pm_ops template_sensor_pm_ops = {
	SET_RUNTIME_PM_OPS(template_sensor_runtime_suspend,
			   template_sensor_runtime_resume, NULL)
};

static struct i2c_driver template_sensor_driver = {
	.driver = {
		.name = "template_sensor",   /* TODO: 修改驱动名 */
		.pm = &template_sensor_pm_ops,
		.of_match_table = template_sensor_of_match,
	},
	.probe = template_sensor_probe,
	.remove = template_sensor_remove,
};

module_i2c_driver(template_sensor_driver);

MODULE_AUTHOR("Your Name <your.email@example.com>");  /* TODO: 修改 */
MODULE_DESCRIPTION("Template Camera Sensor Driver");    /* TODO: 修改 */
MODULE_LICENSE("GPL");
