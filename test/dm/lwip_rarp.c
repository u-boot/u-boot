// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <dm.h>
#include <env.h>
#include <image.h>
#include <mapmem.h>
#include <net.h>
#include <asm/eth.h>
#include <asm/unaligned.h>
#include <dm/test.h>
#include <test/ut.h>
#include "lwip_test.h"

static int rarp_tftp_reply(struct udevice *dev, void *packet, unsigned int len)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	struct ethernet_hdr *eth = packet, *reply;
	struct ip_udp_hdr *ip = (void *)(eth + 1), *rip;
	const u8 data[] = { 0, 3, 0, 1, 'R' }; /* TFTP DATA, block 1 */
	unsigned int ip_len = IP_UDP_HDR_SIZE + sizeof(data);

	if (!sandbox_eth_arp_req_to_reply(dev, packet, len))
		return 0;
	if (len < ETHER_HDR_SIZE + IP_UDP_HDR_SIZE + 2 ||
	    eth->et_protlen != htons(PROT_IP) || ip->ip_p != IPPROTO_UDP ||
	    ip->udp_dst != htons(69) || get_unaligned_be16(ip + 1) != 1)
		return 0;
	if (priv->recv_packets >= PKTBUFSRX)
		return -ENOSPC;
	/* This run uses an explicitly configured server, not the RARP server. */
	if (ip->ip_dst.s_addr != string_to_ip("10.0.0.7").s_addr ||
	    ip->ip_src.s_addr != string_to_ip("10.0.0.18").s_addr)
		return -EINVAL;
	reply = (void *)priv->recv_packet_buffer[priv->recv_packets];
	memcpy(reply->et_dest, eth->et_src, ETH_ALEN);
	memcpy(reply->et_src, priv->fake_host_hwaddr, ETH_ALEN);
	reply->et_protlen = eth->et_protlen;
	rip = (void *)(reply + 1);
	*rip = *ip;
	rip->ip_src = ip->ip_dst;
	rip->ip_dst = ip->ip_src;
	rip->ip_len = htons(ip_len);
	rip->ip_sum = 0;
	rip->ip_sum = compute_ip_checksum(rip, IP_HDR_SIZE);
	rip->udp_src = htons(1234);
	rip->udp_dst = ip->udp_src;
	rip->udp_len = htons(UDP_HDR_SIZE + sizeof(data));
	rip->udp_xsum = 0;
	memcpy(rip + 1, data, sizeof(data));
	priv->recv_packet_length[priv->recv_packets++] = ETHER_HDR_SIZE + ip_len;
	return 0;
}

static int rarp_reply(struct udevice *dev, void *packet, unsigned int len)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	u8 *req = packet;
	const unsigned int h = ETHER_HDR_SIZE;

	if (len < h || get_unaligned_be16(req + 12) != PROT_RARP)
		return rarp_tftp_reply(dev, packet, len);
	if (len != h + 28 || get_unaligned_be16(req + h + 6) != 3 ||
	    memcmp(req + h + 8, req + h + 18, ETH_ALEN))
		return -EINVAL;
	/* The first reply is addressed to another client on the segment. */
	for (int i = 0; i < 2; i++) {
		int idx = priv->recv_packets;
		u8 *out;

		if (idx >= PKTBUFSRX)
			return -ENOSPC;
		out = priv->recv_packet_buffer[idx];
		memcpy(out, req, len);
		memcpy(out, req + ETH_ALEN, ETH_ALEN);
		memcpy(out + ETH_ALEN, priv->fake_host_hwaddr, ETH_ALEN);
		put_unaligned_be16(4, out + h + 6);
		memcpy(out + h + 8, priv->fake_host_hwaddr, ETH_ALEN);
		put_unaligned_be32(0x0a000011, out + h + 14);
		if (!i)
			out[h + 18] ^= 2;
		put_unaligned_be32(i ? 0x0a000012 : 0x0a000063, out + h + 24);
		priv->recv_packet_length[idx] = len;
		priv->recv_packets++;
	}
	return 0;
}

static int rarp_check(struct unit_test_state *uts)
{
	u8 *buf;

	ut_assertok(env_set("ethact", "eth@10002000"));
	ut_assertok(env_set("ethrotate", "no"));
	ut_assertok(env_set("netretry", "no"));
	ut_assertok(env_set("autoload", "no"));
	ut_assertok(env_set("serverip", NULL));
	net_ip.s_addr = 0;
	ut_assertok(run_command("rarpboot", 0));
	ut_asserteq_str("10.0.0.18", env_get("ipaddr"));
	ut_asserteq(string_to_ip("10.0.0.18").s_addr, net_ip.s_addr);
	ut_asserteq_str("10.0.0.17", env_get("serverip"));
	if (IS_ENABLED(CONFIG_CMD_TFTPBOOT)) {
		ut_assertok(env_set("serverip", "10.0.0.7"));
		ut_assertok(env_set("netmask", "255.255.255.0"));
		ut_assertok(env_set("autoload", "yes"));
		ut_assertok(env_set("autostart", "no"));
		ut_assertok(env_set("tftpserverip", NULL));
		ut_assertok(env_set("tftpdstp", NULL));
		ut_assertok(run_command("rarpboot 2100000 boot.img", 0));
		ut_asserteq(1, net_boot_file_size);
		ut_asserteq_str("10.0.0.7", env_get("serverip"));
		buf = map_sysmem(0x2100000, 1);
		ut_asserteq('R', *buf);
		unmap_sysmem(buf);
	}
	return 0;
}

static int dm_test_lwip_rarp(struct unit_test_state *uts)
{
	const char *const vars[] = { "ethact", "ethrotate", "netretry", "autoload",
		"serverip", "serveraddr", "ipaddr", "netmask", "autostart", "tftpserverip",
		"tftpdstp", "filesize", "fileaddr" };
	struct in_addr old_ip = net_ip;
	ulong old_addr = image_load_addr;
	u32 old_size = net_boot_file_size;
	int ret;

	sandbox_eth_set_tx_handler(0, rarp_reply);
	ret = lwip_test_with_env(uts, vars, ARRAY_SIZE(vars), rarp_check);
	sandbox_eth_set_tx_handler(0, NULL);
	net_boot_file_size = old_size;
	image_load_addr = old_addr;
	net_ip = old_ip;
	return ret;
}

DM_TEST(dm_test_lwip_rarp, UTF_SCAN_FDT);
