// SPDX-License-Identifier: GPL-2.0-only
/*
 * Vuzix M100 Kopin WQVGA (432x244) DPI + I2C (d2l @ 0x37) DRM Panel Driver
 * Target kernel: Linux 7.4 (drivers/gpu/drm/panel/panel-vuzix-m100.c)
 *
 * Register initialization sequence extracted from stock M100 Linux 3.0.31
 * kernel (drivers/video/omap2/displays/panel-dpi-m100.c).
 */

#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_connector.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

struct m100_panel_reg {
	u8 reg;
	u8 val;
};

struct m100_panel {
	struct drm_panel panel;
	struct i2c_client *i2c;
	struct gpio_desc *reset_gpio;
};

static const struct drm_display_mode m100_default_mode = {
	.clock = 8982,
	.hdisplay = 432,
	.hsync_start = 432 + 10,
	.hsync_end = 432 + 10 + 44,
	.htotal = 432 + 10 + 44 + 90,
	.vdisplay = 244,
	.vsync_start = 244 + 1,
	.vsync_end = 244 + 1 + 9,
	.vtotal = 244 + 1 + 9 + 7,
	.width_mm = 10,
	.height_mm = 6,
};

/* 66 main init writes from m100_panel_enable() */
static const struct m100_panel_reg m100_init_seq[] = {
	{ 0x00, 0xfc }, { 0x01, 0x00 }, { 0x03, 0x00 }, { 0x04, 0x00 },
	{ 0x05, 0x0e }, { 0x06, 0x35 }, { 0x07, 0x02 }, { 0x08, 0x02 },
	{ 0x09, 0x40 }, { 0x10, 0x0c }, { 0x20, 0x10 }, { 0x34, 0x00 },
	{ 0x13, 0x00 }, { 0x1d, 0xff }, { 0x1f, 0x0f }, { 0x36, 0xad },
	{ 0x37, 0x01 }, { 0x38, 0x52 }, { 0x39, 0x00 }, { 0x40, 0x00 },
	{ 0x41, 0x4a }, { 0x42, 0x44 }, { 0x44, 0xb7 }, { 0x45, 0x01 },
	{ 0x46, 0x08 }, { 0x47, 0x00 }, { 0x48, 0xb4 }, { 0x49, 0x01 },
	{ 0x4c, 0x00 },
	/* Gamma LUT (high-to-low) */
	{ 0x50, 0xff }, { 0x51, 0xef }, { 0x52, 0xdf }, { 0x53, 0xcf },
	{ 0x54, 0xbf }, { 0x55, 0xaf }, { 0x56, 0x9f }, { 0x57, 0x8f },
	{ 0x58, 0x7f }, { 0x59, 0x6f }, { 0x5a, 0x5f }, { 0x5b, 0x4f },
	{ 0x5c, 0x3f }, { 0x5d, 0x2f }, { 0x5e, 0x1f }, { 0x5f, 0x0f },
	{ 0x60, 0x00 }, { 0x61, 0x00 }, { 0x62, 0x00 },
	/* Gamma LUT (low-to-high) */
	{ 0x63, 0x0f }, { 0x64, 0x1f }, { 0x65, 0x2f }, { 0x66, 0x3f },
	{ 0x67, 0x4f }, { 0x68, 0x5f }, { 0x69, 0x6f }, { 0x6a, 0x7f },
	{ 0x6b, 0x8f }, { 0x6c, 0x9f }, { 0x6d, 0xaf }, { 0x6e, 0xbf },
	{ 0x6f, 0xcf }, { 0x70, 0xdf }, { 0x71, 0xef }, { 0x72, 0xff },
	{ 0x80, 0x00 }, { 0x08, 0x01 },
};

static inline struct m100_panel *to_m100_panel(struct drm_panel *panel)
{
	return container_of(panel, struct m100_panel, panel);
}

static int m100_panel_write(struct m100_panel *ctx, u8 reg, u8 val)
{
	return i2c_smbus_write_byte_data(ctx->i2c, reg, val);
}

static int m100_panel_enable(struct drm_panel *panel)
{
	struct m100_panel *ctx = to_m100_panel(panel);
	size_t i;
	int ret;

	msleep(5);
	if (ctx->reset_gpio) {
		gpiod_set_value_cansleep(ctx->reset_gpio, 1);
		msleep(5);
	}

	for (i = 0; i < ARRAY_SIZE(m100_init_seq); i++) {
		ret = m100_panel_write(ctx, m100_init_seq[i].reg,
				       m100_init_seq[i].val);
		if (ret < 0) {
			dev_err(&ctx->i2c->dev, "i2c write failed at idx %zu (reg 0x%02x): %d\n",
				i, m100_init_seq[i].reg, ret);
			return ret;
		}
	}

	msleep(20);
	ret = m100_panel_write(ctx, 0x07, 0x05);
	if (ret < 0)
		return ret;

	msleep(5);
	ret = m100_panel_write(ctx, 0x07, 0x02);
	if (ret < 0)
		return ret;

	/* Enable backlight & output (verified live from stock platform_enable) */
	m100_panel_write(ctx, 0x12, 0x00);
	m100_panel_write(ctx, 0x13, 0x00);
	m100_panel_write(ctx, 0x1f, 0x0f);
	m100_panel_write(ctx, 0x1d, 0xff);
	dev_info(&ctx->i2c->dev, "Vuzix M100 panel enabled (68 regs + backlight ON)\n");
	return 0;
}

static int m100_panel_disable(struct drm_panel *panel)
{
	struct m100_panel *ctx = to_m100_panel(panel);

	m100_panel_write(ctx, 0x1d, 0x00);
	m100_panel_write(ctx, 0x13, 0x32);
	m100_panel_write(ctx, 0x12, 0x03);
	return 0;
}

static int m100_panel_get_modes(struct drm_panel *panel,
				struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &m100_default_mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);
	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	drm_mode_probed_add(connector, mode);

	connector->display_info.width_mm = mode->width_mm;
	connector->display_info.height_mm = mode->height_mm;
	return 1;
}

static const struct drm_panel_funcs m100_panel_funcs = {
	.enable = m100_panel_enable,
	.disable = m100_panel_disable,
	.get_modes = m100_panel_get_modes,
};

static int m100_panel_probe(struct i2c_client *i2c)
{
	struct m100_panel *ctx;

	ctx = devm_drm_panel_alloc(&i2c->dev, struct m100_panel, panel,
				   &m100_panel_funcs, DRM_MODE_CONNECTOR_DPI);
	if (IS_ERR(ctx))
		return PTR_ERR(ctx);

	ctx->i2c = i2c;
	ctx->reset_gpio = devm_gpiod_get_optional(&i2c->dev, "reset",
						  GPIOD_OUT_LOW);
	if (IS_ERR(ctx->reset_gpio))
		return PTR_ERR(ctx->reset_gpio);

	i2c_set_clientdata(i2c, ctx);
	drm_panel_add(&ctx->panel);

	dev_info(&i2c->dev, "Vuzix M100 Kopin WQVGA panel registered\n");
	return 0;
}

static void m100_panel_remove(struct i2c_client *i2c)
{
	struct m100_panel *ctx = i2c_get_clientdata(i2c);

	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id m100_panel_of_match[] = {
	{ .compatible = "vuzix,m100-panel" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, m100_panel_of_match);

static struct i2c_driver m100_panel_driver = {
	.driver = {
		.name = "panel-vuzix-m100",
		.of_match_table = m100_panel_of_match,
	},
	.probe = m100_panel_probe,
	.remove = m100_panel_remove,
};
module_i2c_driver(m100_panel_driver);

MODULE_AUTHOR("Vuzix M100 Mainline Bringup");
MODULE_DESCRIPTION("Vuzix M100 Kopin WQVGA DPI+I2C Panel Driver");
MODULE_LICENSE("GPL");
