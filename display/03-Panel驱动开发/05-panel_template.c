// SPDX-License-Identifier: GPL-2.0
/*
 * MIPI DSI DRM Panel driver template
 *
 * TODO: Replace MODULE_DESCRIPTION / author / compatible string / panel timings
 *       with values from your LCD datasheet and SoC BSP.
 */

#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of_device.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>
#include <linux/backlight.h>
#include <video/mipi_display.h>

/* -------------------------------------------------------------------------- */
/* TODO: Panel geometry & physical size (mm) — from datasheet                 */
/* -------------------------------------------------------------------------- */
#define PANEL_HACTIVE		800		/* TODO */
#define PANEL_VACTIVE		480		/* TODO */
#define PANEL_HSYNC_START	840		/* TODO: HACTIVE + HFP */
#define PANEL_HSYNC_END		888		/* TODO: + HSYNC width */
#define PANEL_HTOTAL		928		/* TODO: + HBP */
#define PANEL_VSYNC_START	500		/* TODO: VACTIVE + VFP */
#define PANEL_VSYNC_END		512		/* TODO: + VSYNC width */
#define PANEL_VTOTAL		525		/* TODO: + VBP */
#define PANEL_PIXEL_CLOCK_KHZ	30000		/* TODO: dot clock in kHz */
#define PANEL_WIDTH_MM		154		/* TODO */
#define PANEL_HEIGHT_MM		86		/* TODO */

/* -------------------------------------------------------------------------- */
/* Initialization command: type, post-delay, payload                          */
/* -------------------------------------------------------------------------- */

enum panel_cmd_type {
	PANEL_CMD_END = 0,
	/** Sleep for delay_ms (payload ignored) */
	PANEL_CMD_DELAY_MS,
	/** DCS: payload[0]=command, rest=params (uses mipi_dsi_dcs_write) */
	PANEL_CMD_DCS,
	/** Generic: payload as raw MIPI packet payload (uses mipi_dsi_generic_write) */
	PANEL_CMD_GENERIC,
};

struct panel_cmd_desc {
	u8 type;
	u16 delay_ms;
	const u8 *payload;
	size_t payload_len;
};

#define PANEL_CMD_DESC_DELAY(ms)					\
	{								\
		.type = PANEL_CMD_DELAY_MS,				\
		.delay_ms = (ms),					\
		.payload = NULL,					\
		.payload_len = 0,					\
	}

#define PANEL_CMD_DESC_DCS(_delay_ms, ...)				\
	{								\
		.type = PANEL_CMD_DCS,					\
		.delay_ms = (_delay_ms),				\
		.payload = (const u8[]){ __VA_ARGS__ },		\
		.payload_len = sizeof((const u8[]){ __VA_ARGS__ }),	\
	}

#define PANEL_CMD_DESC_GENERIC(_delay_ms, ...)			\
	{								\
		.type = PANEL_CMD_GENERIC,				\
		.delay_ms = (_delay_ms),				\
		.payload = (const u8[]){ __VA_ARGS__ },		\
		.payload_len = sizeof((const u8[]){ __VA_ARGS__ }),	\
	}

#define PANEL_CMD_DESC_END()						\
	{								\
		.type = PANEL_CMD_END,					\
		.delay_ms = 0,						\
		.payload = NULL,					\
		.payload_len = 0,					\
	}

/* -------------------------------------------------------------------------- */
/* Private data                                                               */
/* -------------------------------------------------------------------------- */

struct panel_priv {
	struct mipi_dsi_device *dsi;
	struct drm_panel panel;
	struct regulator *supply;
	struct gpio_desc *reset_gpio;
	struct backlight_device *backlight;

	bool prepared;
	bool enabled;

	const struct drm_display_mode *mode;
};

static inline struct panel_priv *to_panel_priv(struct drm_panel *panel)
{
	return container_of(panel, struct panel_priv, panel);
}

/* -------------------------------------------------------------------------- */
/* Typical MIPI DSI init sequence (placeholder — replace from vendor init code) */
/* -------------------------------------------------------------------------- */

static const struct panel_cmd_desc panel_init_table[] = {
	/* TODO: Replace entire table with vendor/GPIO init script for your panel */
	PANEL_CMD_DESC_DELAY(10),
	PANEL_CMD_DESC_DCS(0, MIPI_DCS_SOFT_RESET),
	PANEL_CMD_DESC_DELAY(120),
	/* Example: Pixel format 24bpp — command varies by panel (0x3A is common) */
	PANEL_CMD_DESC_DCS(0, MIPI_DCS_SET_PIXEL_FORMAT, 0x77),
	/* Example: Generic long write placeholder (address mode, etc.) */
	PANEL_CMD_DESC_GENERIC(0, 0xB2, 0x00, 0x0C, 0x0D, 0x00),
	/* TODO: Gamma / power / vendor registers — not SET_DISPLAY_OFF here */
	PANEL_CMD_DESC_DCS(0, MIPI_DCS_SET_ADDRESS_MODE, 0x00),
	PANEL_CMD_DESC_DELAY(20),
	PANEL_CMD_DESC_END(),
};

static int panel_send_cmd_table(struct mipi_dsi_device *dsi,
				const struct panel_cmd_desc *table)
{
	const struct panel_cmd_desc *cmd;
	int ret;

	for (cmd = table; cmd->type != PANEL_CMD_END; cmd++) {
		if (cmd->type == PANEL_CMD_DELAY_MS) {
			if (cmd->delay_ms)
				msleep(cmd->delay_ms);
			continue;
		}

		if (!cmd->payload || !cmd->payload_len)
			return -EINVAL;

		switch (cmd->type) {
		case PANEL_CMD_DCS:
			ret = mipi_dsi_dcs_write(dsi, cmd->payload[0],
						 cmd->payload_len > 1 ? &cmd->payload[1] : NULL,
						 cmd->payload_len > 1 ? cmd->payload_len - 1 : 0);
			break;
		case PANEL_CMD_GENERIC:
			ret = mipi_dsi_generic_write(dsi, cmd->payload, cmd->payload_len);
			break;
		default:
			return -EINVAL;
		}

		if (ret < 0) {
			dev_err(&dsi->dev, "panel cmd failed type=%u ret=%d\n",
				cmd->type, ret);
			return ret;
		}

		if (cmd->delay_ms)
			msleep(cmd->delay_ms);
	}

	return 0;
}

/* -------------------------------------------------------------------------- */
/* drm_display_mode (static — referenced by get_modes)                        */
/* -------------------------------------------------------------------------- */

static const struct drm_display_mode panel_default_mode = {
	.clock = PANEL_PIXEL_CLOCK_KHZ,
	.hdisplay = PANEL_HACTIVE,
	.hsync_start = PANEL_HSYNC_START,
	.hsync_end = PANEL_HSYNC_END,
	.htotal = PANEL_HTOTAL,
	.vdisplay = PANEL_VACTIVE,
	.vsync_start = PANEL_VSYNC_START,
	.vsync_end = PANEL_VSYNC_END,
	.vtotal = PANEL_VTOTAL,
	.width_mm = PANEL_WIDTH_MM,
	.height_mm = PANEL_HEIGHT_MM,
	.flags = DRM_MODE_FLAG_NHSYNC | DRM_MODE_FLAG_NVSYNC, /* TODO: polarity */
	.type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
	.name = "panel-native", /* TODO: unique mode name if multiple modes */
};

/* -------------------------------------------------------------------------- */
/* drm_panel_funcs                                                            */
/* -------------------------------------------------------------------------- */

static int panel_prepare(struct drm_panel *panel)
{
	struct panel_priv *priv = to_panel_priv(panel);
	struct mipi_dsi_device *dsi = priv->dsi;
	int ret;

	if (priv->prepared)
		return 0;

	/* TODO: Power sequence order / additional regulators (vcc, iovcc, etc.) */
	if (priv->supply) {
		ret = regulator_enable(priv->supply);
		if (ret < 0)
			return ret;
	}
	msleep(20); /* TODO: T_power stable */

	if (priv->reset_gpio) {
		/* TODO: Active level & pulse width per datasheet */
		gpiod_set_value_cansleep(priv->reset_gpio, 1);
		msleep(10);
		gpiod_set_value_cansleep(priv->reset_gpio, 0);
		msleep(10);
		gpiod_set_value_cansleep(priv->reset_gpio, 1);
	}
	msleep(120); /* TODO: reset to ready time */

	ret = panel_send_cmd_table(dsi, panel_init_table);
	if (ret < 0)
		goto err_power;

	ret = mipi_dsi_dcs_exit_sleep_mode(dsi);
	if (ret < 0)
		goto err_power;

	msleep(120); /* TODO: sleep-out delay (typ. 120ms) */

	priv->prepared = true;
	return 0;

err_power:
	if (priv->supply)
		regulator_disable(priv->supply);
	return ret;
}

static int panel_enable(struct drm_panel *panel)
{
	struct panel_priv *priv = to_panel_priv(panel);
	struct mipi_dsi_device *dsi = priv->dsi;
	int ret;

	if (priv->enabled)
		return 0;

	if (!priv->prepared) {
		ret = panel_prepare(panel);
		if (ret < 0)
			return ret;
	}

	ret = mipi_dsi_dcs_set_display_on(dsi);
	if (ret < 0)
		return ret;

	msleep(20); /* TODO: display on delay */

	if (priv->backlight)
		backlight_enable(priv->backlight);

	priv->enabled = true;
	return 0;
}

static int panel_disable(struct drm_panel *panel)
{
	struct panel_priv *priv = to_panel_priv(panel);
	struct mipi_dsi_device *dsi = priv->dsi;

	if (!priv->enabled)
		return 0;

	if (priv->backlight)
		backlight_disable(priv->backlight);

	mipi_dsi_dcs_set_display_off(dsi);
	msleep(20); /* TODO: display off delay */

	priv->enabled = false;
	return 0;
}

static int panel_unprepare(struct drm_panel *panel)
{
	struct panel_priv *priv = to_panel_priv(panel);
	struct mipi_dsi_device *dsi = priv->dsi;

	if (!priv->prepared)
		return 0;

	panel_disable(panel);

	mipi_dsi_dcs_enter_sleep_mode(dsi);
	msleep(120); /* TODO: sleep-in delay */

	if (priv->reset_gpio)
		gpiod_set_value_cansleep(priv->reset_gpio, 0);

	msleep(10); /* TODO */

	if (priv->supply)
		regulator_disable(priv->supply);

	priv->prepared = false;
	return 0;
}

static int panel_get_modes(struct drm_panel *panel,
			   struct drm_connector *connector)
{
	struct panel_priv *priv = to_panel_priv(panel);
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, priv->mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);
	drm_mode_probed_add(connector, mode);

	connector->display_info.width_mm = mode->width_mm;
	connector->display_info.height_mm = mode->height_mm;

	return 1;
}

static const struct drm_panel_funcs panel_funcs = {
	.prepare = panel_prepare,
	.enable = panel_enable,
	.disable = panel_disable,
	.unprepare = panel_unprepare,
	.get_modes = panel_get_modes,
};

/* -------------------------------------------------------------------------- */
/* mipi_dsi_driver probe / remove                                             */
/* -------------------------------------------------------------------------- */

static int panel_probe(struct mipi_dsi_device *dsi)
{
	struct panel_priv *priv;
	struct device *dev = &dsi->dev;
	int ret;

	priv = devm_kzalloc(dev, sizeof(*priv), GFP_KERNEL);
	if (!priv)
		return -ENOMEM;

	priv->dsi = dsi;
	priv->mode = &panel_default_mode;

	/* TODO: regulator names in DT (e.g. power-supply, vddi-supply) */
	priv->supply = devm_regulator_get_optional(dev, "power-supply");
	if (IS_ERR(priv->supply)) {
		ret = PTR_ERR(priv->supply);
		if (ret != -ENODEV)
			return dev_err_probe(dev, ret, "regulator get failed\n");
		priv->supply = NULL;
	}

	/* TODO: reset-gpios in DT; flags GPIOD_OUT_HIGH/LOW per hardware */
	priv->reset_gpio = devm_gpiod_get_optional(dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(priv->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(priv->reset_gpio),
				     "reset GPIO request failed\n");

	/* TODO: backlight node in DT — optional */
	priv->backlight = devm_of_find_backlight(dev);
	if (IS_ERR(priv->backlight)) {
		if (PTR_ERR(priv->backlight) != -ENODEV)
			return PTR_ERR(priv->backlight);
		priv->backlight = NULL;
	}

	mipi_dsi_set_drvdata(dsi, priv);

	/* TODO: DSI mode flags — video vs cmd, burst, non-continuous clock, etc. */
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_MODE_LPM | MIPI_DSI_CLOCK_NON_CONTINUOUS;
	dsi->format = MIPI_DSI_FMT_RGB888; /* TODO: RGB565 / RGB666 packed */
	dsi->lanes = 4; /* TODO */

	drm_panel_init(&priv->panel, dev, &panel_funcs, DRM_MODE_CONNECTOR_DSI);

	ret = drm_panel_add(&priv->panel);
	if (ret < 0)
		return ret;

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		drm_panel_remove(&priv->panel);
		return ret;
	}

	return 0;
}

static void panel_remove(struct mipi_dsi_device *dsi)
{
	struct panel_priv *priv = mipi_dsi_get_drvdata(dsi);
	int ret;

	ret = mipi_dsi_detach(dsi);
	if (ret < 0)
		dev_err(&dsi->dev, "failed to detach DSI host: %d\n", ret);

	drm_panel_remove(&priv->panel);
}

static const struct of_device_id panel_of_match[] = {
	{ .compatible = "vendor,panel-template", /* TODO: match panel DTS */ },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, panel_of_match);

static struct mipi_dsi_driver panel_driver = {
	.driver = {
		.name = "panel_template", /* TODO: driver name */
		.of_match_table = panel_of_match,
	},
	.probe = panel_probe,
	.remove = panel_remove,
};
module_mipi_dsi_driver(panel_driver);

MODULE_AUTHOR("TODO <your@email>");
MODULE_DESCRIPTION("TODO: MIPI DSI panel driver for <panel name>");
MODULE_LICENSE("GPL");
