/* SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (C) 2016 The Android Open Source Project
 */

#ifndef __NET_FASTBOOT_H__
#define __NET_FASTBOOT_H__

/**
 * Wait for incoming UDP fastboot comands.
 */
void fastboot_udp_start_server(void);

/* Transport hooks used by the common UDP protocol engine. */
uchar *fastboot_udp_tx_buffer(void);
void fastboot_udp_output(unsigned int len);

void fastboot_udp_input(uchar *packet, unsigned int len);
void fastboot_udp_init(void);

#endif /* __NET_FASTBOOT_H__ */
