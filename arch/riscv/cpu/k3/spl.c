// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2026 Junhui Liu <junhui.liu@pigmoral.tech>
 */

#include <asm/arch/csr.h>
#include <asm/arch/spl.h>
#include <asm/csr.h>
#include <asm/global_data.h>
#include <dm.h>
#include <ram.h>

#define K3_DRAM_UPPER_LIMIT_ADDR	0x1100000000ULL

DECLARE_GLOBAL_DATA_PTR;

static void setup_dram_pma(void)
{
	csr_write(CSR_X100_PMAADDR8, K3_DRAM_UPPER_LIMIT_ADDR >> 2);
	asm volatile("sfence.vma zero, zero" ::: "memory");
}

int spl_dram_init(void)
{
	struct ram_info info;
	struct udevice *dev;
	int ret;

	ret = uclass_get_device(UCLASS_RAM, 0, &dev);
	if (ret) {
		printf("DRAM init failed: %d\n", ret);
		return ret;
	}

	setup_dram_pma();

	ret = ram_get_info(dev, &info);
	if (ret)
		return ret;

	gd->ram_base = info.base;
	gd->ram_size = info.size;

	return 0;
}

void harts_early_init(void)
{
	csr_set(CSR_X100_CACHE_CTL, CSR_X100_CACHE_CTL_ICACHE_EN |
				    CSR_X100_CACHE_CTL_DCACHE_EN);
	csr_set(CSR_X100_SNOOP_CTL, CSR_X100_SNOOP_CTL_EN);
}
