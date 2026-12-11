/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Based on arch/mips/include/asm/spl.h.
 *
 * (C) Copyright 2012
 * Texas Instruments, <www.ti.com>
 */
#ifndef _ASM_RISCV_SPL_H_
#define _ASM_RISCV_SPL_H_

#include <asm-generic/spl.h>

/**
 * spl_board_init_f() - initialize board in the SPL phase
 *
 * Return: 0 if succeeded, -ve on error
 */
int spl_board_init_f(void);

#endif
