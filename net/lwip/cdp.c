// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <console.h>
#include <env.h>
#include <memalign.h>
#include <net.h>
#include <time.h>
#include <dm/device.h>
#include "../cdp.h"

static struct netif *listening;
static struct cdp_vlans vlans;
static bool received;

void net_lwip_cdp_receive(struct netif *netif, const u8 *frame, unsigned int len)
{
	if (listening == netif && cdp_parse_frame(frame, len, &vlans))
		received = true;
}

static int cdp_listen(struct net_lwip_ctx *net)
{
	ALLOC_CACHE_ALIGN_BUFFER(uchar, frame, PKTSIZE_ALIGN);
	const struct eth_ops *ops = eth_get_ops(net->dev);
	int ret, len;

	if (ops->mcast) {
		ret = ops->mcast(net->dev, net_cdp_ethaddr, true);
		if (ret)
			return ret;
	}
	listening = net->netif;
	received = false;
	len = cdp_build_trigger(frame, net->netif->hwaddr);
	for (int i = 0; i < 3; i++) {
		unsigned long start = get_timer(0);

		/* CDP must discover VLANs before ordinary traffic is tagged. */
		ret = eth_send(frame, len);
		if (ret < 0)
			break;
		while (get_timer(start) < CDP_TIMEOUT) {
			if (ctrlc()) {
				ret = -EINTR;
				goto done;
			}
			ret = net_lwip_poll();
			if (ret < 0)
				goto done;
			if (received) {
				ret = 0;
				goto done;
			}
		}
		ret = -ETIMEDOUT;
	}
done:
	listening = NULL;
	if (ops->mcast) {
		int leave = ops->mcast(net->dev, net_cdp_ethaddr, false);

		if (!ret)
			ret = leave;
	}
	return ret;
}

static int cdp_set_vlan(const char *name, const char *kind, int id)
{
	if (id < 0)
		return 0;
	printf("CDP offered %s VLAN %d\n", kind, id);
	return id == VLAN_VID_MASK ? env_set(name, NULL) : env_set_ulong(name, id);
}

static int do_cdp(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	struct net_lwip_ctx net = {};
	int ret;

	if (listening || net_lwip_start(&net, NET_LWIP_ADDR_ENV_FLEXIBLE))
		return CMD_RET_FAILURE;
	net_try_count = 1;
	net_restart_wrap = 0;
	while ((ret = cdp_listen(&net)) == -ETIMEDOUT) {
		ret = net_lwip_restart(&net);
		if (ret)
			break;
	}
	net_lwip_stop(&net);
	if (ret || cdp_set_vlan("vlan", "appliance", vlans.appliance) ||
	    cdp_set_vlan("nvlan", "native", vlans.native))
		return CMD_RET_FAILURE;
	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(cdp, 1, 1, do_cdp, "Perform CDP network configuration", "");
