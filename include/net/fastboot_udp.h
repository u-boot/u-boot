/* SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (C) 2016 The Android Open Source Project
 */

#ifndef __NET_FASTBOOT_H__
#define __NET_FASTBOOT_H__

#include <stdbool.h>
#include <linux/types.h>

/**
 * Wait for incoming UDP fastboot comands.
 */
void fastboot_udp_start_server(void);

/**
 * fastboot_udp_output() - Send a complete Fastboot UDP packet
 *
 * @packet: Packet bytes, including the UDP Fastboot header
 * @len: Packet length
 * Return: true if the packet was accepted by the transport
 */
bool fastboot_udp_output(const u8 *packet, unsigned int len);

/**
 * fastboot_udp_input() - Process a received Fastboot UDP packet
 *
 * @packet: Packet bytes, including the UDP Fastboot header
 * @len: Packet length
 */
void fastboot_udp_input(uchar *packet, unsigned int len);

/**
 * fastboot_udp_init() - Initialize Fastboot UDP protocol state
 */
void fastboot_udp_init(void);

#endif /* __NET_FASTBOOT_H__ */
