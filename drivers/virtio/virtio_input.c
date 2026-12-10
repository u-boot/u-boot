// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2026 Kuan-Wei Chiu <visitorckw@gmail.com>
 *
 * VirtIO Input driver
 */

#define LOG_CATEGORY UCLASS_KEYBOARD

#include <dm.h>
#include <input.h>
#include <keyboard.h>
#include <log.h>
#include <stdio_dev.h>
#include <virtio_types.h>
#include <virtio.h>
#include <virtio_ring.h>
#include <linux/input.h>
#include <linux/kernel.h>
#include <linux/types.h>

#define EV_KEY			0x01
#define VIRTIO_INPUT_QUEUE_DEPTH 16

struct virtio_input_event {
	__le16 type;
	__le16 code;
	__le32 value;
};

struct virtio_input_priv {
	struct virtqueue *eventq;
	struct virtio_input_event events[VIRTIO_INPUT_QUEUE_DEPTH];
	bool rx_queued;
};

static void virtio_input_queue_events(struct virtio_input_priv *priv)
{
	unsigned int num = min_t(unsigned int, VIRTIO_INPUT_QUEUE_DEPTH,
				 priv->eventq->vring.num);
	unsigned int i, queued = 0;

	for (i = 0; i < num; i++) {
		struct virtio_sg sg = {
			.addr = &priv->events[i],
			.length = sizeof(priv->events[i]),
		};
		struct virtio_sg *sgs[1] = { &sg };

		if (virtqueue_add(priv->eventq, sgs, 0, 1))
			break;
		queued++;
	}

	if (queued) {
		virtqueue_kick(priv->eventq);
		priv->rx_queued = true;
	}
}

static int virtio_input_read_keys(struct input_config *input)
{
	struct virtio_input_priv *priv = dev_get_priv(input->dev);
	struct virtio_input_event *ev;
	unsigned int len;
	int count = 0;
	bool kick = false;

	if (!priv->rx_queued)
		virtio_input_queue_events(priv);

	while ((ev = virtqueue_get_buf(priv->eventq, &len))) {
		struct virtio_sg sg = {
			.addr = ev,
			.length = sizeof(*ev),
		};
		struct virtio_sg *sgs[1] = { &sg };

		if (len >= sizeof(*ev) && le16_to_cpu(ev->type) == EV_KEY) {
			u16 code = le16_to_cpu(ev->code);
			u32 value = le32_to_cpu(ev->value);

			input_add_keycode(input, code, value == 0);
			count++;
		}

		if (!virtqueue_add(priv->eventq, sgs, 0, 1))
			kick = true;
	}

	if (kick)
		virtqueue_kick(priv->eventq);

	return count ? 1 : 0;
}

static int virtio_input_bind(struct udevice *dev)
{
	struct virtio_dev_priv *uc_priv = dev_get_uclass_priv(dev->parent);

	virtio_driver_features_init(uc_priv, NULL, 0, NULL, 0);

	return 0;
}

static int virtio_input_probe(struct udevice *dev)
{
	struct virtio_input_priv *priv = dev_get_priv(dev);
	struct keyboard_priv *uc_priv = dev_get_uclass_priv(dev);
	struct stdio_dev *sdev = &uc_priv->sdev;
	struct input_config *input = &uc_priv->input;
	int ret;

	ret = virtio_find_vqs(dev, 1, &priv->eventq);
	if (ret)
		return ret;

	input_add_tables(input, false);
	input->dev = dev;
	input->read_keys = virtio_input_read_keys;

	ret = input_stdio_register(sdev);
	if (ret) {
		debug("%s: input_stdio_register() failed\n", __func__);
		virtio_reset(dev);
		return ret;
	}

	return 0;
}

static const struct keyboard_ops virtio_input_ops = {
};

U_BOOT_DRIVER(virtio_input) = {
	.name	= VIRTIO_INPUT_DRV_NAME,
	.id	= UCLASS_KEYBOARD,
	.bind	= virtio_input_bind,
	.probe	= virtio_input_probe,
	.remove	= virtio_reset,
	.ops	= &virtio_input_ops,
	.priv_auto = sizeof(struct virtio_input_priv),
	.flags	= DM_FLAG_ACTIVE_DMA,
};
