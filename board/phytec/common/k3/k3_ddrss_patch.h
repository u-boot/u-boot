/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (C) 2024 PHYTEC Messtechnik GmbH
 * Author: Wadim Egorov <w.egorov@phytec.de>
 */

#ifndef K3_DDRSS_PATCH
#define K3_DDRSS_PATCH

#include <linux/types.h>

struct ddr_reg {
	u32 off;
	u32 val;
};

struct ddrss {
	struct ddr_reg *ctl_regs;
	u32 ctl_regs_num;
	struct ddr_reg *pi_regs;
	u32 pi_regs_num;
	struct ddr_reg *phy_regs;
	u32 phy_regs_num;
};

/**
 * struct k3_ddrss_ctrl_patch - Timing delta for one DDR memory controller
 *
 * @name:	Name of the controller subnode below the node passed to
 *		fdt_apply_ddrss_timings_patch(). NULL or an empty string
 *		patches that node itself, covering SoCs with a single flat
 *		DDR controller node (e.g. AM62x, memorycontroller@f300000).
 * @ddrss:	Register deltas for ti,ctl-data, ti,pi-data and ti,phy-data.
 *		NULL leaves the register arrays untouched.
 * @fhs_cnt:	New value for ti,ddr-fhs-cnt. A negative value leaves the
 *		property untouched.
 */
struct k3_ddrss_ctrl_patch {
	const char *name;
	struct ddrss *ddrss;
	s32 fhs_cnt;
};

/**
 * struct k3_ddrss_msmc_patch - Timing delta for the MSMC node
 *
 * Only used on SoCs with multiple DDR controllers below an MSMC node
 * (e.g. J721S2).
 *
 * @intrlv_size:	New value for intrlv-size. A negative value leaves the
 *			property untouched.
 */
struct k3_ddrss_msmc_patch {
	s32 intrlv_size;
};

/**
 * fdt_apply_ddrss_timings_patch() - Patch DDR timings in the devicetree
 *
 * Apply register and property deltas to the DDR controller node(s) prior to
 * probing the DDRSS driver. The properties are patched in place, so their
 * sizes must not change.
 *
 * @fdt:	Pointer to the devicetree blob
 * @node_path:	Path of the DDR controller node (single controller SoCs) or
 *		of the parent node holding the controller subnodes (e.g. the
 *		MSMC node on J721S2)
 * @msmc:	Delta for the parent node, may be NULL
 * @ctrls:	Array of per-controller deltas
 * @num_ctrls:	Number of entries in @ctrls
 *
 * Return: 0 on success, -ENODEV if @node_path or a controller subnode is
 * not found, -ENOENT if a ti,*-data property is missing, -EINVAL if a
 * register offset exceeds the size of its property or a libfdt error code
 * otherwise.
 */
int fdt_apply_ddrss_timings_patch(void *fdt, const char *node_path,
				  const struct k3_ddrss_msmc_patch *msmc,
				  const struct k3_ddrss_ctrl_patch *ctrls,
				  int num_ctrls);

#endif /* K3_DDRSS_PATCH */
