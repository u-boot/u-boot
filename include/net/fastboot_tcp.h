/* SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (C) 2023 The Android Open Source Project
 */

#ifndef __NET_FASTBOOT_TCP_H__
#define __NET_FASTBOOT_TCP_H__

#define FASTBOOT_TCP_PORT	5554

/**
 * Wait for incoming TCP Fastboot commands.
 */
void fastboot_tcp_start_server(void);

/**
 * fastboot_tcp_run() - Run the TCP Fastboot server using lwIP
 *
 * Return: 0 when the server exits for a boot, continue, or reboot command, or
 * a negative error code
 */
int fastboot_tcp_run(void);

#endif /* __NET_FASTBOOT_TCP_H__ */
