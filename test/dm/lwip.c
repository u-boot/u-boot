// SPDX-License-Identifier: GPL-2.0+
/* Copyright 2026 James Hilliard <james.hilliard1@gmail.com> */

#include <command.h>
#include <console.h>
#include <dm.h>
#include <env.h>
#include <lwip/pbuf.h>
#include <lwip/udp.h>
#include <lwip/timeouts.h>
#include <mapmem.h>
#include <net.h>
#include <time.h>
#include <asm/eth.h>
#include <asm/unaligned.h>
#include <lwip/etharp.h>
#include <dm/test.h>
#include <linux/kconfig.h>
#include <test/ut.h>
#include "lwip_test.h"

#if CONFIG_IS_ENABLED(PROT_DNS_LWIP)
#include <lwip/dns.h>
#endif
#if CONFIG_IS_ENABLED(PROT_DHCP_LWIP)
#include <lwip/dhcp.h>
#include <lwip/prot/dhcp.h>
#endif
#if CONFIG_IS_ENABLED(WGET)
#include <lwip/apps/http_client.h>
#include <lwip/priv/tcp_priv.h>
#endif
#if CONFIG_IS_ENABLED(WGET_CACERT)
#include <lwip/altcp_tls.h>
#endif

struct lwip_test_eth_hdr {
	u8 dst[ARP_HLEN];
	u8 src[ARP_HLEN];
	__be16 type;
} __packed;

struct lwip_test_recv_ctx {
	unsigned int packets;
	int nested_poll_ret;
};

#if CONFIG_IS_ENABLED(CMD_LINK_LOCAL)
static bool reject_lladdr;

/* Advance protocol timers without waiting for wall-clock time. */
static void linklocal_tick(void *arg)
{
	timer_test_add_offset(100);
	sys_timeout(1, linklocal_tick, arg);
}

static int linklocal_tx(struct udevice *dev, void *packet, unsigned int len)
{
	if (reject_lladdr && !sandbox_eth_arp_req_to_reply(dev, packet, len))
		reject_lladdr = false;

	return 0;
}

static int linklocal_check(struct unit_test_state *uts)
{
	ut_assertok(env_set("ethact", "eth@10002000"));
	ut_assertok(env_set("llipaddr", "169.254.7.8"));
	ut_assertok(run_command("linklocal", 0));
	ut_asserteq_str("169.254.7.8", env_get("ipaddr"));
	ut_asserteq_str("255.255.0.0", env_get("netmask"));
	ut_asserteq_str("0.0.0.0", env_get("gatewayip"));

	reject_lladdr = true;
	ut_assertok(run_command("linklocal", 0));
	ut_assert(!reject_lladdr);
	ut_assert(!strncmp(env_get("ipaddr"), "169.254.", 8));
	ut_assert(strcmp(env_get("ipaddr"), "169.254.7.8"));
	ut_asserteq_str(env_get("ipaddr"), env_get("llipaddr"));
	return 0;
}

static int dm_test_lwip_linklocal(struct unit_test_state *uts)
{
	const char *const vars[] = { "ethact", "llipaddr", "ipaddr", "netmask",
				     "gatewayip" };
	struct in_addr old_ip = net_ip;
	int ret;

	ut_assertok(net_init());
	sandbox_eth_set_tx_handler(0, linklocal_tx);
	reject_lladdr = false;
	sys_timeout(1, linklocal_tick, NULL);
	ret = lwip_test_with_env(uts, vars, ARRAY_SIZE(vars), linklocal_check);
	sys_untimeout(linklocal_tick, NULL);
	sandbox_eth_set_tx_handler(0, NULL);
	net_ip = old_ip;
	return ret;
}

DM_TEST(dm_test_lwip_linklocal, UTF_SCAN_FDT);
#endif

static int dm_test_lwip_decimal(struct unit_test_state *uts)
{
	static const char *const invalid[] = {
		"", "-1", "+1", " 1", "1 ", "1x", "65536", "4294967365",
		"18446744073709551685", "99999999999999999999999999999999999",
	};
	const char *padded = "0000000000000000000000065535";
	unsigned int value = 123;

	for (unsigned int i = 0; i < ARRAY_SIZE(invalid); i++) {
		ut_asserteq(-EINVAL, net_lwip_parse_decimal(invalid[i], strlen(invalid[i]),
							    U16_MAX, &value));
		ut_asserteq(123, value);
	}
	ut_assertok(net_lwip_parse_decimal("0", 1, 0, &value));
	ut_asserteq(0, value);
	ut_asserteq(-EINVAL, net_lwip_parse_decimal("1", 1, 0, &value));
	ut_assertok(net_lwip_parse_decimal(padded, strlen(padded), U16_MAX, &value));
	ut_asserteq(U16_MAX, value);
	ut_assertok(net_lwip_parse_decimal("4294967295/", 10, U32_MAX, &value));
	ut_asserteq(U32_MAX, value);
	ut_asserteq(-EINVAL, net_lwip_parse_decimal("4294967296", 10, U32_MAX, &value));
	return 0;
}
DM_TEST(dm_test_lwip_decimal, 0);

#if CONFIG_IS_ENABLED(KEEP_SERVERADDR) && CONFIG_IS_ENABLED(CMD_PING)
static int lwip_serveraddr_check(struct unit_test_state *uts)
{
	struct eth_sandbox_priv *priv;
	struct udevice *dev;
	u8 mac[ETH_ALEN];

	ut_assertok(env_set("ethact", "eth@10002000"));
	ut_assertok(env_set("ipaddr", "1.1.2.1"));
	ut_assertok(env_set("netmask", "255.255.255.0"));
	ut_assertok(env_set("serverip", "1.1.2.2"));
	ut_assertok(env_set("serveraddr", "02:00:00:00:00:33"));
	ut_assertok(run_command("ping 1.1.2.7", 0));
	ut_asserteq_str("02:00:00:00:00:33", env_get("serveraddr"));
	ut_assertok(run_command("ping 1.1.2.2", 0));
	ut_assertok(uclass_get_device_by_seq(UCLASS_ETH, 0, &dev));
	priv = dev_get_priv(dev);
	ut_assert(eth_env_get_enetaddr("serveraddr", mac));
	ut_asserteq_mem(priv->fake_host_hwaddr, mac, ETH_ALEN);
	return 0;
}

static int dm_test_lwip_serveraddr(struct unit_test_state *uts)
{
	const char *const vars[] = { "ethact", "ipaddr", "netmask", "serverip",
				     "serveraddr" };

	return lwip_test_with_env(uts, vars, ARRAY_SIZE(vars), lwip_serveraddr_check);
}

DM_TEST(dm_test_lwip_serveraddr, UTF_SCAN_FDT);
#endif

#if CONFIG_IS_ENABLED(PROT_DNS_LWIP)
struct lwip_test_dns_ctx {
	unsigned int callbacks;
	bool address_missing;
};

static void lwip_test_dns_found(const char *name, const ip_addr_t *ipaddr,
				void *arg)
{
	struct lwip_test_dns_ctx *ctx = arg;

	ctx->callbacks++;
	ctx->address_missing = !ipaddr;
}
#endif

#if CONFIG_IS_ENABLED(WGET)
struct lwip_test_http_ctx {
	unsigned int callbacks;
	httpc_result_t result;
};

static void lwip_test_http_result(void *arg, httpc_result_t result,
				  u32_t rx_content_len, u32_t server_response,
				  err_t err)
{
	struct lwip_test_http_ctx *ctx = arg;

	ctx->callbacks++;
	ctx->result = result;
}

static err_t lwip_test_http_recv(void *arg, struct altcp_pcb *conn,
				 struct pbuf *p, err_t err)
{
	if (p)
		pbuf_free(p);

	return ERR_OK;
}
#endif

static void lwip_test_udp_recv(void *arg, struct udp_pcb *pcb,
			       struct pbuf *p, const ip_addr_t *addr,
			       u16_t port)
{
	struct lwip_test_recv_ctx *recv_ctx = arg;

	recv_ctx->packets++;
	recv_ctx->nested_poll_ret = net_lwip_poll();
	pbuf_free(p);
}

#if CONFIG_IS_ENABLED(PROT_DHCP_LWIP)
static int lwip_test_dhcp_stop(struct unit_test_state *uts,
			       struct netif *netif)
{
	struct dhcp *dhcp;
	ip4_addr_t address;
	int i;

	ip4addr_aton("1.1.2.5", &address);
	for (i = 0; i < 2; i++) {
		ut_asserteq(ERR_OK, dhcp_start(netif));
		dhcp = netif_dhcp_data(netif);
		ut_assertnonnull(dhcp);
		dhcp->state = DHCP_STATE_BOUND;
		netif_set_ipaddr(netif, &address);
		ut_assert(dhcp_supplied_address(netif));
		dhcp_stop_without_release(netif);
		ut_assert(ip4_addr_cmp(netif_ip4_addr(netif), &address));
		ut_asserteq(0, dhcp->pcb_allocated);
		dhcp_cleanup(netif);
		ut_assertnull(netif_dhcp_data(netif));
		ut_assertok(net_lwip_poll());
	}

	return 0;
}
#endif

static int lwip_test_inject_udp(struct udevice *dev, const char *payload,
				struct in_addr src_ip, u16 src_port,
				u16 dest_port)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	struct eth_pdata *pdata = dev_get_plat(dev);
	struct lwip_test_eth_hdr *eth;
	unsigned int payload_len = strlen(payload);
	unsigned int packet_len;
	struct ip_udp_hdr *ip;

	packet_len = sizeof(*eth) + IP_UDP_HDR_SIZE + payload_len;
	if (priv->recv_packets >= PKTBUFSRX || packet_len > PKTSIZE_ALIGN)
		return -ENOSPC;

	eth = (void *)priv->recv_packet_buffer[priv->recv_packets];
	memcpy(eth->dst, pdata->enetaddr, ARP_HLEN);
	memcpy(eth->src, priv->fake_host_hwaddr, ARP_HLEN);
	eth->type = htons(PROT_IP);

	ip = (void *)(eth + 1);
	memset(ip, 0, IP_UDP_HDR_SIZE);
	ip->ip_hl_v = 0x45;
	ip->ip_len = htons(IP_UDP_HDR_SIZE + payload_len);
	ip->ip_off = htons(IP_FLAGS_DFRAG);
	ip->ip_ttl = 64;
	ip->ip_p = IPPROTO_UDP;
	ip->ip_src = src_ip;
	ip->ip_dst = string_to_ip(env_get("ipaddr"));
	ip->udp_src = htons(src_port);
	ip->udp_dst = htons(dest_port);
	ip->udp_len = htons(UDP_HDR_SIZE + payload_len);
	ip->ip_sum = compute_ip_checksum(ip, IP_HDR_SIZE);
	memcpy(ip + 1, payload, payload_len);

	priv->recv_packet_length[priv->recv_packets] = packet_len;
	priv->recv_packets++;

	return 0;
}

#if CONFIG_IS_ENABLED(PROT_DNS_LWIP)
static int lwip_test_dns_cancel(struct unit_test_state *uts)
{
	struct lwip_test_dns_ctx cancelled = {};
	struct lwip_test_dns_ctx active = {};
	ip_addr_t dns_server;
	ip_addr_t result;
	int ret;
	int i;

	ipaddr_aton("1.1.2.2", &dns_server);
	dns_setserver(0, &dns_server);

	ret = dns_gethostbyname("cancel.test", &result,
				lwip_test_dns_found, &cancelled);
	ut_asserteq(ERR_INPROGRESS, ret);

	/* Start the query so a second request can share it. */
	dns_tmr();
	ut_assertok(net_lwip_poll());
	dns_cancel(lwip_test_dns_found, &cancelled);

	ret = dns_gethostbyname("cancel.test", &result,
				lwip_test_dns_found, &active);
	ut_asserteq(ERR_INPROGRESS, ret);

	for (i = 0; i < 16; i++)
		dns_tmr();

	ut_asserteq(0, cancelled.callbacks);
	ut_asserteq(1, active.callbacks);
	ut_assert(active.address_missing);

	return 0;
}
#endif

#if CONFIG_IS_ENABLED(WGET)
static int lwip_test_http_abort(struct unit_test_state *uts)
{
	struct lwip_test_http_ctx ctx = {};
	httpc_connection_t settings = {
		.result_fn = lwip_test_http_result,
	};
	httpc_state_t *state = NULL;
	ip_addr_t server;
	err_t err;
#if CONFIG_IS_ENABLED(PROT_DNS_LWIP)
	int i;

	err = httpc_get_file_dns("abort-http.test", HTTP_DEFAULT_PORT, "/",
				 &settings, lwip_test_http_recv, &ctx, &state);
	ut_asserteq(ERR_OK, err);
	ut_assertnonnull(state);
	ut_asserteq(ERR_OK, httpc_abort(state));
	ut_asserteq(1, ctx.callbacks);
	ut_asserteq(HTTPC_RESULT_LOCAL_ABORT, ctx.result);

	/* A later DNS timeout must not call into the freed HTTP state. */
	for (i = 0; i < 16; i++)
		dns_tmr();
	ut_asserteq(1, ctx.callbacks);

	ctx = (struct lwip_test_http_ctx){};
	state = NULL;
#endif
	ipaddr_aton("1.1.2.2", &server);
	err = httpc_get_file(&server, HTTP_DEFAULT_PORT, "/", &settings,
			     lwip_test_http_recv, &ctx, &state);
	ut_asserteq(ERR_OK, err);
	ut_assertnonnull(state);
	ut_assertnonnull(tcp_active_pcbs);
	ut_asserteq(SYN_SENT, tcp_active_pcbs->state);
	ut_assertnull(tcp_active_pcbs->next);

	/* An established connection must be removed, not left closing. */
	tcp_active_pcbs->state = ESTABLISHED;
	ut_asserteq(ERR_OK, httpc_abort(state));
	ut_asserteq(1, ctx.callbacks);
	ut_asserteq(HTTPC_RESULT_LOCAL_ABORT, ctx.result);
	ut_assertnull(tcp_active_pcbs);

	return 0;
}
#endif

#if CONFIG_IS_ENABLED(NET_LWIP_VLAN)
struct vlan_wire {
	int vid;
};

static int lwip_vlan_tx(struct udevice *dev, void *packet, unsigned int len)
{
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	struct vlan_wire *wire = priv->priv;
	const u8 *frame = packet;

	if (len >= ETHER_HDR_SIZE &&
	    get_unaligned_be16(frame + 12) == PROT_ARP) {
		wire->vid = -1;
	} else if (len >= VLAN_ETH_HLEN &&
		   get_unaligned_be16(frame + 12) == PROT_VLAN &&
		   get_unaligned_be16(frame + 16) == PROT_ARP)
		wire->vid = get_unaligned_be16(frame + 14) & VLAN_VID_MASK;
	return 0;
}

static int lwip_vlan_check(struct unit_test_state *uts, struct net_lwip_ctx *net,
			   struct net_lwip_ctx *other, struct udp_pcb **pcb)
{
	const int tags[] = { 17, 16, -1 };
	char *const reset_vars[] = { "vlan" };
	struct in_addr host = string_to_ip("1.1.2.2");
	struct eth_sandbox_priv *priv = dev_get_priv(net->dev);
	struct lwip_test_recv_ctx rx = {};
	struct vlan_wire wire = { .vid = -1 };
	ip4_addr_t server;

	sandbox_eth_set_priv(0, &wire);
	sandbox_eth_set_tx_handler(0, lwip_vlan_tx);
	ip4_addr_set_u32(&server, host.s_addr);
	ut_asserteq(ERR_OK, etharp_request(net->netif, &server));
	ut_asserteq(17, wire.vid);

	*pcb = udp_new();
	ut_assertnonnull(*pcb);
	ut_asserteq(ERR_OK, udp_bind(*pcb, IP_ADDR_ANY, 10000));
	udp_recv(*pcb, lwip_test_udp_recv, &rx);
	for (int i = 0; i < ARRAY_SIZE(tags); i++) {
		int idx = priv->recv_packets;
		u8 *frame;

		ut_assertok(lwip_test_inject_udp(net->dev, "test", host, 10001, 10000));
		frame = priv->recv_packet_buffer[idx];
		if (tags[i] >= 0) {
			memmove(frame + 16, frame + 12, priv->recv_packet_length[idx] - 12);
			put_unaligned_be16(PROT_VLAN, frame + 12);
			put_unaligned_be16(tags[i] | (5 << VLAN_PRIO_SHIFT), frame + 14);
			priv->recv_packet_length[idx] += VLAN_HLEN;
		}
		ut_assertok(net_lwip_poll());
		ut_asserteq(1, rx.packets);
	}

	/* A VLAN change cannot reuse state from the attached netif. */
	ut_assertok(env_set("vlan", "31"));
	ut_asserteq(-EBUSY, net_lwip_refresh(net));
	ut_asserteq(-EBUSY, net_lwip_start(other, NET_LWIP_ADDR_ENV_FLEXIBLE));
	wire.vid = -2;
	ut_asserteq(ERR_OK, etharp_request(net->netif, &server));
	ut_asserteq(17, wire.vid);
	{
		int idx = priv->recv_packets;
		u8 *frame;

		ut_assertok(lwip_test_inject_udp(net->dev, "test", host, 10001, 10000));
		frame = priv->recv_packet_buffer[idx];
		memmove(frame + 16, frame + 12,
			priv->recv_packet_length[idx] - 12);
		put_unaligned_be16(PROT_VLAN, frame + 12);
		put_unaligned_be16(17 | (5 << VLAN_PRIO_SHIFT), frame + 14);
		priv->recv_packet_length[idx] += VLAN_HLEN;
		ut_assertok(net_lwip_poll());
		ut_asserteq(2, rx.packets);
	}

	/* A changed native VLAN is not used until the interface is reopened. */
	ut_assertok(env_set("vlan", "17"));
	ut_assertok(env_set("nvlan", "17"));
	ut_asserteq(-EBUSY, net_lwip_refresh(net));

	/* Untagged traffic remains filtered until the interface is reopened. */
	{
		ut_assertok(lwip_test_inject_udp(net->dev, "test", host, 10001, 10000));
		ut_assertok(net_lwip_poll());
		ut_asserteq(2, rx.packets);
	}

	udp_remove(*pcb);
	*pcb = NULL;
	net_lwip_stop(net);
	ut_assertok(net_lwip_start(net, NET_LWIP_ADDR_ENV_STRICT));
	rx = (struct lwip_test_recv_ctx){};
	*pcb = udp_new();
	ut_assertnonnull(*pcb);
	ut_asserteq(ERR_OK, udp_bind(*pcb, IP_ADDR_ANY, 10000));
	udp_recv(*pcb, lwip_test_udp_recv, &rx);
	ut_assertok(lwip_test_inject_udp(net->dev, "test", host, 10001, 10000));
	ut_assertok(net_lwip_poll());
	ut_asserteq(1, rx.packets);

	ut_asserteq(1, env_set_default_vars(ARRAY_SIZE(reset_vars),
					    reset_vars, 0));
	ut_asserteq(-EBUSY, net_lwip_refresh(net));
	wire.vid = -2;
	ut_asserteq(ERR_OK, etharp_request(net->netif, &server));
	ut_asserteq(17, wire.vid);
	udp_remove(*pcb);
	*pcb = NULL;
	net_lwip_stop(net);
	ut_assertok(net_lwip_start(net, NET_LWIP_ADDR_ENV_STRICT));
	wire.vid = -2;
	ut_asserteq(ERR_OK, etharp_request(net->netif, &server));
	ut_asserteq(-1, wire.vid);
	return 0;
}

static int lwip_vlan_run(struct unit_test_state *uts)
{
	struct net_lwip_ctx net = {}, other = {};
	struct udp_pcb *pcb = NULL;
	int ret;

	ut_assertok(env_set("ethact", "eth@10002000"));
	ut_assertok(env_set("ipaddr", "1.1.2.1"));
	ut_assertok(env_set("vlan", "17"));
	ut_assertok(env_set("nvlan", "16"));
	ut_assertok(net_lwip_start(&net, NET_LWIP_ADDR_ENV_STRICT));
	ret = lwip_vlan_check(uts, &net, &other, &pcb);
	if (pcb)
		udp_remove(pcb);
	sandbox_eth_set_tx_handler(0, NULL);
	sandbox_eth_set_priv(0, NULL);
	net_lwip_stop(&other);
	net_lwip_stop(&net);
	return ret;
}

static int dm_test_lwip_vlan(struct unit_test_state *uts)
{
	const char *const vars[] = { "ethact", "ipaddr", "vlan", "nvlan" };

	return lwip_test_with_env(uts, vars, ARRAY_SIZE(vars), lwip_vlan_run);
}

DM_TEST(dm_test_lwip_vlan, UTF_SCAN_FDT);
#endif

static int _dm_test_lwip_runtime(struct unit_test_state *uts,
				 struct net_lwip_ctx *client_a,
				 struct net_lwip_ctx *client_b,
				 struct net_lwip_ctx *no_addr_client,
				 struct udp_pcb **pcb_a,
				 struct udp_pcb **pcb_b)
{
	struct lwip_test_recv_ctx recv_a = {};
	struct lwip_test_recv_ctx recv_b = {};
	struct in_addr host = string_to_ip("1.1.2.2");
	ip4_addr_t expected;

	ut_assertok(env_set("ethact", "eth@10002000"));
	ut_assertok(env_set("ipaddr", "1.1.2.1"));
	ut_assertok(env_set("netmask", "255.255.255.0"));
	ut_assertok(env_set("gatewayip", "1.1.2.254"));

	ut_assertok(net_lwip_start(client_a, NET_LWIP_ADDR_ENV_STRICT));
	ut_assertnonnull(client_a->dev);
	ut_assertnonnull(client_a->netif);
	ut_assert(eth_is_active(client_a->dev));
	ip4addr_aton("1.1.2.1", &expected);
	ut_assert(ip4_addr_cmp(netif_ip4_addr(client_a->netif), &expected));

	ut_assertok(net_lwip_start(client_b, NET_LWIP_ADDR_ENV_FLEXIBLE));
	ut_asserteq_ptr(client_a->dev, client_b->dev);
	ut_asserteq_ptr(client_a->netif, client_b->netif);

	/* Strict clients prevent every change to the shared IPv4 address. */
	ut_assertok(env_set("ipaddr", "1.1.2.3"));
	ut_asserteq(-EBUSY, net_lwip_refresh(client_b));
	ut_asserteq(-EBUSY,
		    net_lwip_start(no_addr_client, NET_LWIP_ADDR_NONE));
	ut_assertnull(no_addr_client->dev);
	ut_assertnull(no_addr_client->netif);
	ip4addr_aton("1.1.2.1", &expected);
	ut_assert(ip4_addr_cmp(netif_ip4_addr(client_a->netif), &expected));

	net_lwip_stop(client_a);
	ut_assertok(net_lwip_refresh(client_b));
	ip4addr_aton("1.1.2.3", &expected);
	ut_assert(ip4_addr_cmp(netif_ip4_addr(client_b->netif), &expected));

	ut_assertok(net_lwip_start(no_addr_client, NET_LWIP_ADDR_NONE));
	ut_assert(ip4_addr_isany_val(*netif_ip4_addr(client_b->netif)));
	ut_asserteq(-EBUSY,
		    net_lwip_start(client_a, NET_LWIP_ADDR_NONE));
	ut_assertnull(client_a->dev);
	ut_assertnull(client_a->netif);
	ut_asserteq(-EBUSY,
		    net_lwip_start(client_a, NET_LWIP_ADDR_ENV_STRICT));
	ut_assertnull(client_a->dev);
	ut_assertnull(client_a->netif);
	ut_assertok(env_set("ipaddr", "1.1.2.4"));
	ut_assertok(net_lwip_refresh(client_b));
	ut_assert(ip4_addr_isany_val(*netif_ip4_addr(client_b->netif)));
#if CONFIG_IS_ENABLED(PROT_DHCP_LWIP)
	ut_assertok(lwip_test_dhcp_stop(uts, no_addr_client->netif));
#endif
	/* The configuration owner can publish its lease before autoload. */
	ut_assertok(net_lwip_refresh(no_addr_client));
	ip4addr_aton("1.1.2.4", &expected);
	ut_assert(ip4_addr_cmp(netif_ip4_addr(client_b->netif), &expected));
	net_lwip_stop(no_addr_client);
	ip4addr_aton("1.1.2.4", &expected);
	ut_assert(ip4_addr_cmp(netif_ip4_addr(client_b->netif), &expected));

	ut_assertok(net_lwip_start(client_a, NET_LWIP_ADDR_ENV_STRICT));
	ut_asserteq_ptr(client_a->dev, client_b->dev);
	ut_asserteq_ptr(client_a->netif, client_b->netif);
#if CONFIG_IS_ENABLED(PROT_DNS_LWIP)
	ut_assertok(lwip_test_dns_cancel(uts));
#endif
#if CONFIG_IS_ENABLED(WGET)
	ut_assertok(lwip_test_http_abort(uts));
#endif
	/* Address changes above can queue gratuitous ARP replies in sandbox. */
	ut_assertok(net_lwip_poll());

	*pcb_a = udp_new();
	ut_assertnonnull(*pcb_a);
	ut_asserteq(ERR_OK, udp_bind(*pcb_a, IP_ADDR_ANY, 10000));
	udp_recv(*pcb_a, lwip_test_udp_recv, &recv_a);
	*pcb_b = udp_new();
	ut_assertnonnull(*pcb_b);
	ut_asserteq(ERR_OK, udp_bind(*pcb_b, IP_ADDR_ANY, 10001));
	udp_recv(*pcb_b, lwip_test_udp_recv, &recv_b);

	ut_assertok(lwip_test_inject_udp(client_a->dev, "one", host,
					 20000, 10000));
	ut_assertok(net_lwip_poll());
	ut_assertok(lwip_test_inject_udp(client_a->dev, "two", host,
					 20001, 10001));
	ut_assertok(net_lwip_poll());
	ut_asserteq(1, recv_a.packets);
	ut_asserteq(1, recv_b.packets);
	ut_asserteq(-EBUSY, recv_a.nested_poll_ret);
	ut_asserteq(-EBUSY, recv_b.nested_poll_ret);

	net_lwip_stop(client_a);
	ut_assertnonnull(client_b->netif);
	ut_assert(eth_is_active(client_b->dev));

	return 0;
}

static int dm_test_lwip_runtime(struct unit_test_state *uts)
{
	struct net_lwip_ctx no_addr_client = {};
	struct net_lwip_ctx client_a = {};
	struct net_lwip_ctx client_b = {};
	struct udp_pcb *pcb_a = NULL;
	struct udp_pcb *pcb_b = NULL;
	struct udevice *dev;
	int ret;

	ret = _dm_test_lwip_runtime(uts, &client_a, &client_b,
				    &no_addr_client, &pcb_a, &pcb_b);

	if (pcb_b)
		udp_remove(pcb_b);
	if (pcb_a)
		udp_remove(pcb_a);
	net_lwip_stop(&no_addr_client);
	net_lwip_stop(&client_a);
	dev = client_b.dev;
	net_lwip_stop(&client_b);

	if (!ret) {
		ut_assert(!eth_is_active(dev));
		ut_asserteq(-ENODEV, net_lwip_poll());
	}

	return ret;
}

DM_TEST(dm_test_lwip_runtime, UTF_SCAN_FDT);

struct lwip_restart_test {
	unsigned int ticks;
	bool cancel;
};

static void lwip_restart_tick(void *arg)
{
	struct lwip_restart_test *test = arg;

	test->ticks++;
	if (test->cancel)
		console_in_puts("\x03");
	timer_test_add_offset(1000);
	sys_timeout(1, lwip_restart_tick, test);
}

static int lwip_restart_check(struct unit_test_state *uts,
			      struct net_lwip_ctx *net,
			      struct lwip_restart_test *test)
{
	struct eth_sandbox_priv *priv;
	unsigned int starts, stops;
	ulong start;
	int ret;

	ut_assertok(env_set("ethact", "eth@10002000"));
	ut_assertok(env_set("ethrotate", "no"));
	ut_assertok(env_set("netretry", "yes"));
	ut_assertok(net_lwip_start(net, NET_LWIP_ADDR_NONE));
	priv = dev_get_priv(net->dev);
	starts = priv->start_count;
	stops = priv->stop_count;
	net_try_count = 1;
	net_restart_wrap = 0;
	ut_assertok(net_lwip_restart(net));
	ut_asserteq(starts + 1, priv->start_count);
	ut_asserteq(stops + 1, priv->stop_count);
	ut_assert(eth_is_active(net->dev));

	/* Exercise the wrap signal without depending on sandbox's NIC count. */
	priv->restart_wrap = true;
	start = get_timer(0);
	sys_timeout(1, lwip_restart_tick, test);
	ret = net_lwip_restart(net);
	priv->restart_wrap = false;
	sys_untimeout(lwip_restart_tick, test);
	ut_assertok(ret);
	ut_assert(get_timer(start) >= 10000);
	ut_assert(test->ticks >= 10);
	ut_asserteq(1, net_restart_wrap);
	ut_asserteq(starts + 2, priv->start_count);
	ut_asserteq(stops + 2, priv->stop_count);

	/* No inherited delay on the next retry; Ctrl-C cancels a new wait. */
	start = get_timer(0);
	ut_assertok(net_lwip_restart(net));
	ut_assert(get_timer(start) < 1000);
	ut_asserteq(0, net_restart_wrap);
	test->cancel = true;
	priv->restart_wrap = true;
	start = get_timer(0);
	sys_timeout(1, lwip_restart_tick, test);
	ret = net_lwip_restart(net);
	priv->restart_wrap = false;
	sys_untimeout(lwip_restart_tick, test);
	ut_asserteq(-EINTR, ret);
	ut_assert(get_timer(start) < 10000);
	ut_asserteq(1, net_restart_wrap);
	ut_asserteq(starts + 4, priv->start_count);
	ut_asserteq(stops + 4, priv->stop_count);
	return 0;
}

static int dm_test_lwip_restart(struct unit_test_state *uts)
{
	const char * const vars[] = { "ethact", "ethrotate", "netretry" };
	struct lwip_restart_test test = {};
	struct net_lwip_ctx net = {};
	char *saved[ARRAY_SIZE(vars)] = {};
	int i, ret = -ENOMEM, ctrlc_state;

	for (i = 0; i < ARRAY_SIZE(vars); i++) {
		const char *value = env_get(vars[i]);

		if (value) {
			saved[i] = strdup(value);
			if (!saved[i])
				goto out;
		}
	}
	ctrlc_state = disable_ctrlc(0);
	ret = lwip_restart_check(uts, &net, &test);
	sys_untimeout(lwip_restart_tick, &test);
	net_lwip_stop(&net);
	clear_ctrlc();
	disable_ctrlc(ctrlc_state);
	net_restart_wrap = 0;
	for (i = 0; i < ARRAY_SIZE(vars); i++)
		if (env_set(vars[i], saved[i]))
			ret = -EINVAL;
out:
	for (i = 0; i < ARRAY_SIZE(vars); i++)
		free(saved[i]);
	return ret;
}

DM_TEST(dm_test_lwip_restart, UTF_SCAN_FDT | UTF_CONSOLE);

#if CONFIG_IS_ENABLED(CMD_WGET) && CONFIG_IS_ENABLED(WGET_CACERT)
static int dm_test_lwip_wget_cacert(struct unit_test_state *uts)
{
	void *buf = map_sysmem(0x20000, 8);

	memset(buf, 0, 8);
	unmap_sysmem(buf);
	ut_asserteq(CMD_RET_FAILURE, run_command("wget cacert 20000 8", 0));
	ut_assert_nextlinen("Could not parse certificates");
	ut_assertnull(cacert);
	ut_asserteq(0, cacert_size);
	ut_assertok(run_command("wget cacert 0 0", 0));
	ut_assert_console_end();
	return 0;
}
DM_TEST(dm_test_lwip_wget_cacert, UTF_SCAN_FDT | UTF_CONSOLE);
#endif
