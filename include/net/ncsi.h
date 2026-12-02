/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * NC-SI PHY
 *
 * Copyright (C) 2019, IBM Corporation.
 */

#include <phy.h>

bool ncsi_active(void);
void ncsi_receive(void *data, unsigned int len);
void ncsi_probe_packages(void);
void ncsi_poll_timeout(void);
int ncsi_lwip_configure(void);
