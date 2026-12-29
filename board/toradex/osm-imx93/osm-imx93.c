// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (c) Toradex */

#include <fdt_support.h>

#include "../common/tdx-common.h"

#if IS_ENABLED(CONFIG_OF_BOARD_SETUP)
int ft_board_setup(void *blob, struct bd_info *bd)
{
	return ft_common_board_setup(blob, bd);
}
#endif
