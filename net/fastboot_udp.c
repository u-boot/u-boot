// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (C) 2016 The Android Open Source Project
 */

#include <net.h>
#include <net/fastboot_udp.h>

static struct in_addr fastboot_remote_ip;
static int fastboot_remote_port;
static int fastboot_our_port;

bool fastboot_udp_output(const u8 *packet, unsigned int len)
{
	memcpy(net_tx_packet + net_eth_hdr_size() + IP_UDP_HDR_SIZE, packet, len);
	return net_send_udp_packet(net_server_ethaddr, fastboot_remote_ip,
				   fastboot_remote_port, fastboot_our_port, len) >= 0;
}

static void fastboot_handler(uchar *packet, unsigned int dport,
			     struct in_addr sip, unsigned int sport,
			     unsigned int len)
{
	if (dport != fastboot_our_port)
		return;

	fastboot_remote_ip = sip;
	fastboot_remote_port = sport;
	fastboot_udp_input(packet, len);
}

void fastboot_udp_start_server(void)
{
	printf("Using %s device\n", eth_get_name());
	printf("Listening for fastboot command on %pI4\n", &net_ip);

	fastboot_our_port = CONFIG_UDP_FUNCTION_FASTBOOT_PORT;
	fastboot_udp_init();
	net_set_udp_handler(fastboot_handler);

	/* zero out server ether in case the server ip has changed */
	memset(net_server_ethaddr, 0, 6);
}
