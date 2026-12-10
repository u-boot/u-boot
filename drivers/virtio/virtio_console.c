// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2026 Kuan-Wei Chiu <visitorckw@gmail.com>
 *
 * VirtIO Console driver
 */

#define LOG_CATEGORY UCLASS_SERIAL

#include <dm.h>
#include <log.h>
#include <serial.h>
#include <time.h>
#include <virtio_types.h>
#include <virtio.h>
#include <virtio_ring.h>
#include <linux/kernel.h>

#define VIRTIO_CONSOLE_BUF_SIZE		128
#define VIRTIO_CONSOLE_TIMEOUT_MS	1000

struct virtio_console_priv {
	struct virtqueue *in_vq;
	struct virtqueue *out_vq;
	char rx_buf[VIRTIO_CONSOLE_BUF_SIZE];
	char tx_buf[VIRTIO_CONSOLE_BUF_SIZE];
	unsigned int rx_pos;
	unsigned int rx_len;
	bool rx_queued;
};

static int virtio_console_pending(struct udevice *dev, bool input)
{
	struct virtio_console_priv *priv = dev_get_priv(dev);
	unsigned int len;

	if (!input)
		return 0;

	if (priv->rx_pos < priv->rx_len)
		return priv->rx_len - priv->rx_pos;

	if (!priv->rx_queued) {
		struct virtio_sg sg = {
			.addr = priv->rx_buf,
			.length = sizeof(priv->rx_buf),
		};
		struct virtio_sg *sgs[1] = { &sg };

		if (virtqueue_add(priv->in_vq, sgs, 0, 1))
			return 0;

		virtqueue_kick(priv->in_vq);
		priv->rx_queued = true;
	}

	if (virtqueue_get_buf(priv->in_vq, &len)) {
		if (len > sizeof(priv->rx_buf))
			len = sizeof(priv->rx_buf);
		priv->rx_len = len;
		priv->rx_pos = 0;
		priv->rx_queued = false;
		return priv->rx_len;
	}

	return 0;
}

static int virtio_console_getc(struct udevice *dev)
{
	struct virtio_console_priv *priv = dev_get_priv(dev);

	if (virtio_console_pending(dev, true) <= 0)
		return -EAGAIN;

	return (u8)priv->rx_buf[priv->rx_pos++];
}

static ssize_t virtio_console_write(struct virtio_console_priv *priv,
				    const char *s, size_t len)
{
	size_t chunk = min(len, sizeof(priv->tx_buf));
	struct virtio_sg sg = {
		.addr = priv->tx_buf,
		.length = chunk,
	};
	struct virtio_sg *sgs[1] = { &sg };
	unsigned int rlen;
	ulong start;
	int ret;

	if (!chunk)
		return 0;

	memcpy(priv->tx_buf, s, chunk);

	ret = virtqueue_add(priv->out_vq, sgs, 1, 0);
	if (ret)
		return ret;

	virtqueue_kick(priv->out_vq);

	start = get_timer(0);
	while (!virtqueue_get_buf(priv->out_vq, &rlen)) {
		if (get_timer(start) > VIRTIO_CONSOLE_TIMEOUT_MS)
			return -ETIMEDOUT;
	}

	return chunk;
}

static int virtio_console_putc(struct udevice *dev, const char ch)
{
	struct virtio_console_priv *priv = dev_get_priv(dev);
	ssize_t ret;

	ret = virtio_console_write(priv, &ch, 1);
	if (ret < 0)
		return ret;

	return 0;
}

static ssize_t virtio_console_puts(struct udevice *dev, const char *s,
				   size_t len)
{
	struct virtio_console_priv *priv = dev_get_priv(dev);

	return virtio_console_write(priv, s, len);
}

static int virtio_console_bind(struct udevice *dev)
{
	struct virtio_dev_priv *uc_priv = dev_get_uclass_priv(dev->parent);

	virtio_driver_features_init(uc_priv, NULL, 0, NULL, 0);

	return 0;
}

static int virtio_console_probe(struct udevice *dev)
{
	struct virtio_console_priv *priv = dev_get_priv(dev);
	struct virtqueue *vqs[2];
	int ret;

	ret = virtio_find_vqs(dev, 2, vqs);
	if (ret)
		return ret;

	priv->in_vq = vqs[0];
	priv->out_vq = vqs[1];

	return 0;
}

static const struct dm_serial_ops virtio_console_ops = {
	.getc	= virtio_console_getc,
	.putc	= virtio_console_putc,
	.puts	= virtio_console_puts,
	.pending = virtio_console_pending,
};

U_BOOT_DRIVER(virtio_console) = {
	.name	= VIRTIO_CONSOLE_DRV_NAME,
	.id	= UCLASS_SERIAL,
	.bind	= virtio_console_bind,
	.probe	= virtio_console_probe,
	.remove	= virtio_reset,
	.ops	= &virtio_console_ops,
	.priv_auto = sizeof(struct virtio_console_priv),
	.flags	= DM_FLAG_ACTIVE_DMA,
};
