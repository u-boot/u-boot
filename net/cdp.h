/* SPDX-License-Identifier: GPL-2.0-only */
/*
 *	Copied from Linux Monitor (LiMon) - Networking.
 *
 *	Copyright 1994 - 2000 Neil Russell.
 *	Copyright 2000 Roland Borde
 *	Copyright 2000 Paolo Scaffardi
 *	Copyright 2000-2002 Wolfgang Denk, wd@denx.de
 */

#ifndef __CDP_H__
#define __CDP_H__

#define CDP_TIMEOUT 250 /* milliseconds */
struct cdp_vlans {
	int native;
	int appliance;
};

extern const u8 net_cdp_ethaddr[6];
int cdp_build_trigger(uchar *frame, const u8 *src);
bool cdp_parse_frame(const u8 *frame, unsigned int len, struct cdp_vlans *result);
struct netif;
void net_lwip_cdp_receive(struct netif *netif, const u8 *frame, unsigned int len);
void cdp_start(void);
void cdp_receive(const uchar *frame, unsigned int len);

#endif /* __CDP_H__ */
