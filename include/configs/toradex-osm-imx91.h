/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (c) Toradex */

#ifndef __TORADEX_OSM_IMX91_H
#define __TORADEX_OSM_IMX91_H

#include <asm/arch/imx-regs.h>
#include <linux/sizes.h>

#define CFG_SYS_INIT_RAM_ADDR	PHYS_SDRAM
#define CFG_SYS_INIT_RAM_SIZE	SZ_2M

#define CFG_SYS_SDRAM_BASE	PHYS_SDRAM
#define PHYS_SDRAM		0x80000000
#define PHYS_SDRAM_SIZE		SZ_2G

#endif
