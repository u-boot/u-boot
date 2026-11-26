// SPDX-License-Identifier: GPL-2.0-only
/*
 *	Copied from Linux Monitor (LiMon) - Networking.
 *
 *	Copyright 1994 - 2000 Neil Russell.
 *	Copyright 2000 Roland Borde
 *	Copyright 2000 Paolo Scaffardi
 *	Copyright 2000-2002 Wolfgang Denk, wd@denx.de
 */

#include <net.h>
#include <asm/unaligned.h>

#include "cdp.h"

/* Ethernet bcast address */
const u8 net_cdp_ethaddr[6] = { 0x01, 0x00, 0x0c, 0xcc, 0xcc, 0xcc };

#define CDP_DEVICE_ID_TLV		0x0001
#define CDP_ADDRESS_TLV			0x0002
#define CDP_PORT_ID_TLV			0x0003
#define CDP_CAPABILITIES_TLV		0x0004
#define CDP_VERSION_TLV			0x0005
#define CDP_PLATFORM_TLV		0x0006
#define CDP_NATIVE_VLAN_TLV		0x000a
#define CDP_APPLIANCE_VLAN_TLV		0x000e
#define CDP_TRIGGER_TLV			0x000f
#define CDP_POWER_CONSUMPTION_TLV	0x0010
#define CDP_SYSNAME_TLV			0x0014
#define CDP_SYSOBJECT_TLV		0x0015
#define CDP_MANAGEMENT_ADDRESS_TLV	0x0016

static const uchar cdp_snap_hdr[8] = {
	0xAA, 0xAA, 0x03, 0x00, 0x00, 0x0C, 0x20, 0x00 };

static ushort cdp_compute_csum(const uchar *buff, ushort len)
{
	ushort csum;
	int     odd;
	ulong   result = 0;
	ushort  leftover;
	ushort *p;

	if (len > 0) {
		odd = 1 & (ulong)buff;
		if (odd) {
			result = *buff << 8;
			len--;
			buff++;
		}
		while (len > 1) {
			p = (ushort *)buff;
			result += *p++;
			buff = (uchar *)p;
			if (result & 0x80000000)
				result = (result & 0xFFFF) + (result >> 16);
			len -= 2;
		}
		if (len) {
			leftover = (signed short)(*(const signed char *)buff);
			/*
			 * CISCO SUCKS big time! (and blows too):
			 * CDP uses the IP checksum algorithm with a twist;
			 * for the last byte it *sign* extends and sums.
			 */
			result = (result & 0xffff0000) |
				 ((result + leftover) & 0x0000ffff);
		}
		while (result >> 16)
			result = (result & 0xFFFF) + (result >> 16);

		if (odd)
			result = ((result >> 8) & 0xff) |
				 ((result & 0xff) << 8);
	}

	/* add up 16-bit and 17-bit words for 17+c bits */
	result = (result & 0xffff) + (result >> 16);
	/* add up 16-bit and 2-bit for 16+c bit */
	result = (result & 0xffff) + (result >> 16);
	/* add up carry.. */
	result = (result & 0xffff) + (result >> 16);

	/* negate */
	csum = ~(ushort)result;

	/* run time endian detection */
	if (csum != htons(csum))	/* little endian */
		csum = htons(csum);

	return csum;
}

int cdp_build_trigger(uchar *frame, const u8 *src)
{
	uchar *pkt;
	ushort *s;
	ushort *cp;
	struct ethernet_hdr *et;
	int len;
	ushort chksum;
#if	defined(CONFIG_CDP_DEVICE_ID) || defined(CONFIG_CDP_PORT_ID)   || \
	defined(CONFIG_CDP_VERSION)   || defined(CONFIG_CDP_PLATFORM)
	char buf[32] = {};
#endif

	pkt = frame;
	et = (struct ethernet_hdr *)pkt;

	/* NOTE: trigger sent not on any VLAN */

	/* form ethernet header */
	memcpy(et->et_dest, net_cdp_ethaddr, 6);
	memcpy(et->et_src, src, 6);

	pkt += ETHER_HDR_SIZE;

	/* SNAP header */
	memcpy((uchar *)pkt, cdp_snap_hdr, sizeof(cdp_snap_hdr));
	pkt += sizeof(cdp_snap_hdr);

	/* CDP header */
	*pkt++ = 0x02;				/* CDP version 2 */
	*pkt++ = 180;				/* TTL */
	s = (ushort *)pkt;
	cp = s;
	/* checksum (0 for later calculation) */
	*s++ = htons(0);

	/* CDP fields */
#ifdef CONFIG_CDP_DEVICE_ID
	*s++ = htons(CDP_DEVICE_ID_TLV);
	*s++ = htons(CONFIG_CDP_DEVICE_ID);
	snprintf(buf, sizeof(buf), CONFIG_CDP_DEVICE_ID_PREFIX "%pm", src);
	memcpy((uchar *)s, buf, 16);
	s += 16 / 2;
#endif

#ifdef CONFIG_CDP_PORT_ID
	*s++ = htons(CDP_PORT_ID_TLV);
	memset(buf, 0, sizeof(buf));
	snprintf(buf, sizeof(buf), CONFIG_CDP_PORT_ID, eth_get_dev_index());
	len = strlen(buf);
	if (len & 1)	/* make it even */
		len++;
	*s++ = htons(len + 4);
	memcpy((uchar *)s, buf, len);
	s += len / 2;
#endif

#ifdef CONFIG_CDP_CAPABILITIES
	*s++ = htons(CDP_CAPABILITIES_TLV);
	*s++ = htons(8);
	put_unaligned_be32(CONFIG_CDP_CAPABILITIES, s);
	s += 2;
#endif

#ifdef CONFIG_CDP_VERSION
	*s++ = htons(CDP_VERSION_TLV);
	memset(buf, 0, sizeof(buf));
	strlcpy(buf, CONFIG_CDP_VERSION, sizeof(buf));
	len = strlen(buf);
	if (len & 1)	/* make it even */
		len++;
	*s++ = htons(len + 4);
	memcpy((uchar *)s, buf, len);
	s += len / 2;
#endif

#ifdef CONFIG_CDP_PLATFORM
	*s++ = htons(CDP_PLATFORM_TLV);
	memset(buf, 0, sizeof(buf));
	strlcpy(buf, CONFIG_CDP_PLATFORM, sizeof(buf));
	len = strlen(buf);
	if (len & 1)	/* make it even */
		len++;
	*s++ = htons(len + 4);
	memcpy((uchar *)s, buf, len);
	s += len / 2;
#endif

#ifdef CONFIG_CDP_TRIGGER
	*s++ = htons(CDP_TRIGGER_TLV);
	*s++ = htons(8);
	put_unaligned_be32(CONFIG_CDP_TRIGGER, s);
	s += 2;
#endif

#ifdef CONFIG_CDP_POWER_CONSUMPTION
	*s++ = htons(CDP_POWER_CONSUMPTION_TLV);
	*s++ = htons(6);
	*s++ = htons(CONFIG_CDP_POWER_CONSUMPTION);
#endif

	/* length of ethernet packet */
	len = (uchar *)s - (frame + ETHER_HDR_SIZE);
	et->et_protlen = htons(len);

	len = ETHER_HDR_SIZE + sizeof(cdp_snap_hdr);
	chksum = cdp_compute_csum(frame + len, (uchar *)s - (frame + len));
	if (chksum == 0)
		chksum = 0xFFFF;
	*cp = htons(chksum);

	len = (uchar *)s - frame;
	if (len < ETH_ZLEN) {
		memset(frame + len, 0, ETH_ZLEN - len);
		return ETH_ZLEN;
	}
	return len;
}

bool cdp_parse_frame(const u8 *frame, unsigned int length, struct cdp_vlans *result)
{
	struct cdp_vlans vlans = { .native = -1, .appliance = -1 };
	unsigned int hlen = ETHER_HDR_SIZE, len;
	const u8 *pkt;

	if (length < hlen || memcmp(frame, net_cdp_ethaddr, ETH_ALEN))
		return false;
	len = get_unaligned_be16(frame + hlen - 2);
	if (len == PROT_VLAN) {
		hlen += VLAN_HLEN;
		if (length < hlen)
			return false;
		len = get_unaligned_be16(frame + hlen - 2);
	}
	/* Use the 802.3 length field: Ethernet padding isn't part of CDP. */
	if (len > ETH_DATA_LEN || len > length - hlen || len < sizeof(cdp_snap_hdr) + 4)
		return false;
	pkt = frame + hlen;
	if (memcmp(pkt, cdp_snap_hdr, sizeof(cdp_snap_hdr)))
		return false;
	pkt += sizeof(cdp_snap_hdr);
	len -= sizeof(cdp_snap_hdr);
	if (pkt[0] < 2 || !pkt[1] || cdp_compute_csum(pkt, len))
		return false;

	pkt += 4;
	len -= 4;
	while (len) {
		unsigned int tlv, size, type;
		const u8 *value;

		if (len < 4)
			return false;
		type = get_unaligned_be16(pkt);
		tlv = get_unaligned_be16(pkt + 2);
		if (tlv < 4 || tlv > len)
			return false;
		value = pkt + 4;
		size = tlv - 4;
		if (type == CDP_NATIVE_VLAN_TLV) {
			if (size != 2)
				return false;
			vlans.native = get_unaligned_be16(value);
		} else if (type == CDP_APPLIANCE_VLAN_TLV) {
			if (size % 3)
				return false;
			while (size) {
#ifdef CONFIG_CDP_APPLIANCE_VLAN_TYPE
				if (value[0] == CONFIG_CDP_APPLIANCE_VLAN_TYPE)
#endif
					vlans.appliance = get_unaligned_be16(value + 1);
				value += 3;
				size -= 3;
			}
		}
		pkt += tlv;
		len -= tlv;
	}
	if (vlans.native > VLAN_VID_MASK || vlans.appliance > VLAN_VID_MASK)
		return false;
	*result = vlans;
	return true;
}

#ifdef CONFIG_NET_LEGACY
static int cdp_seq;
static bool cdp_ok;
ushort cdp_native_vlan;
ushort cdp_appliance_vlan;

static void cdp_send_trigger(void)
{
	int len = cdp_build_trigger(net_tx_packet, net_ethaddr);

	net_send_packet(net_tx_packet, len);
}

static void cdp_timeout_handler(void)
{
	if (++cdp_seq < 3) {
		net_set_timeout_handler(CDP_TIMEOUT, cdp_timeout_handler);
		cdp_send_trigger();
	} else if (!cdp_ok) {
		net_start_again();
	} else {
		net_set_state(NETLOOP_SUCCESS);
	}
}

void cdp_receive(const uchar *frame, unsigned int len)
{
	struct cdp_vlans vlans;

	if (!cdp_parse_frame(frame, len, &vlans))
		return;
	cdp_native_vlan = htons(vlans.native);
	cdp_appliance_vlan = htons(vlans.appliance);
	cdp_ok = true;
}

void cdp_start(void)
{
	printf("Using %s device\n", eth_get_name());
	cdp_seq = 0;
	cdp_ok = false;
	cdp_native_vlan = htons(-1);
	cdp_appliance_vlan = htons(-1);
	net_set_timeout_handler(CDP_TIMEOUT, cdp_timeout_handler);
	cdp_send_trigger();
}
#endif
