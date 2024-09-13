// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2021 Collabora Ltd.
 */

#include <asm/arch/sys_proto.h>
#include <env.h>
#include <fdt_simplefb.h>
#include <fdt_support.h>

int board_late_init(void)
{
	if (is_usb_boot()) {
		env_set("bootcmd", "run bootcmd_mfg");
		env_set("bootdelay", "0");
	}

	return 0;
}

static void smm_s2_setup_simplefb(void *blob)
{
#define DT_BLK_CTRL_NODE_PATH "/soc@0/bus@32c00000/blk-ctrl@32e28000"
#define DT_GPC_NODE_PATH "/soc@0/bus@30000000/gpc@303a0000"
#define DT_LCDIF_NODE_PATH "/soc@0/bus@32c00000/lcdif@32e00000"

	struct dt_addprop {
		const char *node;
		const char *prop;
		const u32 *val;
		int len;
	} dt_addprops[] = {
		{"/regulator-3v3-O2", "regulator-boot-on", NULL, 0},
		{"/regulator-3v3-O3", "regulator-boot-on", NULL, 0},
	};
	const char *dt_delprops[][2] = {
		{DT_BLK_CTRL_NODE_PATH, "assigned-clock-rates"},
		/* pgc_dispmix */
		{DT_GPC_NODE_PATH "/pgc/power-domain@3", "assigned-clock-rates"},
		{DT_LCDIF_NODE_PATH, "assigned-clock-rates"},
	};
	int i, ret, offset;

	ret = fdt_simplefb_enable_and_mem_rsv(blob);
	if (ret) {
		printf("Failed to enable framebuffer DTS node\n");
		return;
	}

	for (i = 0; i < ARRAY_SIZE(dt_addprops); i++) {
		const char *node = dt_addprops[i].node;
		const char *prop = dt_addprops[i].prop;
		const void *val = dt_addprops[i].val;
		const int len = dt_addprops[i].len;

		ret = fdt_find_and_setprop(blob, node, prop, val, len, 1);
		if (ret < 0)
			printf("Failed to add property %s:%s, err=%s\n", node, prop,
			       fdt_strerror(ret));
		else
			debug("Add property %s:%s\n", node, prop);
	}

	for (i = 0; i < ARRAY_SIZE(dt_delprops); i++) {
		const char *node = dt_delprops[i][0];
		const char *prop = dt_delprops[i][1];

		offset = fdt_path_offset(blob, node);
		if (offset < 0) {
			printf("Missing node %s\n", node);
			continue;
		}

		ret = fdt_delprop(blob, offset, prop);
		if (ret < 0)
			printf("Failed to delete property %s:%s\n", node, prop);
		else
			debug("Delete property %s:%s\n", node, prop);
	}
}

int ft_board_setup(void *blob, struct bd_info *bd)
{
	if (IS_ENABLED(CONFIG_OF_LIBFDT) && IS_ENABLED(CONFIG_FDT_SIMPLEFB) &&
	    IS_ENABLED(CONFIG_VIDEO))
		smm_s2_setup_simplefb(blob);

	return 0;
}
