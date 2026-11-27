// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright 2026 Google LLC
 */

#include <init.h>
#include <asm/armv8/mmu.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include <linux/bitops.h>

DECLARE_GLOBAL_DATA_PTR;

#define LGA_WDT1_BASE		0x200c5000
#define LGA_WDT_CONTROL		0x08
#define LGA_WDT_CONTROL_ENABLE	BIT(0)
#define LGA_WDT_KEY		0x10
#define LGA_WDT_KEY_UNLOCK	0x00c0ffee

#define LGA_SDRAM_BASE		0x80000000UL
#define LGA_SDRAM_SIZE		0x80000000UL
#define LGA_BL33_RAM_TOP	0xbe000000UL

static struct mm_region lga_mem_map[] = {
	{
		.virt = 0x00000000UL,
		.phys = 0x00000000UL,
		.size = 0x80000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN,
	}, {
		.virt = LGA_SDRAM_BASE,
		.phys = LGA_SDRAM_BASE,
		.size = LGA_SDRAM_SIZE,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) |
			 PTE_BLOCK_INNER_SHARE,
	}, {
		0,
	}
};

struct mm_region *mem_map = lga_mem_map;

int dram_init(void)
{
	gd->ram_base = LGA_SDRAM_BASE;
	gd->ram_size = LGA_SDRAM_SIZE;

	return 0;
}

phys_addr_t board_get_usable_ram_top(phys_size_t total_size)
{
	return LGA_BL33_RAM_TOP;
}

int board_init(void)
{
	writel(LGA_WDT_KEY_UNLOCK, LGA_WDT1_BASE + LGA_WDT_KEY);
	clrbits_le32(LGA_WDT1_BASE + LGA_WDT_CONTROL, LGA_WDT_CONTROL_ENABLE);
	writel(0, LGA_WDT1_BASE + LGA_WDT_KEY);

	return 0;
}
