// SPDX-License-Identifier: GPL-2.0+

#include <dm.h>
#include <net.h>
#include <time.h>
#include <asm/eth.h>
#include <asm/unaligned.h>
#include <dm/test.h>
#include <net/ncsi.h>
#include <net/ncsi-pkt.h>
#include <test/ut.h>
#include "lwip_test.h"

struct ncsi_peer {
	bool ping;
	bool enabled;
	bool early_tx;
	u8 last_id;
};

static int ncsi_test_tx(struct udevice *dev, void *packet, unsigned int len)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	struct ncsi_peer *peer = priv->priv;
	struct ncsi_pkt_hdr hdr;
	int n = priv->recv_packets;
	unsigned int payload = 4;
	u8 *out;

	if (get_unaligned_be16(packet + 2 * ETH_ALEN) != PROT_NCSI) {
		if (!peer->enabled)
			peer->early_tx = true;
		if (!sandbox_eth_ping_req_to_reply(dev, packet, len))
			peer->ping = true;
		else
			sandbox_eth_arp_req_to_reply(dev, packet, len);
		return 0;
	}
	if (!IS_ALIGNED((uintptr_t)packet, PKTALIGN))
		return -EINVAL;
	memcpy(&hdr, packet + ETHER_HDR_SIZE, sizeof(hdr));
	if (hdr.id != (peer->last_id == U8_MAX ? 1 : peer->last_id + 1))
		return -EINVAL;
	peer->last_id = hdr.id;
	/* Only package 0 exists. */
	if (hdr.channel >> 5) {
		timer_test_add_offset(1001);
		return 0;
	}
	if (n >= PKTBUFSRX)
		return -ENOSPC;
	switch (hdr.type) {
	case NCSI_PKT_CMD_GLS:
		payload = 16;
		break;
	case NCSI_PKT_CMD_GVI:
		payload = 40;
		break;
	case NCSI_PKT_CMD_GC:
		payload = 32;
		break;
	case NCSI_PKT_CMD_EC:
		peer->enabled = true;
		break;
	}
	out = priv->recv_packet_buffer[n];
	memset(out, 0, ETHER_HDR_SIZE + sizeof(hdr) + payload + sizeof(u32));
	memcpy(out, packet + ETH_ALEN, ETH_ALEN);
	memcpy(out + ETH_ALEN, priv->fake_host_hwaddr, ETH_ALEN);
	put_unaligned_be16(PROT_NCSI, out + 2 * ETH_ALEN);
	hdr.type += 0x80;
	hdr.length = htons(payload);
	memcpy(out + ETHER_HDR_SIZE, &hdr, sizeof(hdr));
	if (hdr.type == NCSI_PKT_RSP_GLS)
		put_unaligned_be32(1, out + ETHER_HDR_SIZE + sizeof(hdr) + 4);
	if (hdr.type == NCSI_PKT_RSP_GC)
		put_unaligned_be32(BIT(NCSI_PKT_AEN_CR), out + ETHER_HDR_SIZE +
				   offsetof(struct ncsi_rsp_gc_pkt, aen_cap));
	priv->recv_packet_length[n] = ETHER_HDR_SIZE + sizeof(hdr) + payload + sizeof(u32);
	priv->recv_packets++;
	return 0;
}

static int ncsi_run(struct unit_test_state *uts, struct phy_device *phy,
		    struct ncsi_peer *peer)
{
	struct in_addr saved = net_ping_ip;
	int ret;

	ut_assertok(phy_startup(phy));
	net_ping_ip = string_to_ip("192.0.2.2");
	ret = net_loop(PING);
	net_ping_ip = saved;
	ut_assertok(ret);
	ut_assert(peer->ping);
	ut_assert(!peer->early_tx);

	return 0;
}

static int ncsi_check(struct unit_test_state *uts)
{
	struct udevice *old = eth_get_dev(), *dev;
	struct ncsi_peer peer = {};
	struct eth_pdata *pdata;
	struct phy_device *phy;
	phy_interface_t saved;
	int ret;

	ut_assertok(env_set("ethact", "eth@10002000"));
	ut_assertok(env_set("ethrotate", "no"));
	ut_assertok(env_set("netretry", "no"));
	ut_assertok(env_set("ipaddr", "192.0.2.1"));
	ut_assertok(uclass_get_device_by_seq(UCLASS_ETH, 0, &dev));
	phy = phy_device_create(NULL, 0, PHY_NCSI_ID, false);
	ut_assertnonnull(phy);
	pdata = dev_get_plat(dev);
	saved = pdata->phy_interface;
	pdata->phy_interface = PHY_INTERFACE_MODE_NCSI;
	sandbox_eth_set_priv(0, &peer);
	sandbox_eth_set_tx_handler(0, ncsi_test_tx);
	ret = ncsi_run(uts, phy, &peer);
	phy_shutdown(phy);
	free(phy->priv);
	free(phy);
	sandbox_eth_set_tx_handler(0, NULL);
	sandbox_eth_set_priv(0, NULL);
	pdata->phy_interface = saved;
	eth_set_dev(old);

	return ret;
}

static int dm_test_eth_ncsi(struct unit_test_state *uts)
{
	const char *const names[] = { "ethact", "ethrotate", "netretry", "ipaddr" };

	return lwip_test_with_env(uts, names, ARRAY_SIZE(names), ncsi_check);
}

DM_TEST(dm_test_eth_ncsi, UTF_SCAN_FDT);
