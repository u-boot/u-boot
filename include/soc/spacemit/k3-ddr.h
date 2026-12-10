/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Junhui Liu <junhui.liu@pigmoral.tech> */

#ifndef _SOC_SPACEMIT_K3_DDR_H_
#define _SOC_SPACEMIT_K3_DDR_H_

#define K3_DDR_PART_NUMBER_LEN	32

struct k3_ddr_plat {
	char part_number[K3_DDR_PART_NUMBER_LEN];
};

#endif /* _SOC_SPACEMIT_K3_DDR_H_ */
