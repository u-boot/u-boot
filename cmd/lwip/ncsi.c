// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <net.h>
#include <net/ncsi.h>

static int do_ncsi(struct cmd_tbl *cmdtp, int flag, int argc,
		   char *const argv[])
{
	struct net_lwip_ctx ctx = {};
	int ret;

	ret = net_lwip_start(&ctx, NET_LWIP_ADDR_ENV_FLEXIBLE);
	if (ret)
		return CMD_RET_FAILURE;

	ret = !phy_interface_is_ncsi() || !ncsi_active();
	net_lwip_stop(&ctx);

	return ret ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
}

U_BOOT_CMD(ncsi, 1, 1, do_ncsi, "configure the NC-SI interface", "");
