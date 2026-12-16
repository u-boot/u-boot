/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (C) 2024 PHYTEC Messtechnik GmbH
 * Author: Wadim Egorov <w.egorov@phytec.de>
 */

#include "k3_ddrss_patch.h"

#include <fdt_support.h>
#include <linux/errno.h>

static int fdt_setprop_inplace_idx_u32(void *fdt, int nodeoffset,
				       const char *name, uint32_t idx, u32 val)
{
	val = cpu_to_be32(val);
	return fdt_setprop_inplace_namelen_partial(fdt, nodeoffset, name,
						   strlen(name),
						   idx * sizeof(val), &val,
						   sizeof(val));
}

/*
 * Patch a ti,*-data register array property of one DDR controller node
 * with the given delta.
 *
 * Return: 0 on success, -ENOENT if the property is missing, -EINVAL if a
 * register offset is out of range or a libfdt error code otherwise.
 */
static int fdt_patch_reg_array(void *fdt, int nodeoffset, const char *name,
			       const struct ddr_reg *regs, u32 num)
{
	u32 count, i;
	int len, ret;

	/* Nothing to patch */
	if (!regs || !num)
		return 0;

	if (!fdt_getprop(fdt, nodeoffset, name, &len))
		return -ENOENT;

	count = len / sizeof(u32);
	for (i = 0; i < num; i++) {
		if (regs[i].off >= count)
			return -EINVAL;

		ret = fdt_setprop_inplace_idx_u32(fdt, nodeoffset, name,
						  regs[i].off, regs[i].val);
		if (ret)
			return ret;
	}

	return 0;
}

static int fdt_apply_ddrss_controller_patch(void *fdt, int root_offset,
					    const struct k3_ddrss_ctrl_patch *ctrl)
{
	int ctrl_offset = root_offset;
	int ret;

	if (ctrl->name && *ctrl->name) {
		ctrl_offset = fdt_subnode_offset(fdt, root_offset, ctrl->name);
		if (ctrl_offset < 0)
			return -ENODEV;
	}

	if (ctrl->ddrss) {
		ret = fdt_patch_reg_array(fdt, ctrl_offset, "ti,ctl-data",
					  ctrl->ddrss->ctl_regs,
					  ctrl->ddrss->ctl_regs_num);
		if (ret)
			return ret;

		ret = fdt_patch_reg_array(fdt, ctrl_offset, "ti,pi-data",
					  ctrl->ddrss->pi_regs,
					  ctrl->ddrss->pi_regs_num);
		if (ret)
			return ret;

		ret = fdt_patch_reg_array(fdt, ctrl_offset, "ti,phy-data",
					  ctrl->ddrss->phy_regs,
					  ctrl->ddrss->phy_regs_num);
		if (ret)
			return ret;
	}

	/* ti,ddr-fhs-cnt is a per-controller property */
	if (ctrl->fhs_cnt >= 0)
		return fdt_setprop_inplace_u32(fdt, ctrl_offset, "ti,ddr-fhs-cnt",
					       ctrl->fhs_cnt);

	return 0;
}

int fdt_apply_ddrss_timings_patch(void *fdt, const char *node_path,
				  const struct k3_ddrss_msmc_patch *msmc,
				  const struct k3_ddrss_ctrl_patch *ctrls,
				  int num_ctrls)
{
	int root_offset;
	int ret;
	int i;

	root_offset = fdt_path_offset(fdt, node_path);
	if (root_offset < 0)
		return -ENODEV;

	if (msmc && msmc->intrlv_size >= 0) {
		ret = fdt_setprop_inplace_u32(fdt, root_offset, "intrlv-size",
					      msmc->intrlv_size);
		if (ret)
			return ret;
	}

	for (i = 0; i < num_ctrls; i++) {
		ret = fdt_apply_ddrss_controller_patch(fdt, root_offset,
						       &ctrls[i]);
		if (ret)
			return ret;
	}

	return 0;
}
