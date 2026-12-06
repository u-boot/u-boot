/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * TLB Refill Exception entry for LoongArch CPU
 *
 * Copyright (C) 2026 Jiaxun Yang <jiaxun.yang@flygoat.com>
 */

#include <linux/linkage.h>
#include <asm/asm.h>
#include <asm/loongarch.h>
#include <asm/stackframe.h>

.align 12
ENTRY(tlb_refill_entry)
	csrwr		t0, LOONGARCH_CSR_TLBRSAVE
	SAVE_SOME
	csrrd		t0, LOONGARCH_CSR_TLBRSAVE
	SAVE_TEMP
	SAVE_STATIC

	move		a0, sp
	la.pcrel	t0, do_tlb_refill
	jirl		ra, t0, 0

	RESTORE_ALL_AND_RET
ENDPROC(tlb_refill_entry)
