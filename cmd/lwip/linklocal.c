// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <console.h>
#include <dm/device.h>
#include <env.h>
#include <net.h>
#include <lwip/autoip.h>
#include <lwip/prot/autoip.h>

static int set_addr_env(const char *name, int seq, const ip4_addr_t *addr)
{
	char key[sizeof("gatewayip99")];

	if (seq) {
		snprintf(key, sizeof(key), "%s%d", name, seq);
		name = key;
	}

	return env_set(name, ip4addr_ntoa(addr));
}

static int do_linklocal(struct cmd_tbl *cmdtp, int flag, int argc,
			char *const argv[])
{
	struct net_lwip_ctx net = {};
	struct autoip client;
	const char *saved;
	ip4_addr_t addr;
	int seq, ret = CMD_RET_FAILURE;

	if (net_lwip_start(&net, NET_LWIP_ADDR_NONE))
		return CMD_RET_FAILURE;
	seq = dev_seq(net.dev);
	if (seq < 0 || seq > 99)
		goto out;

	autoip_set_struct(net.netif, &client);
	saved = env_get("llipaddr");
	if (saved && ip4addr_aton(saved, &addr) &&
	    ntohl(addr.addr) >= AUTOIP_RANGE_START &&
	    ntohl(addr.addr) <= AUTOIP_RANGE_END)
		client.llipaddr = addr;
	if (autoip_start(net.netif) != ERR_OK)
		goto detach;

	while (!autoip_supplied_address(net.netif)) {
		if (ctrlc() || net_lwip_poll() < 0)
			goto stop;
	}

	if (set_addr_env("netmask", seq, netif_ip4_netmask(net.netif)) ||
	    set_addr_env("gatewayip", seq, netif_ip4_gw(net.netif)) ||
	    set_addr_env("ipaddr", seq, &client.llipaddr) ||
	    env_set("llipaddr", ip4addr_ntoa(&client.llipaddr)))
		goto stop;
	if (!seq)
		net_ip.s_addr = client.llipaddr.addr;
	ret = CMD_RET_SUCCESS;
stop:
	autoip_stop(net.netif);
	acd_remove(net.netif, &client.acd);
detach:
	autoip_remove_struct(net.netif);
out:
	net_lwip_stop(&net);
	return ret;
}

U_BOOT_CMD(linklocal, 1, 1, do_linklocal,
	   "acquire a network IP address using the link-local protocol", "");
