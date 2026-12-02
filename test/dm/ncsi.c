// SPDX-License-Identifier: GPL-2.0+

#include <dm.h>
#include <net.h>
#include <time.h>
#if CONFIG_IS_ENABLED(NET_LWIP)
#include <console.h>
#include <lwip/timeouts.h>
#endif
#include <asm/eth.h>
#include <asm/unaligned.h>
#include <dm/test.h>
#include <net/ncsi.h>
#include <net/ncsi-pkt.h>
#include <test/ut.h>
#include "lwip_test.h"

struct ncsi_peer {
#if CONFIG_IS_ENABLED(NET_LWIP)
	struct net_lwip_ctx nested;
	int nested_ret;
	bool try_nested;
	bool try_active_nested;
#else
	bool ping;
#endif
	bool drop_enable;
	bool enabled;
	bool early_tx;
	bool cancel_probe;
	bool wrapped;
	u8 last_id;
	u8 drop_ch0_cmd;
	u8 enabled_channel;
};

#if CONFIG_IS_ENABLED(NET_LWIP)
static void ncsi_test_cancel_tick(void *arg);
#endif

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
#if CONFIG_IS_ENABLED(NET_LEGACY)
		if (!sandbox_eth_ping_req_to_reply(dev, packet, len))
			peer->ping = true;
		else
			sandbox_eth_arp_req_to_reply(dev, packet, len);
#endif
		return 0;
	}
	if (!IS_ALIGNED((uintptr_t)packet, PKTALIGN))
		return -EINVAL;
	memcpy(&hdr, packet + ETHER_HDR_SIZE, sizeof(hdr));
	if (hdr.id != (peer->last_id == U8_MAX ? 1 : peer->last_id + 1))
		return -EINVAL;
	if (peer->last_id == U8_MAX)
		peer->wrapped = true;
	peer->last_id = hdr.id;
#if CONFIG_IS_ENABLED(NET_LWIP)
	if (peer->cancel_probe) {
		peer->cancel_probe = false;
		console_in_puts("\x03");
		sys_timeout(1, ncsi_test_cancel_tick, peer);
		return 0;
	}
#endif
	/* Only package 0 exists. */
	if (hdr.channel >> 5 ||
	    (!hdr.channel && peer->drop_ch0_cmd &&
	     hdr.type == peer->drop_ch0_cmd) ||
	    (hdr.type == NCSI_PKT_CMD_EC && peer->drop_enable)) {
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
#if CONFIG_IS_ENABLED(NET_LWIP)
		if (peer->try_nested) {
			peer->try_nested = false;
			peer->nested_ret = net_lwip_start(&peer->nested,
							  NET_LWIP_ADDR_NONE);
		}
#endif
		break;
	case NCSI_PKT_CMD_EC:
		peer->enabled = true;
		peer->enabled_channel = hdr.channel;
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

#if CONFIG_IS_ENABLED(NET_LWIP)
static void ncsi_test_cancel_tick(void *arg)
{
	(void)arg;
	console_in_puts("\x03");
	timer_test_add_offset(1000);
}

static void ncsi_test_free_pkt(struct udevice *dev, int len)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	struct ncsi_peer *peer = priv->priv;

	if (len <= 0 || !peer->try_active_nested || !ncsi_active())
		return;

	peer->try_active_nested = false;
	peer->nested_ret = net_lwip_start(&peer->nested, NET_LWIP_ADDR_NONE);
}

#if CONFIG_IS_ENABLED(CMD_PING)
static int ncsi_test_ping_cancel(struct unit_test_state *uts,
				 struct phy_device *phy, struct ncsi_peer *peer)
{
	struct udevice *dev;
	struct eth_sandbox_priv *priv;
	unsigned int starts;
	int ctrlc_state, ret;
	bool interrupted, rotated;
	unsigned int tries;

	ut_assertok(phy_startup(phy));
	eth_set_current();
	dev = eth_get_dev();
	priv = dev_get_priv(dev);
	starts = priv->start_count;
	ut_assertok(env_set("netretry", "once"));
	ut_assertok(env_set("ethrotate", "yes"));
	peer->cancel_probe = true;
	ctrlc_state = disable_ctrlc(0);
	ret = run_command("ping 192.0.2.2", 0);
	sys_untimeout(ncsi_test_cancel_tick, peer);
	interrupted = had_ctrlc();
	tries = net_try_count;
	rotated = eth_get_dev() != dev;
	clear_ctrlc();
	disable_ctrlc(ctrlc_state);
	peer->cancel_probe = false;
	ut_assertok(env_set("netretry", "no"));
	ut_assertok(env_set("ethrotate", "no"));
	eth_set_dev(dev);

	ut_asserteq(CMD_RET_FAILURE, ret);
	ut_assert(interrupted);
	ut_asserteq(1, tries);
	ut_assert(!rotated);
	ut_asserteq(starts + 1, priv->start_count);

	return 0;
}
#endif

static int ncsi_test_start(struct unit_test_state *uts, struct phy_device *phy,
			   struct ncsi_peer *peer)
{
	struct net_lwip_ctx net = {};
	int ret;

	ut_assertok(phy_startup(phy));
	ret = net_lwip_start(&net, NET_LWIP_ADDR_ENV_STRICT);
	if (net.netif)
		net_lwip_stop(&net);
	ut_asserteq(peer->drop_enable ? -ETIMEDOUT : 0, ret);
	ut_asserteq(!peer->drop_enable, ncsi_active());
	if (!peer->drop_enable) {
		ut_assert(peer->enabled);
		ut_asserteq(peer->drop_ch0_cmd ? 1 : 0, peer->enabled_channel);
	}
	ut_assert(!peer->early_tx);
	ut_assertnull(netif_default);
	return 0;
}

static int ncsi_test_shared(struct unit_test_state *uts, struct phy_device *phy,
			    struct ncsi_peer *peer, struct net_lwip_ctx *held,
			    struct net_lwip_ctx *other)
{
	struct ncsi_aen_cr_pkt event = {
		.aen.common.revision = NCSI_PKT_REVISION,
		.aen.common.type = NCSI_PKT_AEN,
		.aen.common.length = htons(4),
		.aen.type = NCSI_PKT_AEN_CR,
	};
	ip4_addr_t address;
	u8 id;

	peer->drop_enable = false;
	ut_assertok(phy_startup(phy));
	ut_assertok(net_lwip_start(held, NET_LWIP_ADDR_ENV_FLEXIBLE));
	address = *netif_ip4_addr(held->netif);
	ut_assert(!ip4_addr_isany_val(address));

	/* Lose the enable reply while the original client stays attached. */
	peer->enabled = false;
	peer->drop_enable = true;
	peer->try_nested = true;
	ncsi_receive(&event, sizeof(event));
	ut_assert(!ncsi_active());
	ut_asserteq(-ETIMEDOUT, net_lwip_start(other, NET_LWIP_ADDR_NONE));
	ut_assertnull(other->netif);
	ut_asserteq(-EBUSY, peer->nested_ret);
	ut_assertnull(peer->nested.netif);
	ut_asserteq_ptr(netif_default, held->netif);
	ut_assert(ip4_addr_cmp(netif_ip4_addr(held->netif), &address));

	if (CONFIG_IS_ENABLED(CMD_PING)) {
		/* A failed ping attachment must neither stop nor rotate the held MAC. */
		ut_asserteq(CMD_RET_FAILURE, run_command("ping 192.0.2.2", 0));
		ut_assert(eth_is_active(held->dev));
		ut_assertok(env_set("netretry", "once"));
		ut_assertok(env_set("ethrotate", "yes"));
		ut_asserteq(CMD_RET_FAILURE, run_command("ping 192.0.2.2", 0));
		ut_asserteq_ptr(held->dev, eth_get_dev());
		ut_assert(eth_is_active(held->dev));
	}

	peer->drop_enable = false;
	peer->try_active_nested = true;
	ut_assertok(net_lwip_start(other, NET_LWIP_ADDR_ENV_STRICT));
	ut_assert(!peer->try_active_nested);
	ut_asserteq(-EBUSY, peer->nested_ret);
	ut_assertnull(peer->nested.netif);
	ut_assert(ncsi_active());
	ut_assert(ip4_addr_cmp(netif_ip4_addr(held->netif), &address));
	id = peer->last_id;
	ut_assertok(net_lwip_start(&peer->nested, NET_LWIP_ADDR_ENV_FLEXIBLE));
	ut_assert(ncsi_active());
	ut_asserteq_ptr(held->netif, other->netif);
	ut_asserteq_ptr(held->netif, peer->nested.netif);
	ut_asserteq(id, peer->last_id);
	return 0;
}

static int ncsi_run(struct unit_test_state *uts, struct phy_device *phy,
		    struct ncsi_peer *peer)
{
	static const u8 probe_cmds[] = { NCSI_PKT_CMD_GVI, NCSI_PKT_CMD_GC };
	struct net_lwip_ctx held = {}, other = {};
	int i, ret = 0;

	sandbox_eth_set_free_pkt_handler(0, ncsi_test_free_pkt);
#if CONFIG_IS_ENABLED(CMD_PING)
	ret = ncsi_test_ping_cancel(uts, phy, peer);
#endif
	/* Channel 0 reports link up but never completes discovery. */
	for (i = 0; i < ARRAY_SIZE(probe_cmds) && !ret; i++) {
		peer->drop_ch0_cmd = probe_cmds[i];
		peer->enabled = false;
		ret = ncsi_test_start(uts, phy, peer);
	}
	peer->drop_ch0_cmd = 0;
	/* Even one command per setup must wrap by the 256th attempt. */
	for (i = 0; i <= U8_MAX && !peer->wrapped && !ret; i++) {
		peer->enabled = false;
		ret = ncsi_test_start(uts, phy, peer);
	}
	if (!ret && peer->wrapped) {
		peer->enabled = false;
		peer->drop_enable = true;
		ret = ncsi_test_start(uts, phy, peer);
	}
	if (!ret)
		ret = ncsi_test_shared(uts, phy, peer, &held, &other);
	net_lwip_stop(&peer->nested);
	net_lwip_stop(&other);
	net_lwip_stop(&held);
	sandbox_eth_set_free_pkt_handler(0, NULL);
	if (ret)
		return ret;
	ut_assert(peer->wrapped);

	return 0;
}
#else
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
#endif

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
