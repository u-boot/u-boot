/* SPDX-License-Identifier: GPL-2.0-only OR MIT */
/*
 * Copyright (C) 2026 PHYTEC Messtechnik GmbH
 * Author: Dominik Haller <d.haller@phytec.de>
 *
 * LPDDR4 deltas for phyCORE-AM68x/TDA4x
 */

#ifndef PHYCORE_AM68X_DDR_DATA
#define PHYCORE_AM68X_DDR_DATA

#include "../common/k3/k3_ddrss_patch.h"

#define PHYCORE_AM68X_DDR_FHS_CNT_8GB		5
#define PHYCORE_AM68X_DDR_INTRLV_SIZE_8GB	9

/* RAM size encoding of the EEPROM introspection data */
enum {
	PHYCORE_AM68X_RAM_SIZE_1X512MB = 0,
	PHYCORE_AM68X_RAM_SIZE_1X1GB = 1,
	PHYCORE_AM68X_RAM_SIZE_2X512MB = 2,
	PHYCORE_AM68X_RAM_SIZE_1X2GB = 3,
	PHYCORE_AM68X_RAM_SIZE_2X1GB = 4,
	PHYCORE_AM68X_RAM_SIZE_1X4GB = 5,
	PHYCORE_AM68X_RAM_SIZE_2X2GB = 6,
	PHYCORE_AM68X_RAM_SIZE_1X8GB = 7,
	PHYCORE_AM68X_RAM_SIZE_2X4GB = 8,
	PHYCORE_AM68X_RAM_SIZE_2X8GB = 9,
};

/*
 * The J721S2 has up to two LPDDR4 memory controllers holding the same DDR
 * configuration. The controller registers are identical for both
 * controllers; only the PI configuration differs (offset 67).
 */
static struct ddr_reg phycore_am68x_ddrss_8gb_ctl_regs[] = {
	{ 267, 0x03030303 },
	{ 271, 0x1FFF1000 },
	{ 273, 0x000101FF },
	{ 278, 0x00030000 },
	{ 287, 0x04010100 },
};

static struct ddr_reg phycore_am68x_ddrss0_8gb_pi_regs[] = {
	{ 14, 0x0800000F },
	{ 29, 0x0F000000 },
	{ 45, 0x000F0F00 },
	{ 55, 0x0F000000 },
	{ 67, 0x0102020F },
};

static struct ddr_reg phycore_am68x_ddrss1_8gb_pi_regs[] = {
	{ 14, 0x0800000F },
	{ 29, 0x0F000000 },
	{ 45, 0x000F0F00 },
	{ 55, 0x0F000000 },
	{ 67, 0x0002020F },
};

static struct ddrss __maybe_unused phycore_am68x_ddrss0_8gb = {
	.ctl_regs = phycore_am68x_ddrss_8gb_ctl_regs,
	.ctl_regs_num = ARRAY_SIZE(phycore_am68x_ddrss_8gb_ctl_regs),
	.pi_regs = phycore_am68x_ddrss0_8gb_pi_regs,
	.pi_regs_num = ARRAY_SIZE(phycore_am68x_ddrss0_8gb_pi_regs),
	.phy_regs = NULL,
	.phy_regs_num = 0,
};

static struct ddrss __maybe_unused phycore_am68x_ddrss1_8gb = {
	.ctl_regs = phycore_am68x_ddrss_8gb_ctl_regs,
	.ctl_regs_num = ARRAY_SIZE(phycore_am68x_ddrss_8gb_ctl_regs),
	.pi_regs = phycore_am68x_ddrss1_8gb_pi_regs,
	.pi_regs_num = ARRAY_SIZE(phycore_am68x_ddrss1_8gb_pi_regs),
	.phy_regs = NULL,
	.phy_regs_num = 0,
};

#endif /* PHYCORE_AM68X_DDR_DATA */
