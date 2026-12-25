// SPDX-License-Identifier: GPL-2.0-only
/*
 * OmniVision OV5650 5MP 2-lane MIPI CSI-2 camera sensor driver
 * Target kernel: Linux 7.4 (drivers/media/i2c/ov5650.c)
 * Verified on Vuzix M100 Rev A (TI OMAP4460 ISS CSI2A, I2C-2 @ 0x36).
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-subdev.h>

#define OV5650_REG_CHIP_ID_H		0x300a
#define OV5650_REG_CHIP_ID_L		0x300b
#define OV5650_CHIP_ID			0x5651

#define OV5650_REG_SYS_CTRL0		0x3008
#define OV5650_SYS_SW_RESET		0x82
#define OV5650_SYS_STREAM_ON		0x02
#define OV5650_SYS_STREAM_OFF		0x42

#define OV5650_REG_AEC_EXPO_H		0x3500
#define OV5650_REG_AEC_EXPO_M		0x3501
#define OV5650_REG_AEC_EXPO_L		0x3502
#define OV5650_REG_AEC_GAIN_H		0x350a
#define OV5650_REG_AEC_GAIN_L		0x350b
#define OV5650_REG_TEST_PATTERN		0x503d

#define OV5650_WIDTH			1300
#define OV5650_HEIGHT			976
/* Factory Vuzix M100 19.2 MHz MCLK -> 2-lane RAW10 ~102.4 Mpix/s */
#define OV5650_PIXEL_RATE		102400000ULL

struct ov5650_reg {
	u16 addr;
	u8 val;
};

/*
 * Factory Vuzix M100 Rev A OmniVision OV5650 1300x976 (2x2 binned) 2-lane MIPI CSI-2 RAW10
 * Extracted directly from stock ducati-m3.bin (19.2 MHz MCLK).
 */
static const struct ov5650_reg ov5650_1300x976_2lane_regs[] = {
	{ 0x3103, 0x93 },
	{ 0x3706, 0x41 },
	{ 0x3703, 0xb0 },
	{ 0x3613, 0x44 },
	{ 0x3630, 0x22 },
	{ 0x3605, 0x04 },
	{ 0x3606, 0x3f },
	{ 0x3712, 0x13 },
	{ 0x370e, 0x00 },
	{ 0x370b, 0x40 },
	{ 0x3600, 0x54 },
	{ 0x3601, 0x05 },
	{ 0x3713, 0x92 },
	{ 0x3714, 0x17 },
	{ 0x3631, 0x36 },
	{ 0x3612, 0x1a },
	{ 0x3604, 0x40 },
	{ 0x3705, 0xda },
	{ 0x370c, 0xc5 },
	{ 0x3710, 0x28 },
	{ 0x3702, 0x3a },
	{ 0x3704, 0x18 },
	{ 0x3603, 0xa7 },
	{ 0x3615, 0x50 },
	{ 0x3632, 0x5f },
	{ 0x3711, 0x24 },
	{ 0x3620, 0x56 },
	{ 0x3621, 0xaf },
	{ 0x370a, 0x80 },
	{ 0x370d, 0x42 },
	{ 0x3a1a, 0x06 },
	{ 0x3500, 0x00 },
	{ 0x3501, 0x59 },
	{ 0x3502, 0xe0 },
	{ 0x3503, 0x03 },
	{ 0x350a, 0x00 },
	{ 0x350b, 0x10 },
	{ 0x3a13, 0x54 },
	{ 0x3800, 0x03 },
	{ 0x3801, 0x3c },
	{ 0x3802, 0x00 },
	{ 0x3803, 0x08 },
	{ 0x3804, 0x05 },
	{ 0x3805, 0x14 },
	{ 0x3806, 0x03 },
	{ 0x3807, 0xd0 },
	{ 0x3808, 0x05 }, /* x_output_size = 1300 */
	{ 0x3809, 0x14 },
	{ 0x380a, 0x03 }, /* y_output_size = 976 */
	{ 0x380b, 0xd0 },
	{ 0x380c, 0x08 },
	{ 0x380d, 0xac },
	{ 0x380e, 0x05 },
	{ 0x380f, 0xa4 },
	{ 0x3830, 0x50 },
	{ 0x3810, 0x00 },
	{ 0x3836, 0x00 },
	{ 0x381a, 0x00 },
	{ 0x3818, 0xc1 },
	{ 0x401c, 0x48 },
	{ 0x4000, 0x01 },
	{ 0x401d, 0x28 },
	{ 0x5000, 0x00 },
	{ 0x5001, 0x00 },
	{ 0x503d, 0x00 },
	{ 0x5046, 0x00 },
	{ 0x3010, 0x00 },
	{ 0x3011, 0x14 },
	{ 0x3012, 0x02 },
	{ 0x3007, 0x3b },
	{ 0x4801, 0x0f },
	{ 0x3003, 0x03 },
	{ 0x300e, 0x0c }, /* 2-lane MIPI CSI-2 */
	{ 0x4803, 0x50 },
	{ 0x4800, 0x64 },
	{ 0x300f, 0x8b }, /* RAW10 */
	{ 0x3815, 0x82 },
	{ 0x3003, 0x01 },
};

struct ov5650 {
	struct v4l2_subdev sd;
	struct media_pad pad;
	struct v4l2_ctrl_handler ctrl_handler;
	struct i2c_client *client;
	struct clk *xclk;
	struct gpio_desc *reset_gpio;
	struct gpio_desc *pwdn_gpio;
	struct v4l2_mbus_framefmt fmt;
	bool streaming;
};

static inline struct ov5650 *to_ov5650(struct v4l2_subdev *sd)
{
	return container_of(sd, struct ov5650, sd);
}

static int ov5650_write_reg(struct i2c_client *client, u16 reg, u8 val)
{
	u8 buf[3] = { reg >> 8, reg & 0xff, val };
	struct i2c_msg msg = {
		.addr = client->addr,
		.flags = 0,
		.len = 3,
		.buf = buf,
	};
	int ret = i2c_transfer(client->adapter, &msg, 1);

	return (ret == 1) ? 0 : (ret < 0 ? ret : -EIO);
}

static int ov5650_read_reg(struct i2c_client *client, u16 reg, u8 *val)
{
	u8 reg_buf[2] = { reg >> 8, reg & 0xff };
	struct i2c_msg msgs[2] = {
		{ .addr = client->addr, .flags = 0, .len = 2, .buf = reg_buf },
		{ .addr = client->addr, .flags = I2C_M_RD, .len = 1, .buf = val },
	};
	int ret = i2c_transfer(client->adapter, msgs, 2);

	return (ret == 2) ? 0 : (ret < 0 ? ret : -EIO);
}

static int ov5650_write_table(struct i2c_client *client,
			      const struct ov5650_reg *regs, size_t count)
{
	size_t i;
	int ret;

	for (i = 0; i < count; i++) {
		ret = ov5650_write_reg(client, regs[i].addr, regs[i].val);
		if (ret)
			return ret;
	}
	return 0;
}

static int ov5650_power_on(struct ov5650 *sensor)
{
	int ret;

	if (sensor->xclk) {
		clk_set_rate(sensor->xclk, 19200000);
		ret = clk_prepare_enable(sensor->xclk);
		if (ret)
			return ret;
	}
	/* M100 Rev A: gpio-34 (pwdn, active-high) = 0 to run; gpio-83 (reset, active-high) = 1 to run */
	if (sensor->pwdn_gpio)
		gpiod_set_value_cansleep(sensor->pwdn_gpio, 0);
	if (sensor->reset_gpio) {
		gpiod_set_value_cansleep(sensor->reset_gpio, 0);
		msleep(10);
		gpiod_set_value_cansleep(sensor->reset_gpio, 1);
		msleep(20);
	}
	return 0;
}

static int ov5650_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct ov5650 *sensor = container_of(ctrl->handler, struct ov5650, ctrl_handler);

	switch (ctrl->id) {
	case V4L2_CID_EXPOSURE:
		ov5650_write_reg(sensor->client, OV5650_REG_AEC_EXPO_H, (ctrl->val >> 12) & 0x0f);
		ov5650_write_reg(sensor->client, OV5650_REG_AEC_EXPO_M, (ctrl->val >> 4) & 0xff);
		return ov5650_write_reg(sensor->client, OV5650_REG_AEC_EXPO_L, (ctrl->val << 4) & 0xf0);
	case V4L2_CID_ANALOGUE_GAIN:
		ov5650_write_reg(sensor->client, OV5650_REG_AEC_GAIN_H, (ctrl->val >> 8) & 0x03);
		return ov5650_write_reg(sensor->client, OV5650_REG_AEC_GAIN_L, ctrl->val & 0xff);
	case V4L2_CID_TEST_PATTERN:
		return ov5650_write_reg(sensor->client, OV5650_REG_TEST_PATTERN,
					ctrl->val ? 0x80 : 0x00);
	default:
		return 0;
	}
}

static const struct v4l2_ctrl_ops ov5650_ctrl_ops = {
	.s_ctrl = ov5650_s_ctrl,
};

static int ov5650_s_stream(struct v4l2_subdev *sd, int enable)
{
	struct ov5650 *sensor = to_ov5650(sd);
	int ret;

	if (enable) {
		ret = ov5650_write_reg(sensor->client, OV5650_REG_SYS_CTRL0, OV5650_SYS_SW_RESET);
		if (ret)
			return ret;
		msleep(10);
		ret = ov5650_write_table(sensor->client,
					  ov5650_1300x976_2lane_regs,
					  ARRAY_SIZE(ov5650_1300x976_2lane_regs));
		if (ret)
			return ret;
		v4l2_ctrl_handler_setup(&sensor->ctrl_handler);
		ret = ov5650_write_reg(sensor->client, OV5650_REG_SYS_CTRL0, OV5650_SYS_STREAM_ON);
		if (!ret)
			sensor->streaming = true;
		return ret;
	}

	sensor->streaming = false;
	return ov5650_write_reg(sensor->client, OV5650_REG_SYS_CTRL0, OV5650_SYS_STREAM_OFF);
}

static int ov5650_enum_mbus_code(struct v4l2_subdev *sd,
				 struct v4l2_subdev_state *sd_state,
				 struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->index > 0)
		return -EINVAL;
	code->code = MEDIA_BUS_FMT_SBGGR10_1X10;
	return 0;
}

static int ov5650_enum_frame_size(struct v4l2_subdev *sd,
				  struct v4l2_subdev_state *sd_state,
				  struct v4l2_subdev_frame_size_enum *fse)
{
	if (fse->index > 0)
		return -EINVAL;
	fse->min_width = OV5650_WIDTH;
	fse->max_width = OV5650_WIDTH;
	fse->min_height = OV5650_HEIGHT;
	fse->max_height = OV5650_HEIGHT;
	return 0;
}

static int ov5650_get_fmt(struct v4l2_subdev *sd,
			  struct v4l2_subdev_state *sd_state,
			  struct v4l2_subdev_format *format)
{
	struct ov5650 *sensor = to_ov5650(sd);

	format->format = sensor->fmt;
	return 0;
}

static int ov5650_set_fmt(struct v4l2_subdev *sd,
			  const struct v4l2_subdev_client_info *ci,
			  struct v4l2_subdev_state *sd_state,
			  struct v4l2_subdev_format *format)
{
	struct ov5650 *sensor = to_ov5650(sd);

	format->format = sensor->fmt;
	return 0;
}

static const struct v4l2_subdev_video_ops ov5650_video_ops = {
	.s_stream = ov5650_s_stream,
};

static const struct v4l2_subdev_pad_ops ov5650_pad_ops = {
	.enum_mbus_code = ov5650_enum_mbus_code,
	.enum_frame_size = ov5650_enum_frame_size,
	.get_fmt = ov5650_get_fmt,
	.set_fmt = ov5650_set_fmt,
};

static const struct v4l2_subdev_ops ov5650_subdev_ops = {
	.video = &ov5650_video_ops,
	.pad = &ov5650_pad_ops,
};

static const char * const ov5650_test_pattern_menu[] = {
	"Disabled",
	"Color Bars",
};

static int ov5650_probe(struct i2c_client *client)
{
	struct device *dev = &client->dev;
	struct ov5650 *sensor;
	u8 id_h = 0, id_l = 0;
	u16 id;
	int ret;

	sensor = devm_kzalloc(dev, sizeof(*sensor), GFP_KERNEL);
	if (!sensor)
		return -ENOMEM;

	sensor->client = client;
	sensor->xclk = devm_clk_get_optional(dev, "xclk");
	if (IS_ERR(sensor->xclk))
		return PTR_ERR(sensor->xclk);

	sensor->reset_gpio = devm_gpiod_get_optional(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(sensor->reset_gpio))
		return PTR_ERR(sensor->reset_gpio);

	sensor->pwdn_gpio = devm_gpiod_get_optional(dev, "pwdn", GPIOD_OUT_LOW);
	if (IS_ERR(sensor->pwdn_gpio))
		return PTR_ERR(sensor->pwdn_gpio);

	ret = ov5650_power_on(sensor);
	if (ret)
		return ret;

	ret = ov5650_read_reg(client, OV5650_REG_CHIP_ID_H, &id_h);
	if (!ret)
		ret = ov5650_read_reg(client, OV5650_REG_CHIP_ID_L, &id_l);
	if (ret) {
		dev_err(dev, "Failed to read OV5650 chip ID: %d\n", ret);
		return ret;
	}

	id = (id_h << 8) | id_l;
	if (id != OV5650_CHIP_ID) {
		dev_err(dev, "Unexpected OV5650 ID: 0x%04x\n", id);
		return -ENODEV;
	}

	sensor->fmt.width = OV5650_WIDTH;
	sensor->fmt.height = OV5650_HEIGHT;
	sensor->fmt.code = MEDIA_BUS_FMT_SBGGR10_1X10;
	sensor->fmt.field = V4L2_FIELD_NONE;
	sensor->fmt.colorspace = V4L2_COLORSPACE_RAW;

	v4l2_i2c_subdev_init(&sensor->sd, client, &ov5650_subdev_ops);

	v4l2_ctrl_handler_init(&sensor->ctrl_handler, 4);
	v4l2_ctrl_new_std(&sensor->ctrl_handler, &ov5650_ctrl_ops,
			  V4L2_CID_PIXEL_RATE, OV5650_PIXEL_RATE,
			  OV5650_PIXEL_RATE, 1, OV5650_PIXEL_RATE);
	v4l2_ctrl_new_std(&sensor->ctrl_handler, &ov5650_ctrl_ops,
			  V4L2_CID_EXPOSURE, 4, 1400, 1, 900);
	v4l2_ctrl_new_std(&sensor->ctrl_handler, &ov5650_ctrl_ops,
			  V4L2_CID_ANALOGUE_GAIN, 16, 255, 1, 32);
	v4l2_ctrl_new_std_menu_items(&sensor->ctrl_handler, &ov5650_ctrl_ops,
				     V4L2_CID_TEST_PATTERN,
				     ARRAY_SIZE(ov5650_test_pattern_menu) - 1,
				     0, 0, ov5650_test_pattern_menu);
	sensor->sd.ctrl_handler = &sensor->ctrl_handler;
	if (sensor->ctrl_handler.error) {
		ret = sensor->ctrl_handler.error;
		v4l2_ctrl_handler_free(&sensor->ctrl_handler);
		return ret;
	}

	sensor->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	sensor->sd.entity.function = MEDIA_ENT_F_CAM_SENSOR;
	sensor->pad.flags = MEDIA_PAD_FL_SOURCE;
	ret = media_entity_pads_init(&sensor->sd.entity, 1, &sensor->pad);
	if (ret) {
		v4l2_ctrl_handler_free(&sensor->ctrl_handler);
		return ret;
	}

	dev_info(dev, "OmniVision OV5650 camera sensor probed (ID=0x%04x, 1300x976 2-lane RAW10)\n", id);
	return 0;
}

static void ov5650_remove(struct i2c_client *client)
{
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct ov5650 *sensor = to_ov5650(sd);

	media_entity_cleanup(&sensor->sd.entity);
	v4l2_ctrl_handler_free(&sensor->ctrl_handler);
}

static const struct of_device_id ov5650_of_match[] = {
	{ .compatible = "ovti,ov5650" },
	{ }
};
MODULE_DEVICE_TABLE(of, ov5650_of_match);

static const struct i2c_device_id ov5650_id[] = {
	{ "ov5650" },
	{ }
};
MODULE_DEVICE_TABLE(i2c, ov5650_id);

static struct i2c_driver ov5650_driver = {
	.driver = {
		.name = "ov5650",
		.of_match_table = ov5650_of_match,
	},
	.probe = ov5650_probe,
	.remove = ov5650_remove,
	.id_table = ov5650_id,
};
module_i2c_driver(ov5650_driver);

MODULE_AUTHOR("Vuzix M100 Mainline Bringup");
MODULE_DESCRIPTION("OmniVision OV5650 2-lane MIPI CSI-2 camera sensor driver");
MODULE_LICENSE("GPL");
