// SPDX-License-Identifier: GPL-2.0-only
/*
 * MMU and caches before U-Boot sets up its final page tables
 */

#include <cpu_func.h>
#include <asm/global_data.h>
#include <asm/arch/misc.h>
#include <linux/sizes.h>

DECLARE_GLOBAL_DATA_PTR;

/* get_page_table_size() for the largest MediaTek mem_map */
#define MTK_EARLY_TLB_SIZE	SZ_32K

void mtk_early_enable_dcache(void)
{
	gd->arch.tlb_addr = CONFIG_MTK_EARLY_TLB_ADDR;
	gd->arch.tlb_size = MTK_EARLY_TLB_SIZE;
	dcache_enable();
}

/*
 * Turn the data cache off and clear tlb_fillptr, so that the next
 * dcache_enable() sets up the page tables reserved by arch_reserve_mmu()
 */
void mtk_early_disable_dcache(void)
{
	dcache_disable();
	gd->arch.tlb_fillptr = 0;
}
