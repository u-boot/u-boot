// SPDX-License-Identifier: GPL-2.0+
/*
 * Board specific initialization for AM62Px platforms
 *
 * Copyright (C) 2023 Texas Instruments Incorporated - https://www.ti.com/
 *
 */

#include <asm/arch/hardware.h>
#include <asm/arch/k3-ddr.h>
#include <asm/io.h>
#include <cpu_func.h>
#include <dm/uclass.h>
#include <env.h>
#include <fdt_support.h>
#include <image.h>
#include <spl.h>

#include "../common/am62x_dram.h"
#include "../common/am62x_eeprom.h"
#include "../common/am62x_mmc.h"

DECLARE_GLOBAL_DATA_PTR;

int board_init(void)
{
	return 0;
}

int board_fit_config_name_match(const char *name)
{
	return k3_fit_config_match_security_state(name);
}

#if IS_ENABLED(CONFIG_BOARD_LATE_INIT)
int board_late_init(void)
{
	struct var_eeprom *ep = VAR_EEPROM_DATA;
	char sdram_size_str[5];

	env_set("board_name", "VAR-SOM-AM62P");

	if (read_eeprom_header())
		return -EIO;

	var_eeprom_print_prod_info(ep);

	snprintf(sdram_size_str, 5, "%d",
		 (int)(gd->ram_size / 1024 / 1024));
	env_set("sdram_size", sdram_size_str);

#ifdef CONFIG_MMC
	/* set mmcblk variable to set boot medium */
	board_late_mmc_env_init();
#endif

	return 0;
}
#endif

#if defined(CONFIG_XPL_BUILD)
void spl_perform_board_fixups(struct spl_image_info *spl_image)
{
	if (IS_ENABLED(CONFIG_K3_DDRSS)) {
		if (IS_ENABLED(CONFIG_K3_INLINE_ECC))
			fixup_ddr_driver_for_ecc(spl_image);
	} else {
		fixup_memory_node(spl_image);
	}
}
#endif

#if IS_ENABLED(CONFIG_SPL_BOARD_INIT)
void spl_board_init(void)
{
#ifndef CONFIG_CPU_V7R
	/* Save boot_device for U-Boot */
	int *boot_device = (int *)VAR_SCRATCH_BOOT_DEVICE;
	*boot_device = spl_boot_device();
#endif

	enable_caches();

	/* Init DRAM size for R5/A53 SPL */
	dram_init_banksize();
}
#endif
