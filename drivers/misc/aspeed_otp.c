// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2021 Aspeed Technology Inc.
 */

#include <asm/io.h>
#include <dm.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/iopoll.h>
#include <linux/string.h>
#include <misc.h>

#define ASPEED_OTP_PROTECT_KEY		0x00
#define ASPEED_OTP_CMD			0x04
#define ASPEED_OTP_ADDR			0x10
#define ASPEED_OTP_STATUS		0x14
#define ASPEED_OTP_COMPARE_1		0x20
#define ASPEED_OTP_COMPARE_2		0x24
#define ASPEED_OTP_EXTRA_PROTECT	0x54

#define ASPEED_OTP_UNLOCK_KEY		0x349fe38a
#define ASPEED_OTP_CMD_READ		0x23b1e361
#define ASPEED_OTP_CMD_WRITE_MODE	0x23b1e362
#define ASPEED_OTP_STATUS_DONE		0x6
#define ASPEED_OTP_TIMEOUT_US		100000

/* Internal OTP addresses written to ASPEED_OTP_ADDR. */
#define ASPEED_OTP_CONF0_ADDR		0x800
#define ASPEED_OTP_MR			0x1000
#define ASPEED_OTP_MRA			0x3000
#define ASPEED_OTP_MRB			0x5000

#define ASPEED_OTP_CONF0_SEC_SHIFT	16
#define ASPEED_OTP_SEC_RANGE_MASK	0x3f
#define ASPEED_OTP_SEC_UNIT_WORDS	32
#define ASPEED_OTP_DATA_SIZE		(8 * 1024)
#define ASPEED_OTP_WORD_SIZE		4

struct aspeed_otp_priv {
	void __iomem *base;
	unsigned int secure_words;
	bool initialized;
	bool failed;
};

static int aspeed_otp_wait_idle(struct aspeed_otp_priv *priv)
{
	u32 status;
	int ret;

	ret = readl_poll_timeout(priv->base + ASPEED_OTP_STATUS, status,
				 (status & ASPEED_OTP_STATUS_DONE) ==
				 ASPEED_OTP_STATUS_DONE,
				 ASPEED_OTP_TIMEOUT_US);
	if (ret)
		priv->failed = true;

	return ret;
}

static int aspeed_otp_wait_complete(struct aspeed_otp_priv *priv)
{
	/* Wait at least 1 us after issuing an OTP command. */
	udelay(1);
	return aspeed_otp_wait_idle(priv);
}

static int aspeed_otp_unlock(struct aspeed_otp_priv *priv)
{
	writel(ASPEED_OTP_UNLOCK_KEY, priv->base + ASPEED_OTP_PROTECT_KEY);
	if (readl(priv->base + ASPEED_OTP_PROTECT_KEY) != 1)
		return -EIO;

	return 0;
}

static void aspeed_otp_lock(struct aspeed_otp_priv *priv)
{
	writel(0, priv->base + ASPEED_OTP_PROTECT_KEY);
	readl(priv->base + ASPEED_OTP_PROTECT_KEY);
}

static int aspeed_otp_read_pair(struct aspeed_otp_priv *priv,
				u32 addr, u32 data[2])
{
	int ret;

	writel(addr, priv->base + ASPEED_OTP_ADDR);
	writel(ASPEED_OTP_CMD_READ, priv->base + ASPEED_OTP_CMD);

	ret = aspeed_otp_wait_complete(priv);
	if (ret)
		return ret;

	data[0] = readl(priv->base + ASPEED_OTP_COMPARE_1);
	data[1] = readl(priv->base + ASPEED_OTP_COMPARE_2);

	return 0;
}

static int aspeed_otp_init_read_mode(struct aspeed_otp_priv *priv)
{
	static const u32 mode_addrs[] = {
		ASPEED_OTP_MRA, ASPEED_OTP_MRB, ASPEED_OTP_MR,
	};
	unsigned int i;
	u32 data[2];
	int ret;

	/* Earlier firmware can leave the OTP macro in programming mode. */
	for (i = 0; i < ARRAY_SIZE(mode_addrs); i++) {
		writel(mode_addrs[i], priv->base + ASPEED_OTP_ADDR);
		writel(0, priv->base + ASPEED_OTP_COMPARE_1);
		writel(ASPEED_OTP_CMD_WRITE_MODE, priv->base + ASPEED_OTP_CMD);

		ret = aspeed_otp_wait_complete(priv);
		if (ret)
			return ret;
	}

	ret = aspeed_otp_read_pair(priv, ASPEED_OTP_CONF0_ADDR, data);
	if (ret)
		return ret;

	priv->secure_words = ((data[0] >> ASPEED_OTP_CONF0_SEC_SHIFT) &
			      ASPEED_OTP_SEC_RANGE_MASK) *
			     ASPEED_OTP_SEC_UNIT_WORDS;
	priv->initialized = true;

	return 0;
}

static int aspeed_otp_read_words(struct aspeed_otp_priv *priv,
				 unsigned int word, u8 *buf, int size)
{
	u32 data[2];
	__le32 value;
	unsigned int index;
	int ret;

	while (size) {
		ret = aspeed_otp_read_pair(priv, word & ~1U, data);
		if (ret)
			return ret;

		for (index = word & 1; index < ARRAY_SIZE(data) && size;
		     index++) {
			value = cpu_to_le32(data[index]);
			memcpy(buf, &value, sizeof(value));
			buf += ASPEED_OTP_WORD_SIZE;
			size -= ASPEED_OTP_WORD_SIZE;
			word++;
		}
	}

	return 0;
}

static int aspeed_otp_check_read_range(int offset, int size)
{
	if (offset < 0 || size < 0)
		return -EINVAL;

	if (offset % ASPEED_OTP_WORD_SIZE || size % ASPEED_OTP_WORD_SIZE)
		return -EINVAL;

	if (offset > ASPEED_OTP_DATA_SIZE ||
	    size > ASPEED_OTP_DATA_SIZE - offset)
		return -EINVAL;

	return 0;
}

static int aspeed_otp_read(struct udevice *dev, int offset, void *buf, int size)
{
	struct aspeed_otp_priv *priv = dev_get_priv(dev);
	unsigned int word, extra_words;
	int ret;

	ret = aspeed_otp_check_read_range(offset, size);
	if (ret || !size)
		return ret;
	if (!buf)
		return -EINVAL;
	if (priv->failed)
		return -EIO;

	word = offset / ASPEED_OTP_WORD_SIZE;

	ret = aspeed_otp_unlock(priv);
	if (ret)
		goto out_lock;

	ret = aspeed_otp_wait_idle(priv);
	if (ret)
		goto out_lock;

	if (!priv->initialized) {
		ret = aspeed_otp_init_read_mode(priv);
		if (ret)
			goto out_lock;
	}

	/* SEC54 can increase until ARM reset, so sample it on every read. */
	extra_words = (readl(priv->base + ASPEED_OTP_EXTRA_PROTECT) &
		       ASPEED_OTP_SEC_RANGE_MASK) * ASPEED_OTP_SEC_UNIT_WORDS;
	if (word < priv->secure_words || word < extra_words) {
		ret = -EACCES;
		goto out_lock;
	}

	ret = aspeed_otp_read_words(priv, word, buf, size);

out_lock:
	/* Relocking blocks new commands. A timed-out command may still run. */
	aspeed_otp_lock(priv);

	return ret ? ret : size;
}

static int aspeed_otp_probe(struct udevice *dev)
{
	struct aspeed_otp_priv *priv = dev_get_priv(dev);

	priv->base = dev_remap_addr(dev);
	if (!priv->base)
		return -EINVAL;

	return 0;
}

static const struct misc_ops aspeed_otp_ops = {
	.read = aspeed_otp_read,
};

static const struct udevice_id aspeed_otp_ids[] = {
	{ .compatible = "aspeed,ast2600-sbc" },
	{ }
};

U_BOOT_DRIVER(aspeed_otp) = {
	.name = "aspeed_otp",
	.id = UCLASS_MISC,
	.of_match = aspeed_otp_ids,
	.probe = aspeed_otp_probe,
	.ops = &aspeed_otp_ops,
	.priv_auto = sizeof(struct aspeed_otp_priv),
};
