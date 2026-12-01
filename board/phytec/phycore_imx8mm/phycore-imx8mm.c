// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2019-2020 PHYTEC Messtechnik GmbH
 * Author: Teresa Remmet <t.remmet@phytec.de>
 */

#include <asm/arch/sys_proto.h>
#include <asm/io.h>
#include <asm/mach-imx/boot_mode.h>
#include <env.h>
#include <miiphy.h>
#include <init.h>
#include <linux/string.h>

#include "../common/imx8m_som_detection.h"

#define EEPROM_ADDR		0x51
#define EEPROM_ADDR_FALLBACK	0x59

static int setup_fec(void)
{
	struct iomuxc_gpr_base_regs *gpr =
		(struct iomuxc_gpr_base_regs *)IOMUXC_GPR_BASE_ADDR;

	/* Use 125M anatop REF_CLK1 for ENET1, not from external */
	clrsetbits_le32(&gpr->gpr[1], 0x2000, 0);

	return 0;
}

int board_init(void)
{
	int ret = phytec_eeprom_data_setup_fallback(NULL, 0,
			EEPROM_ADDR, EEPROM_ADDR_FALLBACK);
	if (ret)
		printf("%s: EEPROM data init failed\n", __func__);

	setup_fec();

	return 0;
}

int board_mmc_get_env_dev(int devno)
{
	return devno;
}

static void phytec_set_fit_extensions(void)
{
	char fit_extensions[128] = {};

	if (!phytec_get_imx8m_eth(NULL))
		strlcat(fit_extensions, "#conf-imx8mm-phycore-no-eth.dtbo",
			sizeof(fit_extensions));
	if (!phytec_get_imx8m_spi(NULL))
		strlcat(fit_extensions, "#conf-imx8mm-phycore-no-spiflash.dtbo",
			sizeof(fit_extensions));

	env_set("fit_extensions", fit_extensions);
}

int board_late_init(void)
{
	switch (get_boot_device()) {
	case SD2_BOOT:
		env_set_ulong("mmcdev", 1);
		if (!env_get("boot_targets"))
			env_set("boot_targets", "mmc1 mmc2 ethernet");
		break;
	case MMC3_BOOT:
		env_set_ulong("mmcdev", 2);
		break;
	case USB_BOOT:
		printf("Detect USB boot. Will enter fastboot mode!\n");
		if (!strcmp(env_get("bootcmd"), env_get_default("bootcmd")))
			env_set("bootcmd", "fastboot 0; bootflow scan -lb;");
		break;
	default:
		break;
	}
	phytec_set_fit_extensions();

	return 0;
}

int board_phys_sdram_size(phys_size_t *size)
{
	if (!size)
		return -EINVAL;

	/*
	 * check various RAM sizes (1, 2 and 4 GB) otherwise
	 * return the default of 2GB
	 */
	*size = get_ram_size((void *)PHYS_SDRAM,
			     (long)PHYS_SDRAM_SIZE + PHYS_SDRAM_2_SIZE);
	if (*size == 0)
		*size = SZ_2G;

	return 0;
}
