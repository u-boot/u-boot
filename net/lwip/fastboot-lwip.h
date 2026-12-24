/* SPDX-License-Identifier: BSD-2-Clause */
#ifndef FASTBOOT_LWIP_H
#define FASTBOOT_LWIP_H

#include <log.h>
#include <net.h>

static inline const ip_addr_t *fastboot_listen_addr(struct net_lwip_ctx *net)
{
#if CONFIG_IS_ENABLED(IPV6)
	int ret = net_lwip_ip6_init(net);

	if (ret) {
		log_warning("Fastboot: IPv6 setup failed (%d), listening on IPv4 only\n", ret);
		return IP4_ADDR_ANY;
	}
#endif
	return IP_ANY_TYPE;
}

#endif
