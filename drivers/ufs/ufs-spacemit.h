/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * SpacemiT UFS Host Controller driver
 *
 * Copyright (c) 2026 SpacemiT (Hangzhou) Technology Co. Ltd
 */

#ifndef _UFS_SPACEMIT_H_
#define _UFS_SPACEMIT_H_

#include <clk.h>
#include <linux/bitops.h>
#include <reset.h>

/* Spacemit K3 UFS host controller vendor specific registers */
#define UFS_SYS1CLK_1US			0xC0
#define UFS_TX_SYMBOL_CLK_NS_US		0xC4
#define UFS_PA_LINK_STARTUP_TIMER	0xD8

/* MPHY control registers */
#define UFS_PHY_MNG_BASE		0x1B00
#define UFS_MPHY_RST_CTRL		0x0
#define UFS_MPHY_PU_CTRL		0x4
#define UFS_MPHY_BKDR_CTRL		0x8
#define UFS_DEVICE_IO_CTRL		0xC

/* ATOP base*/
#define UFS_ATOP_BASE			0x1C00

#define UFS_TX_SYMBO_CLK		0x800
#define UFS_MAX_LINKSTARTUP_TIMER	0xFFFFFFFF
#define UFS_DL_AFC0REQTIMEOUTVAL_MAX	0xFFFF

/* Special analog register */
#define ANA_HSGEAR_CTRL_ATTR		0x00C1

#define UFS_AXI_CLK_LOW_FREQ_HZ		409600000UL

/* PHY register magic values */
#define MPHY_PU_ALL			0x87f
#define MPHY_PU_WITH_HB8_RESET		0xb7f
#define MPHY_DEVICE_REFCLK_OE		BIT(8)
#define MPHY_DEVICE_HW_RESET		BIT(0)

#define MPHY_PLL_LOCK_BIT		BIT(31)
#define MPHY_PLL_LOCK_TIMEOUT_US	10000

/* K3 M-PHY limits (ufshcd_init_host_params() defaults in Linux) */
#define K3_UFS_MAX_LANES		2
#define K3_UFS_MAX_HS_GEAR		UFS_HS_G3
#define K3_UFS_MAX_PWM_GEAR		UFS_PWM_G4

struct ufs_spacemit_host {
	struct ufs_hba *hba;
	struct clk *axi_clk;
	struct clk *ref_clk;
	struct reset_ctl rst;
};

#endif /* _UFS_SPACEMIT_H_ */
