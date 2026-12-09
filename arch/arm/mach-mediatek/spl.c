// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2018 MediaTek Inc.
 * Author: Ryder Lee <ryder.lee@mediatek.com>
 */

#include <bloblist.h>
#include <clk.h>
#include <cpu_func.h>
#include <errno.h>
#include <hang.h>
#include <init.h>
#include <spl.h>
#include <stdio.h>
#include <asm/global_data.h>
#include <asm/arch/misc.h>
#include <asm/u-boot-arm.h>

DECLARE_GLOBAL_DATA_PTR;

__weak int mtk_soc_early_init(void)
{
	return 0;
}

/*
 * The boot stage that initializes the DRAM describes the DRAM size and the
 * memory reserved for the DRAM controller with a devicetree overlay in a
 * transfer list. The devicetree cannot describe them, so do not boot without
 * the overlay.
 */
static int mtk_dram_desc_check(void)
{
	if (!(gd->flags & GD_FLG_BLOBLIST_HANDOFF) ||
	    !bloblist_find(BLOBLISTT_FDT_OVERLAY, 0)) {
		printf("No DRAM description from the previous boot stage\n");
		return -ENOENT;
	}

	return 0;
}

void board_init_f(ulong dummy)
{
	int ret;

	if (CONFIG_IS_ENABLED(MTK_EARLY_DCACHE)) {
		/* SPL skips arch_cpu_init(), which enables the I-cache */
		icache_enable();
		mtk_early_enable_dcache();
	}

	ret = spl_early_init();
	if (ret)
		hang();

	/* enable console uart printing */
	preloader_console_init();

	/* soc early initialization */
	ret = mtk_soc_early_init();
	if (ret)
		hang();

	if (IS_ENABLED(CONFIG_MTK_DRAM_DESC_HANDOFF) && mtk_dram_desc_check())
		hang();
}

void spl_board_prepare_for_boot(void)
{
	if (CONFIG_IS_ENABLED(MTK_EARLY_DCACHE))
		cleanup_before_linux();
}

u32 spl_boot_device(void)
{
	if (IS_ENABLED(CONFIG_MTK_BROM_DOWNLOAD_AGENT_FASTBOOT))
		return BOOT_DEVICE_RAM;

	if (CONFIG_IS_ENABLED(SPI))
		return BOOT_DEVICE_SPI;
	if (CONFIG_IS_ENABLED(MMC))
		return BOOT_DEVICE_MMC1;
	if (CONFIG_IS_ENABLED(NAND_SUPPORT))
		return BOOT_DEVICE_NAND;
	if (CONFIG_IS_ENABLED(NOR_SUPPORT))
		return BOOT_DEVICE_NOR;

	return BOOT_DEVICE_NONE;
}
