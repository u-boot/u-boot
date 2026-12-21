// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2026 SpacemiT (Hangzhou) Technology Co. Ltd
 *
 * Ported from the Linux driver (drivers/ufs/host/ufs-spacemit.c). The
 * hibernate, event and PM hooks are left out as U-Boot does not use them.
 */

#include <asm/io.h>
#include <dm.h>
#include <dm/device_compat.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/iopoll.h>

#include "ufs-spacemit.h"
#include "ufs.h"

struct ufs_spacemit_dme_attr_val {
	u32 attr_sel;
	u32 mib_val;
};

static int ufs_spacemit_dme_set(struct ufs_hba *hba,
				const struct ufs_spacemit_dme_attr_val *v,
				int n)
{
	int ret = 0;
	int attr_node = 0;

	for (attr_node = 0; attr_node < n; attr_node++) {
		ret = ufshcd_dme_set(hba, v[attr_node].attr_sel,
				     v[attr_node].mib_val);

		if (ret)
			return ret;
	}

	return 0;
}

static u32 ufs_spacemit_get_sys1clk_1us(struct ufs_hba *hba)
{
	struct ufs_spacemit_host *host = dev_get_priv(hba->dev);
	unsigned long rate_hz;

	rate_hz = clk_get_rate(host->axi_clk);
	if (IS_ERR_VALUE(rate_hz) || !rate_hz)
		return 0;

	return DIV_ROUND_CLOSEST(rate_hz, 1000000);
}

static int ufs_spacemit_wait_mphy_pll_lock(struct ufs_hba *hba)
{
	u32 val;
	int err;

	err = read_poll_timeout(ufshcd_readl, val, val & MPHY_PLL_LOCK_BIT,
				10, MPHY_PLL_LOCK_TIMEOUT_US, hba,
				UFS_PHY_MNG_BASE + UFS_MPHY_PU_CTRL);

	if (err)
		dev_err(hba->dev, "M-PHY PLL lock timeout\n");

	return err;
}

static int ufs_spacemit_mphy_init(struct ufs_hba *hba)
{
	int ret;

	/* reset all mphy logical */
	ufshcd_writel(hba, 0x003, UFS_PHY_MNG_BASE + UFS_MPHY_RST_CTRL);

	/* power up all */
	ufshcd_writel(hba, MPHY_PU_ALL, UFS_PHY_MNG_BASE + UFS_MPHY_PU_CTRL);

	/* asserted ana_rx_hb8_reset */
	ufshcd_writel(hba, MPHY_PU_WITH_HB8_RESET,
		      UFS_PHY_MNG_BASE + UFS_MPHY_PU_CTRL);
	udelay(500);

	/* deasserted ana_rx_hb8_reset */
	ufshcd_writel(hba, MPHY_PU_ALL, UFS_PHY_MNG_BASE + UFS_MPHY_PU_CTRL);

	/* Enable reference clock & deassert ufs device reset */
	ufshcd_writel(hba, MPHY_DEVICE_REFCLK_OE | MPHY_DEVICE_HW_RESET,
		      UFS_PHY_MNG_BASE + UFS_DEVICE_IO_CTRL);

	udelay(1000);

	ret = ufs_spacemit_wait_mphy_pll_lock(hba);
	if (ret < 0)
		return ret;

	dev_dbg(hba->dev, "M-PHY PLL locked successfully\n");

	ufshcd_writel(hba, 0x1, UFS_PHY_MNG_BASE + UFS_MPHY_BKDR_CTRL);

	ufshcd_writel(hba, 0x40, UFS_ATOP_BASE + (0xC2 << 2));

	ufshcd_writel(hba, 0x0, UFS_PHY_MNG_BASE + UFS_MPHY_BKDR_CTRL);

	udelay(2000);

	dev_dbg(hba->dev, "M-PHY init completed\n");

	return 0;
}

static int ufs_spacemit_uniprov1p6_init(struct ufs_hba *hba)
{
	static const struct ufs_spacemit_dme_attr_val setup_attrs[] = {
		{ UIC_ARG_MIB(PA_TXHSG1SYNCLENGTH), 0x4f },
		{ UIC_ARG_MIB(0x1553), 0xf }, /* PA_TXHSG1PREPARELENGTH */
		{ UIC_ARG_MIB(PA_TXHSG2SYNCLENGTH), 0x4f },
		{ UIC_ARG_MIB(0x1555), 0xf }, /* PA_TXHSG2PREPARELENGTH */
		{ UIC_ARG_MIB(PA_TXHSG3SYNCLENGTH), 0x4f },
		{ UIC_ARG_MIB(0x1557), 0xf }, /* PA_TXHSG3PREPARELENGTH */
		{ UIC_ARG_MIB(0x155A), 0x0 }, /* PA_TXMK2EXTENSION */
		{ UIC_ARG_MIB(0x155B), 0x1}, /* PA_PEERSCRAMBLING */
		{ UIC_ARG_MIB(0x155C), 0x1 }, /* PA_TXSKIP */
		{ UIC_ARG_MIB(0x155D), 250 }, /* PA_TXSKIPPERIOD */
		{ UIC_ARG_MIB(PA_LOCAL_TX_LCC_ENABLE), 0x0 },
		{ UIC_ARG_MIB(0x155F), 0x0 }, /* PA_PEER_TX_LCC_ENABLE */
		{ UIC_ARG_MIB(PA_SCRAMBLING), 0x1 },
		{ UIC_ARG_MIB(PA_GRANULARITY), 0x1 },
		{ UIC_ARG_MIB(0x15AB), 0x0 }, /* PA_MK2EXTENSIONGUARDBAND */
		{ UIC_ARG_MIB(PA_STALLNOCONFIGTIME), 15 },
		{ UIC_ARG_MIB(PA_TACTIVATE), 0x64 },
		{ UIC_ARG_MIB(PA_TXTRAILINGCLOCKS), 0x64 },
		/* RX_LS_PREPARELEN_TIME RX0 */
		{ UIC_ARG_MIB_SEL(0x008D, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(0)), 0x0B },
		/* RX_LS_PREPARELEN_TIME RX1 */
		{ UIC_ARG_MIB_SEL(0x008D, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(1)), 0x0B },
		/* RX_HIBERNATE_BKEN RX0 */
		{ UIC_ARG_MIB_SEL(0x00F4, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(0)), 0x9F },
		/* RX_HIBERNATE_BKEN RX1 */
		{ UIC_ARG_MIB_SEL(0x00F4, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(1)), 0x9F },
		/* PWM_BURST_closure_length */
		{ UIC_ARG_MIB_SEL(0x008E, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(0)),   15 },
		{ UIC_ARG_MIB_SEL(0x008E, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(1)),   15 },
		/* min_stall_not_config_time */
		{ UIC_ARG_MIB_SEL(0x0088, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(0)), 0xFF },
		{ UIC_ARG_MIB_SEL(0x0088, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(1)), 0xFF },
		{ UIC_ARG_MIB_SEL(TX_HIBERN8TIME_CAPABILITY,
				  UIC_ARG_MPHY_TX_GEN_SEL_INDEX(0)), 0x64 },
		{ UIC_ARG_MIB_SEL(TX_HIBERN8TIME_CAPABILITY,
				  UIC_ARG_MPHY_TX_GEN_SEL_INDEX(1)), 0x64 },
		{ UIC_ARG_MIB_SEL(RX_HIBERN8TIME_CAPABILITY,
				  UIC_ARG_MPHY_RX_GEN_SEL_INDEX(0)), 0x64 },
		{ UIC_ARG_MIB_SEL(RX_HIBERN8TIME_CAPABILITY,
				  UIC_ARG_MPHY_RX_GEN_SEL_INDEX(1)), 0x64 },
		/* TX EQ 3DB */
		{ UIC_ARG_MIB_SEL(0x00CD, UIC_ARG_MPHY_TX_GEN_SEL_INDEX(0)),  0x5 },
		/* RX garbage cnt = 32 SI */
		{ UIC_ARG_MIB_SEL(0x00F2, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(0)), 0x9F },
		{ UIC_ARG_MIB_SEL(0x00F2, UIC_ARG_MPHY_RX_GEN_SEL_INDEX(1)), 0x9F },
	};

	return ufs_spacemit_dme_set(hba, setup_attrs, ARRAY_SIZE(setup_attrs));
}

static int ufs_spacemit_link_startup_pre_change(struct ufs_hba *hba)
{
	u32 value, sys1clk_1us;
	int err;

	err = ufs_spacemit_mphy_init(hba);
	if (err < 0)
		return err;

	err = ufs_spacemit_uniprov1p6_init(hba);
	if (err)
		return err;

	/* config sysclk and tx symbol clk before link startup */
	value = UFS_MAX_LINKSTARTUP_TIMER;

	/* clear bit0~bit3, select b0 design */
	value &= ~0xf;

	ufshcd_writel(hba, value, UFS_PA_LINK_STARTUP_TIMER);

	sys1clk_1us = ufs_spacemit_get_sys1clk_1us(hba);
	if (!sys1clk_1us)
		sys1clk_1us = DIV_ROUND_CLOSEST(UFS_AXI_CLK_LOW_FREQ_HZ, 1000000);
	ufshcd_writel(hba, sys1clk_1us, UFS_SYS1CLK_1US);
	ufshcd_writel(hba, UFS_TX_SYMBO_CLK, UFS_TX_SYMBOL_CLK_NS_US);

	dev_dbg(hba->dev, "REG_UFS_SYS1CLK_1US: 0x%x\n",
		ufshcd_readl(hba, UFS_SYS1CLK_1US));
	dev_dbg(hba->dev, "REG_UFS_TX_SYMBOL_CLK_NS_US: 0x%x\n",
		ufshcd_readl(hba, UFS_TX_SYMBOL_CLK_NS_US));

	return 0;
}

static int ufs_spacemit_link_startup_post_change(struct ufs_hba *hba)
{
	/* Add 0xe8 make UFS2.1 run GEAR3 + 2Lane@409M */
	static const struct ufs_spacemit_dme_attr_val setup_attrs[] = {
		{ UIC_ARG_MIB_SEL(0xe8, UIC_ARG_MPHY_TX_GEN_SEL_INDEX(0)), 0x97 },
		{ UIC_ARG_MIB_SEL(0xe8, UIC_ARG_MPHY_TX_GEN_SEL_INDEX(0)), 0xd7 },
		{ UIC_ARG_MIB_SEL(0xe8, UIC_ARG_MPHY_TX_GEN_SEL_INDEX(0)), 0x17 },
		{ UIC_ARG_MIB(DL_AFC0REQTIMEOUTVAL), UFS_DL_AFC0REQTIMEOUTVAL_MAX },
	};

	return ufs_spacemit_dme_set(hba, setup_attrs, ARRAY_SIZE(setup_attrs));
}

static int ufs_spacemit_link_startup_notify(struct ufs_hba *hba,
					    enum ufs_notify_change_status status)
{
	int err = 0;

	switch (status) {
	case PRE_CHANGE:
		err = ufs_spacemit_link_startup_pre_change(hba);
		break;
	case POST_CHANGE:
		err = ufs_spacemit_link_startup_post_change(hba);
		break;
	default:
		break;
	}

	return err;
}

static u32 ufs_spacemit_max_gear(u32 pwr)
{
	return pwr == SLOW_MODE ? K3_UFS_MAX_PWM_GEAR : K3_UFS_MAX_HS_GEAR;
}

/*
 * U-Boot counterpart of the Linux negotiate_pwr_mode() hook: clamp the
 * capabilities to the K3 host limits. The core falls back to SLOW_MODE with
 * a PWM gear when HS is not supported.
 */
static int ufs_spacemit_get_max_pwr_mode(struct ufs_hba *hba,
					 struct ufs_pwr_mode_info *max_pwr_info)
{
	struct ufs_pa_layer_attr *info = &max_pwr_info->info;

	info->gear_rx = min(info->gear_rx, ufs_spacemit_max_gear(info->pwr_rx));
	info->gear_tx = min(info->gear_tx, ufs_spacemit_max_gear(info->pwr_tx));
	info->lane_rx = min_t(u32, info->lane_rx, K3_UFS_MAX_LANES);
	info->lane_tx = min_t(u32, info->lane_tx, K3_UFS_MAX_LANES);

	return 0;
}

/*
 * Linux calls this from its apply_dev_quirks() hook, right before the first
 * power mode change. U-Boot has neither that hook nor device quirks, so it is
 * called on PRE_CHANGE of the power mode change instead, without the
 * UFS_DEVICE_QUIRK_HOST_PA_SAVECONFIGTIME and WDC PA_TACTIVATE handling.
 */
static int ufs_spacemit_apply_dev_quirks(struct ufs_hba *hba)
{
	static const struct ufs_spacemit_dme_attr_val setup_attrs[] = {
		/* LCC_DISABLE */
		{ UIC_ARG_MIB_SEL(TX_LCC_ENABLE, UIC_ARG_MPHY_TX_GEN_SEL_INDEX(0)), 0 },
		{ UIC_ARG_MIB_SEL(TX_LCC_ENABLE, UIC_ARG_MPHY_TX_GEN_SEL_INDEX(1)), 0 },
		/* TX_Min_ActivateTime */
		{ UIC_ARG_MIB_SEL(TX_MIN_ACTIVATETIME, UIC_ARG_MPHY_TX_GEN_SEL_INDEX(0)), 0x0 },
		{ UIC_ARG_MIB_SEL(TX_MIN_ACTIVATETIME, UIC_ARG_MPHY_TX_GEN_SEL_INDEX(1)), 0x0 },
	};

	return ufs_spacemit_dme_set(hba, setup_attrs, ARRAY_SIZE(setup_attrs));
}

static int ufs_spacemit_pwr_change_notify(struct ufs_hba *hba,
					  enum ufs_notify_change_status status,
					  struct ufs_pa_layer_attr *dev_req_params)
{
	int ret = 0;

	switch (status) {
	case PRE_CHANGE:
		ret = ufs_spacemit_apply_dev_quirks(hba);
		if (ret)
			return ret;

		/* Pre-Configure M-PHY HS rate/gear to lock PLL */
		ret = ufshcd_dme_set(hba, UIC_ARG_MIB(ANA_HSGEAR_CTRL_ATTR), 0x25);
		if (ret)
			return ret;

		ret = ufs_spacemit_wait_mphy_pll_lock(hba);
		break;
	case POST_CHANGE:
		/* Reset register, hand control back to M-PHY */
		ret = ufshcd_dme_set(hba, UIC_ARG_MIB(ANA_HSGEAR_CTRL_ATTR), 0x00);
		break;
	default:
		return -EINVAL;
	}

	return ret;
}

static void ufs_spacemit_advertise_quirks(struct ufs_hba *hba)
{
	hba->quirks |= UFSHCD_QUIRK_BROKEN_AUTO_HIBERN8;
}

static int ufs_spacemit_init(struct ufs_hba *hba)
{
	struct udevice *dev = hba->dev;
	struct ufs_spacemit_host *host = dev_get_priv(dev);
	int ret;

	host->axi_clk = devm_clk_get(dev, "axi");
	if (IS_ERR(host->axi_clk)) {
		ret = PTR_ERR(host->axi_clk);
		dev_err(dev, "Failed to get axi clock: %d\n", ret);
		return ret;
	}

	host->ref_clk = devm_clk_get(dev, "ref_clk");
	if (IS_ERR(host->ref_clk)) {
		ret = PTR_ERR(host->ref_clk);
		dev_err(dev, "Failed to get ref_clk clock: %d\n", ret);
		return ret;
	}

	ret = reset_get_by_index(dev, 0, &host->rst);
	if (ret) {
		dev_err(dev, "Failed to get reset control: %d\n", ret);
		return ret;
	}

	ret = clk_enable(host->axi_clk);
	if (ret) {
		dev_err(dev, "Failed to enable axi clock: %d\n", ret);
		goto err_free_reset;
	}

	ret = clk_enable(host->ref_clk);
	if (ret) {
		dev_err(dev, "Failed to enable ref_clk clock: %d\n", ret);
		goto err_disable_axi_clk;
	}

	ret = reset_deassert(&host->rst);
	if (ret) {
		dev_err(dev, "Failed to deassert reset: %d\n", ret);
		goto err_disable_ref_clk;
	}

	host->hba = hba;
	ufs_spacemit_advertise_quirks(hba);

	return 0;

err_disable_ref_clk:
	clk_disable(host->ref_clk);
err_disable_axi_clk:
	clk_disable(host->axi_clk);
err_free_reset:
	reset_free(&host->rst);

	return ret;
}

static void ufs_spacemit_exit(struct ufs_spacemit_host *host)
{
	reset_assert(&host->rst);
	clk_disable(host->ref_clk);
	clk_disable(host->axi_clk);
	reset_free(&host->rst);
}

/**
 * ufs_spacemit_device_reset - Toggle device reset line
 * @hba: per-adapter instance
 *
 * Toggles the reset line to reset the attached UFS device.
 *
 * Returns: 0 on success
 */
static int ufs_spacemit_device_reset(struct ufs_hba *hba)
{
	u32 val;
	/* Disable reference clock & asserted ufs device reset */
	ufshcd_writel(hba, 0x000, UFS_PHY_MNG_BASE + UFS_DEVICE_IO_CTRL);
	udelay(10);

	/* Enable reference clock */
	val = MPHY_DEVICE_REFCLK_OE;
	ufshcd_writel(hba, val, UFS_PHY_MNG_BASE + UFS_DEVICE_IO_CTRL);
	udelay(10);

	/* Deassert ufs device reset */
	val |= MPHY_DEVICE_HW_RESET;
	ufshcd_writel(hba, val, UFS_PHY_MNG_BASE + UFS_DEVICE_IO_CTRL);
	udelay(10);

	return 0;
}

static struct ufs_hba_ops ufs_hba_spacemit_vops = {
	.init = ufs_spacemit_init,
	.get_max_pwr_mode = ufs_spacemit_get_max_pwr_mode,
	.link_startup_notify = ufs_spacemit_link_startup_notify,
	.pwr_change_notify = ufs_spacemit_pwr_change_notify,
	.device_reset = ufs_spacemit_device_reset,
};

static const struct udevice_id ufs_spacemit_of_match[] = {
	{ .compatible = "spacemit,k3-ufshc" },
	{ /* sentinel */ }
};

static int ufs_spacemit_probe(struct udevice *dev)
{
	struct ufs_spacemit_host *host = dev_get_priv(dev);
	int ret;

	ret = ufshcd_probe(dev, &ufs_hba_spacemit_vops);
	if (ret) {
		dev_err(dev, "ufshcd_probe() failed: %d\n", ret);
		/* host->hba is only set once init acquired its resources */
		if (host->hba)
			ufs_spacemit_exit(host);
	}

	return ret;
}

U_BOOT_DRIVER(ufs_spacemit) = {
	.name		= "ufshcd-spacemit",
	.id		= UCLASS_UFS,
	.of_match	= ufs_spacemit_of_match,
	.probe		= ufs_spacemit_probe,
	.priv_auto	= sizeof(struct ufs_spacemit_host),
};
