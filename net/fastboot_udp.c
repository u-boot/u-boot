// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (C) 2016 The Android Open Source Project
 */

#include <net.h>
#include <fastboot.h>
#include <net/fastboot_udp.h>

struct fastboot_peer {
	struct in_addr ip;
	u16 port;
	u8 mac[ETH_ALEN];
};

static struct fastboot_peer client;

static void fastboot_udp_receive(void)
{
	eth_rx();
}

static bool fastboot_udp_output(void *dest, const u8 *packet, unsigned int len)
{
	struct fastboot_peer *peer = dest;
	int ret;

	memcpy(net_tx_packet + net_eth_hdr_size() + IP_UDP_HDR_SIZE, packet, len);
	ret = net_send_udp_packet(peer->mac, peer->ip, peer->port,
				  CONFIG_UDP_FUNCTION_FASTBOOT_PORT, len);
	/* Legacy Ethernet drivers may return the transmitted byte count. */
	return ret >= 0;
}

static void fastboot_handler(uchar *packet, unsigned int dport,
			     struct in_addr sip, unsigned int sport,
			     unsigned int len)
{
	const struct ethernet_hdr *eth = (const void *)net_rx_packet;
	struct fastboot_peer sender = { .ip = sip, .port = sport };
	bool same_peer = sip.s_addr == client.ip.s_addr && sport == client.port;

	if (dport != CONFIG_UDP_FUNCTION_FASTBOOT_PORT || !is_valid_ethaddr(eth->et_src))
		return;

	memcpy(sender.mac, eth->et_src, ETH_ALEN);
	if (fastboot_udp_input(packet, len, &sender, same_peer))
		client = sender;
}

void fastboot_udp_start_server(void)
{
	printf("Using %s device\n", eth_get_name());
	printf("Listening for fastboot command on %pI4\n", &net_ip);

	fastboot_udp_init(&client, fastboot_udp_output, fastboot_udp_receive);
	net_set_udp_handler(fastboot_handler);
}

void fastboot_udp_poll(void)
{
	int command = fastboot_udp_run_pending();

	if (fastboot_is_boot_command(command))
		fastboot_handle_boot(command, true);
}
