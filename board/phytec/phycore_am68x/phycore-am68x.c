// SPDX-License-Identifier: GPL-2.0-only OR MIT
/*
 * Copyright (C) 2025 PHYTEC Messtechnik GmbH
 * Author: Dominik Haller <d.haller@phytec.de>
 *
 * https://www.phytec.eu/en/produkte/system-on-modules/phycore-am68x-tda4x/
 */

#include <env.h>
#include <fdt_support.h>
#include <generic-phy.h>
#include <image.h>
#include <init.h>
#include <log.h>
#include <net.h>
#include <asm/arch/hardware.h>
#include <asm/gpio.h>
#include <asm/io.h>
#include <spl.h>
#include <dm.h>
#include <dm/uclass-internal.h>
#include <dm/root.h>
#include <asm/arch/k3-ddr.h>
#include <i2c.h>
#include <linux/sizes.h>
#include "../common/am6_som_detection.h"
#include "phycore-am68x-ddr-data.h"

DECLARE_GLOBAL_DATA_PTR;

#define PHYCORE_AM68X_DDR_LOW_SIZE		SZ_2G
#define PHYCORE_AM68X_DDR_HIGH_BASE		0x880000000ULL
#define PHYCORE_AM68X_DDR_HIGH_SIZE_4GB		SZ_2G
#define PHYCORE_AM68X_DDR_HIGH_SIZE_8GB		(SZ_4G + SZ_2G)

#if defined(CONFIG_K3_DDRSS)

static u8 phycore_am68x_ddr_size = PHYCORE_AM68X_RAM_SIZE_2X2GB;

static u8 phycore_am68x_detect_ddr_size(void)
{
	struct phytec_eeprom_data data;
	u8 ddr_size;
	int ret;

	if (IS_ENABLED(CONFIG_PHYCORE_AM68X_RAM_SIZE_FIX)) {
		if (IS_ENABLED(CONFIG_PHYCORE_AM68X_RAM_SIZE_2X4GB))
			return PHYCORE_AM68X_RAM_SIZE_2X4GB;
		return PHYCORE_AM68X_RAM_SIZE_2X2GB;
	}

	ret = phytec_eeprom_data_setup(&data, CONFIG_PHYTEC_EEPROM_BUS,
				       EEPROM_ADDR);
	if (ret || !data.valid) {
		printf("WARNING: Could not read DDR size from EEPROM, falling back to 4GB\n");
		return PHYCORE_AM68X_RAM_SIZE_2X2GB;
	}

	ddr_size = phytec_get_am6_ddr_size(&data);
	switch (ddr_size) {
	case PHYCORE_AM68X_RAM_SIZE_2X2GB:
	case PHYCORE_AM68X_RAM_SIZE_2X4GB:
		return ddr_size;
	default:
		printf("WARNING: DDR size %u is not supported, falling back to 4GB\n",
		       ddr_size);
		return PHYCORE_AM68X_RAM_SIZE_2X2GB;
	}
}

static bool phycore_am68x_is_8gb(void)
{
	return phycore_am68x_ddr_size == PHYCORE_AM68X_RAM_SIZE_2X4GB;
}

static void phycore_am68x_init_memory_banks(u64 *start, u64 *size)
{
	start[0] = CFG_SYS_SDRAM_BASE;
	size[0] = PHYCORE_AM68X_DDR_LOW_SIZE;
	start[1] = PHYCORE_AM68X_DDR_HIGH_BASE;
	size[1] = phycore_am68x_is_8gb() ? PHYCORE_AM68X_DDR_HIGH_SIZE_8GB
					 : PHYCORE_AM68X_DDR_HIGH_SIZE_4GB;
}

static int phycore_am68x_update_ddrss_timings(void *fdt)
{
	struct k3_ddrss_msmc_patch msmc = {
		.intrlv_size = PHYCORE_AM68X_DDR_INTRLV_SIZE_8GB,
	};
	struct k3_ddrss_ctrl_patch ctrls[] = {
		{ "memorycontroller@2990000", &phycore_am68x_ddrss0_8gb,
		  PHYCORE_AM68X_DDR_FHS_CNT_8GB },
		{ "memorycontroller@29b0000", &phycore_am68x_ddrss1_8gb,
		  PHYCORE_AM68X_DDR_FHS_CNT_8GB },
	};

	/* The 4GB timings are the DTS defaults, nothing to patch */
	if (!phycore_am68x_is_8gb())
		return 0;

	return fdt_apply_ddrss_timings_patch(fdt, "/bus@100000/bus@30000000/msmc",
					     &msmc, ctrls, ARRAY_SIZE(ctrls));
}

void do_board_detect(void)
{
	void *fdt = (void *)gd->fdt_blob;
	u64 start[CONFIG_NR_DRAM_BANKS];
	u64 size[CONFIG_NR_DRAM_BANKS];
	int ret;

	phycore_am68x_ddr_size = phycore_am68x_detect_ddr_size();

	ret = phycore_am68x_update_ddrss_timings(fdt);
	if (ret) {
		printf("Failed to apply AM68 DDRSS timings patch %d, falling back to 4GB\n",
		       ret);
		phycore_am68x_ddr_size = PHYCORE_AM68X_RAM_SIZE_2X2GB;
	}

	phycore_am68x_init_memory_banks(start, size);

	ret = fdt_fixup_memory_banks(fdt, start, size, CONFIG_NR_DRAM_BANKS);
	if (ret)
		printf("Error fixing up memory node! %d\n", ret);
}
#endif /* CONFIG_K3_DDRSS */

phys_addr_t board_get_usable_ram_top(phys_size_t total_size)
{
#ifdef CONFIG_PHYS_64BIT
	/* Limit RAM used by U-Boot to the DDR low region */
	if (gd->ram_top > 0x100000000)
		return 0x100000000;
#endif

	return gd->ram_top;
}

int dram_init(void)
{
#if defined(CONFIG_K3_DDRSS)
	u64 start[CONFIG_NR_DRAM_BANKS];
	u64 size[CONFIG_NR_DRAM_BANKS];

	phycore_am68x_init_memory_banks(start, size);

	gd->ram_size = size[0];

	return 0;
#else
	s32 ret;

	ret = fdtdec_setup_mem_size_base_lowest();
	if (ret)
		printf("Error setting up mem size and base. %d\n", ret);

	return ret;
#endif
}

int dram_init_banksize(void)
{
#if defined(CONFIG_K3_DDRSS)
	u64 start[CONFIG_NR_DRAM_BANKS];
	u64 size[CONFIG_NR_DRAM_BANKS];

	memset(gd->dram, 0, sizeof(gd->dram[0]) * CONFIG_NR_DRAM_BANKS);

	phycore_am68x_init_memory_banks(start, size);

	gd->dram[0].start = start[0];
	gd->dram[0].size = size[0];
	gd->ram_size = size[0];

	return 0;
#else
	s32 ret;

	ret = fdtdec_setup_memory_banksize();
	if (ret)
		printf("Error setting up memory banksize. %d\n", ret);

	return ret;
#endif
}

#if defined(CONFIG_XPL_BUILD)
void spl_perform_board_fixups(struct spl_image_info *spl_image)
{
	/*
	 * With inline ECC, fixup_ddr_driver_for_ecc() also fixes up the
	 * memory node with the ECC reserved region subtracted, based on
	 * the memory banks of the already patched SPL devicetree.
	 */
	if (IS_ENABLED(CONFIG_K3_DDRSS) && IS_ENABLED(CONFIG_K3_INLINE_ECC)) {
		fixup_ddr_driver_for_ecc(spl_image);
		return;
	}

#if defined(CONFIG_K3_DDRSS)
	{
		u64 start[CONFIG_NR_DRAM_BANKS];
		u64 size[CONFIG_NR_DRAM_BANKS];
		int ret;

		/*
		 * The R5 SPL runs 32 bit, so gd->dram[] can not hold the
		 * second DDR bank above 4GB. Compute the banks directly.
		 */
		phycore_am68x_init_memory_banks(start, size);

		ret = fdt_fixup_memory_banks(spl_image->fdt_addr, start, size,
					     CONFIG_NR_DRAM_BANKS);
		if (ret)
			printf("Error fixing up memory node! %d\n", ret);
		return;
	}
#endif
	fixup_memory_node(spl_image);
}
#endif

#define TPS6594_I2C_WD_ADDR	0x12
#define WD_THR_CFG_REG		0x09
#define WD_EN			BIT(6)

int tps6594_disable_watchdog(void)
{
	struct udevice *i2c_bus, *i2c_dev;
	int ret;
	u8 val;

	ret = uclass_get_device_by_name(UCLASS_I2C, "i2c@40b00000", &i2c_bus);
	if (ret)
		return ret;

	ret = dm_i2c_probe(i2c_bus, TPS6594_I2C_WD_ADDR, 0, &i2c_dev);
	if (ret)
		return ret;

	ret = dm_i2c_reg_read(i2c_dev, WD_THR_CFG_REG);
	if (ret < 0)
		return ret;

	val = (u8)ret;
	val &= ~WD_EN;
	ret = dm_i2c_reg_write(i2c_dev, WD_THR_CFG_REG, val);

	return ret;
}

int board_init(void)
{
	int ret;

	ret = tps6594_disable_watchdog();
	if (ret)
		printf("disabling TPS6594 watchdog failed: %d\n", ret);

	return 0;
}

void spl_board_init(void)
{
	struct udevice *dev;
	int ret;

	if (IS_ENABLED(CONFIG_ESM_K3)) {
		const char * const esms[] = {"esm@700000", "esm@40800000", "esm@42080000"};

		for (int i = 0; i < ARRAY_SIZE(esms); ++i) {
			ret = uclass_get_device_by_name(UCLASS_MISC, esms[i],
							&dev);
			if (ret) {
				printf("MISC init for %s failed: %d\n", esms[i], ret);
				break;
			}
		}
	}

	if (IS_ENABLED(CONFIG_ESM_PMIC) && ret == 0) {
		ret = uclass_get_device_by_driver(UCLASS_MISC,
						  DM_DRIVER_GET(pmic_esm),
						  &dev);
		if (ret)
			printf("ESM PMIC init failed: %d\n", ret);
	}
}
