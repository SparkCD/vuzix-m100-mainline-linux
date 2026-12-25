// SPDX-License-Identifier: GPL-2.0-only
/*
 * ROHM BH6472 10-bit VCM autofocus lens driver
 * Target kernel: Linux 7.4 (drivers/media/i2c/bh6472.c)
 * Verified on Vuzix M100 Rev A (I2C-2 @ 0x0c).
 */

#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-subdev.h>

#define BH6472_MAX_FOCUS_POS	1023
#define BH6472_CTRL_ACTIVE	0xc4 /* PS=1, EN=1, ISRC mode */

struct bh6472_device {
	struct v4l2_subdev sd;
	struct v4l2_ctrl_handler ctrls;
	struct i2c_client *client;
	u16 current_val;
};

static int bh6472_set_pos(struct bh6472_device *dev, u16 pos)
{
	u8 buf[2];
	int ret;

	if (pos > BH6472_MAX_FOCUS_POS)
		pos = BH6472_MAX_FOCUS_POS;

	buf[0] = BH6472_CTRL_ACTIVE | ((pos >> 8) & 0x03);
	buf[1] = pos & 0xff;

	ret = i2c_master_send(dev->client, buf, sizeof(buf));
	if (ret != sizeof(buf))
		return ret < 0 ? ret : -EIO;

	dev->current_val = pos;
	return 0;
}

static int bh6472_s_ctrl(struct v4l2_ctrl *ctrl)
{
	struct bh6472_device *dev =
		container_of(ctrl->handler, struct bh6472_device, ctrls);

	if (ctrl->id == V4L2_CID_FOCUS_ABSOLUTE)
		return bh6472_set_pos(dev, ctrl->val);

	return -EINVAL;
}

static const struct v4l2_ctrl_ops bh6472_ctrl_ops = {
	.s_ctrl = bh6472_s_ctrl,
};

static const struct v4l2_subdev_ops bh6472_ops = {};

static int bh6472_probe(struct i2c_client *client)
{
	struct bh6472_device *dev;
	int ret;

	dev = devm_kzalloc(&client->dev, sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;

	dev->client = client;
	v4l2_i2c_subdev_init(&dev->sd, client, &bh6472_ops);
	dev->sd.flags |= V4L2_SUBDEV_FL_HAS_DEVNODE;
	dev->sd.entity.function = MEDIA_ENT_F_LENS;

	v4l2_ctrl_handler_init(&dev->ctrls, 1);
	v4l2_ctrl_new_std(&dev->ctrls, &bh6472_ctrl_ops,
			  V4L2_CID_FOCUS_ABSOLUTE, 0,
			  BH6472_MAX_FOCUS_POS, 1, 0);
	dev->sd.ctrl_handler = &dev->ctrls;
	if (dev->ctrls.error) {
		ret = dev->ctrls.error;
		v4l2_ctrl_handler_free(&dev->ctrls);
		return ret;
	}

	ret = media_entity_pads_init(&dev->sd.entity, 0, NULL);
	if (ret) {
		v4l2_ctrl_handler_free(&dev->ctrls);
		return ret;
	}

	/* Verify I2C ACK by putting VCM in idle/infinity */
	ret = bh6472_set_pos(dev, 0);
	if (ret) {
		media_entity_cleanup(&dev->sd.entity);
		v4l2_ctrl_handler_free(&dev->ctrls);
		return ret;
	}

	dev_info(&client->dev, "ROHM BH6472 VCM autofocus lens probed (0..%u)\n",
		 BH6472_MAX_FOCUS_POS);
	return 0;
}

static void bh6472_remove(struct i2c_client *client)
{
	struct v4l2_subdev *sd = i2c_get_clientdata(client);
	struct bh6472_device *dev = container_of(sd, struct bh6472_device, sd);
	u8 pd[2] = { 0x00, 0x00 };

	i2c_master_send(client, pd, sizeof(pd));
	media_entity_cleanup(&dev->sd.entity);
	v4l2_ctrl_handler_free(&dev->ctrls);
}

static const struct of_device_id bh6472_of_match[] = {
	{ .compatible = "rohm,bh6472" },
	{ }
};
MODULE_DEVICE_TABLE(of, bh6472_of_match);

static const struct i2c_device_id bh6472_id[] = {
	{ "bh6472" },
	{ }
};
MODULE_DEVICE_TABLE(i2c, bh6472_id);

static struct i2c_driver bh6472_driver = {
	.driver = {
		.name = "bh6472",
		.of_match_table = bh6472_of_match,
	},
	.probe = bh6472_probe,
	.remove = bh6472_remove,
	.id_table = bh6472_id,
};
module_i2c_driver(bh6472_driver);

MODULE_AUTHOR("Vuzix M100 Mainline Bringup");
MODULE_DESCRIPTION("ROHM BH6472 10-bit VCM autofocus lens driver");
MODULE_LICENSE("GPL");
