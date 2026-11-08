/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (C) 2018, Bin Meng <bmeng.cn@gmail.com>
 */

#ifndef _ASM_SYSCON_H
#define _ASM_SYSCON_H

/*
 * System controllers in a RISC-V system. These should only be used for
 * identifying IPI controllers. Other devices should use DM to probe.
 */
enum {
	RISCV_NONE,
	RISCV_SYSCON_ACLINT,	/* Advanced Core Local Interruptor (ACLINT) */
	RISCV_SYSCON_PLICSW,	/* Andes PLICSW */
	RISCV_SYSCON_MIMSIC,	/* M-mode IMSIC on AIA Compatible Machine */
};

#endif /* _ASM_SYSCON_H */
