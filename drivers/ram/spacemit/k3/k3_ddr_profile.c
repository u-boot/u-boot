// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2025 SpacemiT
 * Copyright (C) 2026 Junhui Liu <junhui.liu@pigmoral.tech>
 */

#include <linux/kernel.h>
#include <linux/string.h>
#include <stdio.h>

#include "k3_ddr.h"

static const struct k3_ddr_profile k3_ddr_profiles[] = {
	{
		.part_number = "MT62F1G32D2DS",
		.part_size_mb = 4096,
		.ranks = 1,
		.device_width = 16,
	},
	{
		.part_number = "MT62F2G32D4DS",
		.part_size_mb = 8192,
		.ranks = 2,
		.device_width = 16,
	},
	{
		.part_number = "RS3G32LG5D8FDB",
		.part_size_mb = 12288,
		.ranks = 2,
		.device_width = 8,
	},
	{
		.part_number = "MT62F4G32D8DV",
		.part_size_mb = 16384,
		.ranks = 2,
		.device_width = 8,
	},
};

const struct k3_ddr_profile *k3_ddr_find_profile(const char *part_number)
{
	int i;

	if (part_number) {
		for (i = 0; i < ARRAY_SIZE(k3_ddr_profiles); i++) {
			const struct k3_ddr_profile *profile = &k3_ddr_profiles[i];

			if (!strcmp(part_number, profile->part_number))
				return profile;
		}
	}

	printf("Warning: DDR part missing or unsupported, using %s\n",
	       k3_ddr_profiles[0].part_number);

	return &k3_ddr_profiles[0];
}
