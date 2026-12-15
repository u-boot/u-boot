/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (C) 2026 Junhui Liu <junhui.liu@pigmoral.tech>
 */

#ifndef _ASM_ARCH_K3_CSR_H_
#define _ASM_ARCH_K3_CSR_H_

#include <linux/bitops.h>

#define CSR_X100_CACHE_CTL		0x7c0
#define  CSR_X100_CACHE_CTL_ICACHE_EN	BIT(1)
#define  CSR_X100_CACHE_CTL_DCACHE_EN	BIT(0)

#define CSR_X100_SNOOP_CTL		0x7f0
#define  CSR_X100_SNOOP_CTL_EN		BIT(0)

#define CSR_X100_PMAADDR8		0x7e8

#endif /* _ASM_ARCH_K3_CSR_H_ */
