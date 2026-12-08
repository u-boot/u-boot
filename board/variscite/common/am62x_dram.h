/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (C) 2024, Texas Instruments Incorporated - https://www.ti.com/
 * Copyright (C) 2025, Variscite Ltd. - https://www.variscite.com/
 */

#ifndef _AM62X_VAR_DRAM_H_
#define _AM62X_VAR_DRAM_H_

#include <asm/global_data.h>

struct ddr_bank {
	u64 start;
	u64 max_size;
};

int dram_init(void);
int dram_init_banksize(void);

#endif /* _AM62X_VAR_DRAM_H_ */
