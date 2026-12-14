// SPDX-License-Identifier: GPL-2.0+
/*
 * NXP LPSPI controller driver
 *
 * Copyright 2020, 2026 NXP
 * Author: Clark Wang <xiaoning.wang@nxp.com>
 */

#include <clk.h>
#include <dm.h>
#include <spi.h>
#include <asm/gpio.h>
#include <asm/io.h>
#include <asm/unaligned.h>
#include <dm/device_compat.h>
#include <linux/bitfield.h>
#include <linux/err.h>
#include <linux/iopoll.h>
#include <linux/math64.h>
#include "fsl_lpspi.h"

check_member(fsl_lpspi_regs, cr, 0x10);
check_member(fsl_lpspi_regs, ccr, 0x40);
check_member(fsl_lpspi_regs, fcr, 0x58);
check_member(fsl_lpspi_regs, tcr, 0x60);
check_member(fsl_lpspi_regs, rdr, 0x74);

#define LPSPI_MAX_CS		4
#define LPSPI_TIMEOUT_US	1000000

struct fsl_lpspi_priv {
	struct fsl_lpspi_regs __iomem *regs;
	struct clk *per_clk;
	struct clk *ipg_clk;
	struct gpio_desc cs_gpios[LPSPI_MAX_CS];
	unsigned int num_cs;
	unsigned int fifolen;
	unsigned int prescale;
	unsigned int wordlen;
	unsigned int mode;
	unsigned long timeout_us;
	int active_cs;
	bool needs_reset;
	u32 ccr;
};

static void fsl_lpspi_reset(struct fsl_lpspi_priv *priv)
{
	writel(LPSPI_CR_RTF | LPSPI_CR_RRF, &priv->regs->cr);
	writel(LPSPI_SR_CLEAR, &priv->regs->sr);
}

static int fsl_lpspi_set_speed(struct udevice *bus, unsigned int speed)
{
	struct fsl_lpspi_priv *priv = dev_get_priv(bus);
	unsigned long rate;
	unsigned int prescale;
	u64 divisor, div, timeout;
	u32 ccr;

	if (!speed)
		return -EINVAL;

	rate = clk_get_rate(priv->per_clk);
	if (IS_ERR_VALUE(rate))
		return (long)rate;
	if (!rate)
		return -EINVAL;

	/* SCK = input clock / (2^prescale * (SCKDIV + 2)). */
	for (prescale = 0; prescale < 8; prescale++) {
		divisor = (u64)speed << prescale;
		div = div64_u64(rate, divisor);
		if (div * divisor < rate)
			div++;
		div = max(div, 2ULL);
		if (div <= 257)
			break;
	}
	if (prescale == 8)
		return -EINVAL;

	div -= 2;
	ccr = FIELD_PREP(LPSPI_CCR_SCKDIV, div) |
	      FIELD_PREP(LPSPI_CCR_DBT, div) |
	      FIELD_PREP(LPSPI_CCR_PCSSCK, div / 2);
	if (priv->active_cs >= 0 &&
	    (priv->prescale != prescale || priv->ccr != ccr))
		return -EBUSY;

	priv->prescale = prescale;
	priv->ccr = ccr;
	/* Allow twice the wire time of a 32-bit word, even at low clocks. */
	timeout = div64_u64(64000000ULL * ((div + 2) << prescale), rate) + 1000;
	priv->timeout_us = max_t(u64, LPSPI_TIMEOUT_US, timeout);

	return 0;
}

static int fsl_lpspi_set_mode(struct udevice *bus, unsigned int mode)
{
	struct fsl_lpspi_priv *priv = dev_get_priv(bus);

	if (mode & ~(SPI_CPOL | SPI_CPHA | SPI_CS_HIGH | SPI_NO_RX | SPI_NO_TX))
		return -EINVAL;

	if (priv->active_cs >= 0 && priv->mode != mode)
		return -EBUSY;

	priv->mode = mode;

	return 0;
}

static int fsl_lpspi_set_wordlen(struct udevice *dev, unsigned int wordlen)
{
	struct fsl_lpspi_priv *priv = dev_get_priv(dev->parent);
	struct spi_slave *slave = dev_get_parent_priv(dev);

	if (wordlen != 8 && wordlen != 16 && wordlen != 32)
		return -EINVAL;

	if (priv->active_cs >= 0 && priv->wordlen != wordlen)
		return -EBUSY;

	priv->wordlen = wordlen;
	slave->wordlen = wordlen;

	return 0;
}

static void fsl_lpspi_config(struct fsl_lpspi_priv *priv, unsigned int cs)
{
	u32 tcr;

	fsl_lpspi_reset(priv);
	/* Allow the controller to stall while the FIFOs are serviced. */
	writel(LPSPI_CFGR1_MASTER, &priv->regs->cfgr1);
	writel(priv->ccr, &priv->regs->ccr);
	writel(0, &priv->regs->fcr);

	tcr = FIELD_PREP(LPSPI_TCR_FRAMESZ, priv->wordlen - 1) |
	      FIELD_PREP(LPSPI_TCR_PRESCALE, priv->prescale) |
	      FIELD_PREP(LPSPI_TCR_PCS, cs);
	if (priv->mode & SPI_CPHA)
		tcr |= LPSPI_TCR_CPHA;
	if (priv->mode & SPI_CPOL)
		tcr |= LPSPI_TCR_CPOL;
	writel(tcr, &priv->regs->tcr);
}

static int fsl_lpspi_claim_bus(struct udevice *dev)
{
	struct fsl_lpspi_priv *priv = dev_get_priv(dev->parent);
	struct dm_spi_slave_plat *plat = dev_get_parent_plat(dev);
	struct spi_slave *slave = dev_get_parent_priv(dev);
	unsigned long flags = GPIOD_IS_OUT;
	unsigned int cs = plat->cs[0];
	int ret;

	if (cs >= LPSPI_MAX_CS || !dm_gpio_is_valid(&priv->cs_gpios[cs]))
		return -EINVAL;

	if (priv->active_cs >= 0 || priv->needs_reset)
		return -EBUSY;

	ret = fsl_lpspi_set_wordlen(dev, slave->wordlen ?: SPI_DEFAULT_WORDLEN);
	if (ret)
		return ret;

	if (!(priv->mode & SPI_CS_HIGH))
		flags |= GPIOD_ACTIVE_LOW;
	ret = dm_gpio_clrset_flags(&priv->cs_gpios[cs],
				   GPIOD_MASK_DIR | GPIOD_ACTIVE_LOW, flags);
	if (ret)
		return ret;

	/* The SPI uclass has already supplied the requested speed and mode. */
	fsl_lpspi_config(priv, cs);

	return 0;
}

static int fsl_lpspi_release_bus(struct udevice *dev)
{
	struct fsl_lpspi_priv *priv = dev_get_priv(dev->parent);
	struct dm_spi_slave_plat *plat = dev_get_parent_plat(dev);
	unsigned int cs = plat->cs[0];
	int ret;

	if (cs >= LPSPI_MAX_CS || !dm_gpio_is_valid(&priv->cs_gpios[cs]))
		return -EINVAL;
	if (priv->active_cs >= 0 && priv->active_cs != (int)cs)
		return -EBUSY;

	ret = dm_gpio_set_value(&priv->cs_gpios[cs], 0);
	if (ret) {
		priv->active_cs = cs;
		priv->needs_reset = true;
		return ret;
	}
	priv->active_cs = -1;
	priv->needs_reset = false;
	fsl_lpspi_reset(priv);

	return 0;
}

static void fsl_lpspi_write_word(struct fsl_lpspi_priv *priv, const void *buf)
{
	u32 val = 0;

	if (buf) {
		switch (priv->wordlen) {
		case 8:
			val = *(const u8 *)buf;
			break;
		case 16:
			val = get_unaligned((const u16 *)buf);
			break;
		case 32:
			val = get_unaligned((const u32 *)buf);
			break;
		}
	}
	writel(val, &priv->regs->tdr);
}

static void fsl_lpspi_read_word(struct fsl_lpspi_priv *priv, void *buf)
{
	u32 val = readl(&priv->regs->rdr);

	if (!buf)
		return;

	switch (priv->wordlen) {
	case 8:
		*(u8 *)buf = val;
		break;
	case 16:
		put_unaligned((u16)val, (u16 *)buf);
		break;
	case 32:
		put_unaligned(val, (u32 *)buf);
		break;
	}
}

int fsl_lpspi_xfer_block(struct fsl_lpspi_priv *priv, unsigned int words,
			 const u8 **tx, u8 **rx);

/* Transfer at most one FIFO of data, draining RX even for TX-only transfers. */
int fsl_lpspi_xfer_block(struct fsl_lpspi_priv *priv, unsigned int words,
			 const u8 **tx, u8 **rx)
{
	unsigned int bytes = priv->wordlen / 8;
	unsigned int i;
	u32 status;
	int ret;

	for (i = 0; i < words; i++) {
		fsl_lpspi_write_word(priv, *tx);
		if (*tx)
			*tx += bytes;
	}

	for (i = 0; i < words; i++) {
		ret = readl_poll_timeout(&priv->regs->fsr, status,
					 status & LPSPI_FSR_RXCOUNT,
					 priv->timeout_us);
		if (ret)
			return ret;

		fsl_lpspi_read_word(priv, *rx);
		if (*rx)
			*rx += bytes;
	}

	status = readl(&priv->regs->sr);
	if (status & (LPSPI_SR_TEF | LPSPI_SR_REF))
		return -EIO;

	return 0;
}

static int fsl_lpspi_xfer(struct udevice *dev, unsigned int bitlen,
			  const void *dout, void *din, unsigned long flags)
{
	struct fsl_lpspi_priv *priv = dev_get_priv(dev->parent);
	struct dm_spi_slave_plat *plat = dev_get_parent_plat(dev);
	unsigned int cs = plat->cs[0];
	unsigned int words, count;
	const u8 *tx = dout;
	u8 *rx = din;
	u32 status;
	int ret = 0;
	int cs_ret;

	if (cs >= LPSPI_MAX_CS || !dm_gpio_is_valid(&priv->cs_gpios[cs]))
		return -EINVAL;
	if (priv->active_cs >= 0 && priv->active_cs != (int)cs)
		return -EBUSY;
	/* Retry deselection before allowing transfers after a cleanup failure. */
	if (priv->needs_reset) {
		ret = -EIO;
		goto out;
	}
	if (!priv->wordlen || bitlen % priv->wordlen) {
		ret = -EINVAL;
		goto out;
	}

	/* Do not disable or reconfigure the controller while CS is active. */
	if (priv->active_cs < 0 && (bitlen || (flags & SPI_XFER_BEGIN))) {
		fsl_lpspi_config(priv, cs);
		writel(LPSPI_CR_MEN, &priv->regs->cr);
		/* The command occupies a FIFO entry until it is loaded. */
		ret = readl_poll_timeout(&priv->regs->fsr, status,
					 !(status & LPSPI_FSR_TXCOUNT),
					 priv->timeout_us);
		if (ret)
			goto out;
	}

	if (flags & SPI_XFER_BEGIN) {
		priv->active_cs = cs;
		ret = dm_gpio_set_value(&priv->cs_gpios[cs], 1);
		if (ret)
			goto out;
	}
	/* A zero-length transfer only changes chip-select state. */
	if (!bitlen)
		goto out;

	words = bitlen / priv->wordlen;
	while (words) {
		count = min(words, priv->fifolen);
		ret = fsl_lpspi_xfer_block(priv, count, &tx, &rx);
		if (ret)
			break;
		words -= count;
	}

	/* Wait for the final trailing clock edge before deselecting the slave. */
	if (!ret)
		ret = readl_poll_timeout(&priv->regs->sr, status,
					 !(status & LPSPI_SR_MBF), priv->timeout_us);
	if (!ret && (status & (LPSPI_SR_TEF | LPSPI_SR_REF)))
		ret = -EIO;

out:
	/* GPIO CS and the enabled controller survive continuation calls. */
	if ((flags & SPI_XFER_END) || ret) {
		cs_ret = dm_gpio_set_value(&priv->cs_gpios[cs], 0);
		if (cs_ret) {
			priv->active_cs = cs;
			priv->needs_reset = true;
		} else {
			priv->active_cs = -1;
			priv->needs_reset = false;
			fsl_lpspi_reset(priv);
		}
		if (!ret)
			ret = cs_ret;
	}
	if (ret)
		dev_err(dev, "Transfer failed: %d\n", ret);

	return ret;
}

static int fsl_lpspi_init_cs(struct udevice *bus)
{
	struct fsl_lpspi_priv *priv = dev_get_priv(bus);
	unsigned long flags;
	unsigned int i;
	ofnode node;
	u32 cs;
	int ret;

	/* Do not drive CS until the slave's polarity has been determined. */
	ret = gpio_request_list_by_name(bus, "cs-gpios", priv->cs_gpios,
					ARRAY_SIZE(priv->cs_gpios), GPIOD_IS_IN);
	if (ret < 0)
		return ret;
	if (!ret)
		return -EINVAL;
	priv->num_cs = ret;

	for (i = 0; i < priv->num_cs; i++) {
		if (!dm_gpio_is_valid(&priv->cs_gpios[i]))
			continue;

		flags = GPIOD_IS_OUT | GPIOD_ACTIVE_LOW;
		dev_for_each_subnode(node, bus) {
			if (!ofnode_read_u32(node, "reg", &cs) && cs == i &&
			    ofnode_read_bool(node, "spi-cs-high"))
				flags &= ~GPIOD_ACTIVE_LOW;
		}
		ret = dm_gpio_clrset_flags(&priv->cs_gpios[i],
					   GPIOD_MASK_DIR | GPIOD_ACTIVE_LOW, flags);
		if (ret) {
			gpio_free_list(bus, priv->cs_gpios, priv->num_cs);
			return ret;
		}
	}

	return 0;
}

static int fsl_lpspi_probe(struct udevice *bus)
{
	struct fsl_lpspi_priv *priv = dev_get_priv(bus);
	unsigned int tx_depth, rx_depth;
	u32 param;
	int ret;

	priv->active_cs = -1;
	priv->regs = dev_read_addr_ptr(bus);
	if (!priv->regs)
		return -EINVAL;

	priv->per_clk = devm_clk_get(bus, "per");
	if (IS_ERR(priv->per_clk))
		return PTR_ERR(priv->per_clk);
	priv->ipg_clk = devm_clk_get(bus, "ipg");
	if (IS_ERR(priv->ipg_clk))
		return PTR_ERR(priv->ipg_clk);

	ret = clk_enable(priv->per_clk);
	if (ret)
		return ret;
	ret = clk_enable(priv->ipg_clk);
	if (ret)
		goto disable_per_clk;

	writel(LPSPI_CR_RST, &priv->regs->cr);
	writel(0, &priv->regs->cr);
	writel(0, &priv->regs->ier);
	writel(0, &priv->regs->der);
	fsl_lpspi_reset(priv);

	param = readl(&priv->regs->param);
	tx_depth = FIELD_GET(LPSPI_PARAM_TXFIFO, param);
	rx_depth = FIELD_GET(LPSPI_PARAM_RXFIFO, param);
	/* FIFO counts are eight bits wide. */
	if (tx_depth > 7 || rx_depth > 7) {
		ret = -EINVAL;
		goto disable_ipg_clk;
	}
	priv->fifolen = 1U << min(tx_depth, rx_depth);
	priv->wordlen = SPI_DEFAULT_WORDLEN;

	ret = fsl_lpspi_init_cs(bus);
	if (ret)
		goto disable_ipg_clk;

	return 0;

disable_ipg_clk:
	clk_disable(priv->ipg_clk);
disable_per_clk:
	clk_disable(priv->per_clk);

	return ret;
}

static int fsl_lpspi_remove(struct udevice *bus)
{
	struct fsl_lpspi_priv *priv = dev_get_priv(bus);
	unsigned int i;
	int ret = 0;
	int err;

	for (i = 0; i < priv->num_cs; i++) {
		err = dm_gpio_set_value(&priv->cs_gpios[i], 0);
		if (!ret)
			ret = err;
	}
	if (ret) {
		priv->needs_reset = true;
		return ret;
	}
	fsl_lpspi_reset(priv);
	gpio_free_list(bus, priv->cs_gpios, priv->num_cs);
	clk_disable(priv->ipg_clk);
	clk_disable(priv->per_clk);

	return ret;
}

static const struct dm_spi_ops fsl_lpspi_ops = {
	.claim_bus = fsl_lpspi_claim_bus,
	.release_bus = fsl_lpspi_release_bus,
	.xfer = fsl_lpspi_xfer,
	.set_speed = fsl_lpspi_set_speed,
	.set_mode = fsl_lpspi_set_mode,
	.set_wordlen = fsl_lpspi_set_wordlen,
};

static const struct udevice_id fsl_lpspi_ids[] = {
	{ .compatible = "fsl,imx7ulp-spi" },
	{ }
};

U_BOOT_DRIVER(fsl_lpspi) = {
	.name = "fsl_lpspi",
	.id = UCLASS_SPI,
	.of_match = fsl_lpspi_ids,
	.ops = &fsl_lpspi_ops,
	.priv_auto = sizeof(struct fsl_lpspi_priv),
	.probe = fsl_lpspi_probe,
	.remove = fsl_lpspi_remove,
};
