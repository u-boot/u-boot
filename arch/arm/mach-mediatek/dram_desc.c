// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2026 BayLibre SAS
 */

#include <fdt_support.h>
#include <fdtdec.h>
#include <stdio.h>
#include <string.h>
#include <asm/u-boot.h>
#include <dm/ofnode.h>
#include <linux/ioport.h>
#include <linux/libfdt.h>

/*
 * Pass the no-map reserved memory regions of the control devicetree on to the
 * OS. Besides the static firmware regions, these can include regions that an
 * earlier boot stage added, at addresses that depend on the DRAM fitted to the
 * board.
 */
int ft_system_setup(void *blob, struct bd_info *bd)
{
	ofnode node, subnode;
	int ret;

	node = ofnode_path("/reserved-memory");
	if (!ofnode_valid(node))
		return 0;

	ofnode_for_each_subnode(subnode, node) {
		struct fdt_memory carveout;
		struct resource res;
		char name[64], *at;

		if (!ofnode_read_bool(subnode, "no-map") ||
		    ofnode_read_resource(subnode, 0, &res))
			continue;

		strlcpy(name, ofnode_get_name(subnode), sizeof(name));
		at = strchr(name, '@');
		if (at)
			*at = '\0';

		carveout.start = res.start;
		carveout.end = res.end;

		ret = fdtdec_add_reserved_memory(blob, name, &carveout, NULL, 0,
						 NULL, FDTDEC_RESERVED_MEMORY_NO_MAP);
		if (ret) {
			printf("Failed to reserve %s at %pa-%pa: %s\n",
			       ofnode_get_name(subnode), &res.start,
			       &res.end, fdt_strerror(ret));
			return ret;
		}
	}

	return 0;
}
