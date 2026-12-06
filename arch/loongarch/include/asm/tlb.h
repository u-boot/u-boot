/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (C) 2026 Yao Zi <me@ziyao.cc>
 */

#ifndef _ASM_LOONGARCH_TLB_H
#define _ASM_LOONGARCH_TLB_H

#include <asm-offsets.h>
#ifndef __ASSEMBLY__
#include <asm/ptrace.h>
#include <linux/linkage.h>
#endif /* !__ASSEMBLY__ */

/* Memory Access Types */
#define MAT_SUC		0x0	/* Strong-ordered Uncached */
#define MAT_CC		0x1	/* Coherent Cached */
#define MAT_WUC		0x2	/* Weakly-ordered Uncached */

#define PAGE_SHIFT	14
#define PAGE_SIZE	(1 << PAGE_SHIFT)

#ifndef __ASSEMBLY__

static inline void tlbclr(void)
{
	__asm__ __volatile__("tlbclr");
}

static inline void tlb_fill(void)
{
	__asm__ __volatile__("tlbfill");
}

asmlinkage void tlb_refill_entry(void);
asmlinkage void do_tlb_refill(struct pt_regs *regs);

#endif /* !__ASSEMBLY__ */
#endif /* _ASM_LOONGARCH_TLB_H */
