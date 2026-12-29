// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (c) Toradex */

#include <init.h>
#include <log.h>
#include <spl.h>
#include <stdio.h>
#include <asm/arch/clock.h>
#include <asm/arch/ddr.h>
#include <asm/arch/mu.h>
#include <asm/arch/sys_proto.h>
#include <asm/arch/trdc.h>
#include <asm/global_data.h>
#include <asm/mach-imx/boot_mode.h>
#include <asm/mach-imx/ele_api.h>
#include <asm/sections.h>
#include <linux/errno.h>
#include <power/pf9453.h>
#include <power/pmic.h>

DECLARE_GLOBAL_DATA_PTR;

int spl_board_boot_device(enum boot_device boot_dev_spl)
{
	return BOOT_DEVICE_BOOTROM;
}

void spl_board_init(void)
{
	int ret;

	ret = ele_start_rng();
	if (ret)
		printf("Fail to start RNG: %d\n", ret);
}

static void spl_dram_init(void)
{
	struct dram_timing_info *ptiming = &dram_timing;

	printf("DDR: %uMTS\n", ptiming->fsp_msg[0].drate);
	ddr_init(ptiming);
}

static int power_init_board(void)
{
	struct udevice *dev;
	int ret;
	unsigned int buck_val;

	ret = pmic_get("pmic@32", &dev);
	if (ret == -ENODEV) {
		puts("No pmic@32\n");
		return 0;
	}
	if (ret != 0)
		return ret;

	if (is_voltage_mode(VOLT_LOW_DRIVE)) {
		buck_val = PF9453_BUCK2OUT_800MV;
		printf("PMIC: Low Drive Voltage Mode\n");
	} else if (is_voltage_mode(VOLT_NOMINAL_DRIVE)) {
		buck_val = PF9453_BUCK2OUT_850MV;
		printf("PMIC: Nominal Voltage Mode\n");
	} else {
		buck_val = PF9453_BUCK2OUT_900MV;
		printf("PMIC: Over Drive Voltage Mode\n");
	}
	pmic_reg_write(dev, PF9453_BUCK2OUT, buck_val);

	pmic_reg_write(dev, PF9453_BUCK2OUT_STBY, PF9453_BUCK2OUT_STBY_650MV);

	pmic_clrsetbits(dev, PF9453_CONFIG1, PF9453_RESETKEY_TIMER_MASK, 0);

	pmic_clrsetbits(dev, PF9453_RESET_CTRL,
			PF9453_PMIC_RESET_WDOG_B_CFG_MASK,
			PF9453_PMIC_RESET_WDOG_B_CFG_COLD);

	return 0;
}

void board_init_f(ulong dummy)
{
	int ret;

	/* Clear the BSS. */
	memset(__bss_start, 0, __bss_end - __bss_start);

	timer_init();

	arch_cpu_init();

	spl_early_init();

	preloader_console_init();

	ret = imx9_probe_mu();
	if (ret)
		printf("Fail to init ELE API\n");

	debug("SOC: 0x%x\n", gd->arch.soc_rev);
	debug("LC: 0x%x\n", gd->arch.lifecycle);

	clock_init_late();

	power_init_board();

	if (!is_voltage_mode(VOLT_LOW_DRIVE))
		set_arm_clk(get_cpu_speed_grade_hz());

	/* Init power of mix */
	soc_power_init();

	/* Setup TRDC for DDR access */
	trdc_init();

	/* DDR initialization */
	spl_dram_init();

	/* Put M33 into CPUWAIT for following kick */
	ret = m33_prepare();
	if (ret)
		printf("Fail to prepare M33\n");

	board_init_r(NULL, 0);
}
