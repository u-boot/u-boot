/* SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (C) 2016 The Android Open Source Project
 */

#ifndef __NET_FASTBOOT_H__
#define __NET_FASTBOOT_H__

#include <stdbool.h>
#include <linux/types.h>

#define FASTBOOT_UDP_PACKET_SIZE	1024
#define FASTBOOT_UDP_HEADER_SIZE	4

typedef bool (*fastboot_udp_output_fn)(void *peer, const u8 *packet, unsigned int len);

/**
 * Wait for incoming UDP Fastboot commands.
 */
void fastboot_udp_start_server(void);

/**
 * fastboot_udp_init() - Start a UDP server
 * @peer: Transport-owned address of the active client, valid until server exit
 * @output: Send a packet to the supplied address; return true on acceptance
 * @poll: Process incoming packets between storage operations, or NULL
 */
void fastboot_udp_init(void *peer, fastboot_udp_output_fn output, void (*poll)(void));

/**
 * fastboot_udp_input() - Process a received Fastboot UDP packet
 *
 * @packet: Packet bytes, including the UDP Fastboot header
 * @len: Packet length
 * @sender: Transport address of this packet's sender
 * @same_peer: Sender has the active client's address and UDP port
 * Return: true if a new Init was accepted. The transport must then copy
 * the sender into the active client address supplied to fastboot_udp_init().
 */
bool fastboot_udp_input(const u8 *packet, unsigned int len, void *sender, bool same_peer);

/**
 * fastboot_udp_run_pending() - Run a Fastboot command staged by input
 *
 * Return: Boot action once its final OKAY is accepted, or -1
 */
int fastboot_udp_run_pending(void);

/**
 * fastboot_udp_poll() - Run any command staged by the legacy UDP handler
 */
void fastboot_udp_poll(void);

/**
 * fastboot_udp_run() - Run the UDP Fastboot server using lwIP
 *
 * Return: 0 after a boot, continue or reboot command, or a negative error code
 */
int fastboot_udp_run(void);

#endif /* __NET_FASTBOOT_H__ */
