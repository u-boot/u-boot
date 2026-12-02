// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <console.h>
#include <env.h>
#include <image.h>
#include <net.h>
#include <time.h>
#include <asm/unaligned.h>
#include <dm/device.h>
#include <lwip/prot/etharp.h>
#include <lwip/prot/iana.h>
#include <lwip-hooks.h>
#include <netif/ethernet.h>

#define RARP_REQUEST	3
#define RARP_REPLY	4
#define RARP_TIMEOUT	5000

struct rarp_result {
	struct netif *netif;
	ip4_addr_t ip;
	ip4_addr_t server;
};

static struct rarp_result *waiting;

int net_lwip_rarp_receive(struct pbuf *p, struct netif *netif)
{
	unsigned int hlen = SIZEOF_ETH_HDR;
	u8 hdr[VLAN_ETH_HLEN];
	struct etharp_hdr arp;
	ip4_addr_t ip, server;
	u16 type;

	if (!waiting || waiting->netif != netif || !ip4_addr_isany_val(waiting->ip) ||
	    pbuf_copy_partial(p, hdr, sizeof(hdr), 0) != sizeof(hdr))
		return ERR_VAL;
	type = get_unaligned_be16(hdr + hlen - 2);
	if (type == PROT_VLAN) {
		hlen += VLAN_HLEN;
		type = get_unaligned_be16(hdr + hlen - 2);
	}
	if (type != PROT_RARP ||
	    pbuf_copy_partial(p, &arp, sizeof(arp), hlen) != sizeof(arp) ||
	    arp.hwtype != htons(LWIP_IANA_HWTYPE_ETHERNET) ||
	    arp.proto != htons(PROT_IP) || arp.hwlen != ETH_ALEN ||
	    arp.protolen != sizeof(ip4_addr_t) || arp.opcode != htons(RARP_REPLY) ||
	    memcmp(arp.dhwaddr.addr, netif->hwaddr, ETH_ALEN))
		return ERR_VAL;

	IPADDR_WORDALIGNED_COPY_TO_IP4_ADDR_T(&ip, &arp.dipaddr);
	IPADDR_WORDALIGNED_COPY_TO_IP4_ADDR_T(&server, &arp.sipaddr);
	if (ip4_addr_isany_val(ip) || ip4_addr_ismulticast(&ip) ||
	    ip.addr == IPADDR_BROADCAST || ip4_addr_isany_val(server) ||
	    ip4_addr_ismulticast(&server) || server.addr == IPADDR_BROADCAST)
		return ERR_VAL;
	waiting->ip = ip;
	waiting->server = server;
	pbuf_free(p);
	return ERR_OK;
}

static int rarp_request(struct netif *netif)
{
	struct etharp_hdr *arp;
	struct pbuf *p;
	err_t ret;

	p = pbuf_alloc(PBUF_LINK, sizeof(*arp), PBUF_RAM);
	if (!p)
		return -ENOMEM;
	arp = p->payload;
	memset(arp, 0, sizeof(*arp));
	arp->hwtype = htons(LWIP_IANA_HWTYPE_ETHERNET);
	arp->proto = htons(PROT_IP);
	arp->hwlen = ETH_ALEN;
	arp->protolen = sizeof(ip4_addr_t);
	arp->opcode = htons(RARP_REQUEST);
	memcpy(arp->shwaddr.addr, netif->hwaddr, ETH_ALEN);
	arp->dhwaddr = arp->shwaddr;
	memset(&arp->dipaddr, 0xff, sizeof(arp->dipaddr));
	ret = ethernet_output(netif, p, &arp->shwaddr, &ethbroadcast, PROT_RARP);
	pbuf_free(p);
	return ret == ERR_OK ? 0 : -EIO;
}

static int rarp_acquire(struct net_lwip_ctx *net, bool keep_server)
{
	struct rarp_result result = { .netif = net->netif };
	char name[sizeof("ipaddr99")] = "ipaddr";
	int idx = dev_seq(net->dev);
	int ret = -ETIMEDOUT;

	if (idx < 0 || idx > 99)
		return -EINVAL;
	waiting = &result;
	for (int i = 0; i < max(1, CONFIG_NET_RETRY_COUNT); i++) {
		unsigned long start = get_timer(0);

		ret = rarp_request(net->netif);
		if (ret)
			break;
		while (get_timer(start) < RARP_TIMEOUT) {
			if (ctrlc()) {
				ret = -EINTR;
				goto out;
			}
			ret = net_lwip_poll();
			if (ret < 0)
				goto out;
			if (!ip4_addr_isany_val(result.ip)) {
				if (idx)
					sprintf(name, "ipaddr%d", idx);
				ret = env_set(name, ip4addr_ntoa(&result.ip));
				if (!ret && !idx)
					net_ip.s_addr = ip4_addr_get_u32(&result.ip);
				if (!ret && !keep_server)
					ret = env_set("serverip", ip4addr_ntoa(&result.server));
				goto out;
			}
		}
		ret = -ETIMEDOUT;
	}
out:
	waiting = NULL;
	return ret;
}

static int do_rarpboot(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	struct net_lwip_ctx net = {};
	const char *autoload;
	bool nfs = false, downloaded = false;
	bool keep_server = string_to_ip(env_get("serverip")).s_addr;
	int ret;

	if (waiting || net_lwip_start(&net, NET_LWIP_ADDR_NONE))
		return CMD_RET_FAILURE;
	net_try_count = 1;
	net_restart_wrap = 0;
	for (;;) {
		ret = rarp_acquire(&net, keep_server);
		if (!ret) {
			autoload = env_get("autoload");
			nfs = autoload && !strcmp(autoload, "NFS");
			if (nfs || env_get_yesno("autoload") == 0)
				break;
			ret = net_lwip_refresh(&net);
			if (ret)
				break;
			if (!IS_ENABLED(CONFIG_CMD_TFTPBOOT)) {
				ret = -EOPNOTSUPP;
				break;
			}
			ret = net_lwip_tftp_download(&net, argc, argv);
			if (ret != -EAGAIN) {
				downloaded = !ret;
				break;
			}
		} else if (ret != -ETIMEDOUT) {
			break;
		}
		ret = net_lwip_restart(&net);
		if (ret)
			break;
	}
	net_lwip_stop(&net);
	if (ret)
		return CMD_RET_FAILURE;
	if (nfs)
		return IS_ENABLED(CONFIG_CMD_NFS) ? do_nfs(cmdtp, flag, argc, argv) :
		       CMD_RET_FAILURE;
	if (downloaded && net_boot_file_size)
		return bootm_maybe_autostart(cmdtp, argv[0]);
	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(rarpboot, 3, 1, do_rarpboot,
	   "boot image via network using RARP/TFTP protocol",
	   "[loadAddress] [[hostIPaddr:]bootfilename]");
