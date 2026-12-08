// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2024, Texas Instruments Incorporated - https://www.ti.com/
 *
 */

#include <asm/global_data.h>
#include <asm/io.h>
#include <dm/uclass.h>
#include <errno.h>
#include <fdt_support.h>
#include <k3-ddrss.h>
#include <linux/sizes.h>
#include <log.h>
#include <spl.h>

#include "am62x_dram.h"
#include "../common/am62x_eeprom.h"

DECLARE_GLOBAL_DATA_PTR;

#define AM64_DDRSS_SS_BASE	0x0F300000
#define DDRSS_V2A_CTL_REG	0x0020
#define SZ_6G	(SZ_2G + SZ_4G)

static const struct ddr_bank am62x_ddr_banks[] = {
	{.start = 0x80000000, .max_size = SZ_2G},
	{.start = 0x880000000, .max_size = SZ_6G},
	{.start = 0, .max_size = 0}
};

static int get_dram_size(u64 *size)
{
	struct var_eeprom *ep = VAR_EEPROM_DATA;

	if (!size)
		return -EINVAL;

	if (read_eeprom_header())
		return -EIO;

	var_eeprom_get_dram_size(ep, size);

	return 0;
}

static int var_dram_init_mem_size_base(void)
{
	u64 dram_size;
	int ret;
	u32 v2a;

	ret = get_dram_size(&dram_size);
	if (ret) {
		printf("%s: Error: could not get dram size from EEPROM\n", __func__);
		return ret;
	}

	if ((u64)dram_size > SZ_2G)
		gd->ram_size = (phys_size_t)SZ_2G;
	else
		gd->ram_size = (phys_size_t)dram_size;

	if (IS_ENABLED(CONFIG_K3_DDRSS)) {
		/*
		 * Set V2A_CTL_REG.
		 * Calculated as: (SDRAM_IDX << 5) | REGION_IDX
		 * Size  SDRAM_IDX  REGION_IDX  V2A_CTL_REG
		 * 1G    14         17          0x1D1
		 * 2G    15         17          0x1F1
		 * 4G    16         17          0x211
		 * 8G    17         17          0x231
		 */
		v2a = readl(AM64_DDRSS_SS_BASE + DDRSS_V2A_CTL_REG) & ~0x3FF;
		switch ((unsigned long long)dram_size) {
		case SZ_1G:
			v2a |= 0x1D1;
			break;
		case SZ_2G:
			v2a |= 0x1F1;
			break;
		case SZ_4G:
			v2a |= 0x211;
			break;
		case SZ_8G:
			v2a |= 0x231;
			break;
		default:
			printf("%s: unsupported DRAM size 0x%llx (expected 1/2/4/8 GiB)\n",
			       __func__, (unsigned long long)dram_size);
			return -EINVAL;
		}
		writel(v2a, AM64_DDRSS_SS_BASE + DDRSS_V2A_CTL_REG);
	}

	return ret;
}

static int var_dram_init_banksize(void)
{
	u64 dram_size, remaining_size;
	int ret, bank = 0;

	ret = get_dram_size(&dram_size);

	if (ret) {
		printf("%s: could not get dram size from eeprom, falling back to device tree\n",
		       __func__);
		ret = fdtdec_setup_memory_banksize();
		if (ret)
			printf("%s: error setting up memory banksize from device tree. %d\n",
			       __func__, ret);

		return ret;
	}

	remaining_size = dram_size;
	for (bank = 0;
	     bank < CONFIG_NR_DRAM_BANKS && am62x_ddr_banks[bank].max_size != 0 && remaining_size;
	     bank++) {
		/* Calculate bank size */
		if (remaining_size >= am62x_ddr_banks[bank].max_size) {
			gd->dram[bank].size = am62x_ddr_banks[bank].max_size;
			remaining_size -= am62x_ddr_banks[bank].max_size;
		} else {
			gd->dram[bank].size = remaining_size;
			remaining_size = 0;
		}

		/* Assign bank start*/
		gd->dram[bank].start = am62x_ddr_banks[bank].start;

		debug("%s: DRAM Bank #%d: start = 0x%llx, size = 0x%llx\n",
		      __func__, bank,
		      (unsigned long long)gd->dram[bank].start,
		      (unsigned long long)gd->dram[bank].size);
	}

	return 0;
}

int dram_init(void)
{
	int ret;

	ret = fdtdec_setup_mem_size_base_lowest();
	if (ret)
		printf("Error setting up mem size and base. %d\n", ret);
	else
		/* Override fdtdec_setup_mem_size_base_lowest with memory size from EEPROM */
		ret = var_dram_init_mem_size_base();

	return ret;
}

int dram_init_banksize(void)
{
	return var_dram_init_banksize();
}
