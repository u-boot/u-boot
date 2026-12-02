// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <dm.h>
#include <env.h>
#include <net.h>
#include <asm/eth.h>
#include <asm/unaligned.h>
#include <dm/test.h>
#include <test/ut.h>
#include "lwip_test.h"

struct cdp_test_config {
	bool tagged;
	bool no_vlan;
	bool seeded;
};

static int cdp_reply(struct udevice *dev, void *packet, unsigned int len)
{
	const u8 dst[] = { 1, 0, 0x0c, 0xcc, 0xcc, 0xcc };
	u8 payload[] = {
		0xaa, 0xaa, 3, 0, 0, 0x0c, 0x20, 0,
		2, 180, 0, 0,
		0, 1, 0, 6, 'a', 'b',
		0, 10, 0, 6, 0, 17,
		0, 14, 0, 7, 1, 0, 31,
	};
	struct eth_sandbox_priv *priv = dev_get_priv(dev);
	struct cdp_test_config *config = priv->priv;
	bool tagged = config->tagged;
	size_t hlen = tagged ? VLAN_ETH_HLEN : ETHER_HDR_SIZE;
	unsigned int end;
	int idx = priv->recv_packets;
	u8 *out;

	if (len < ETHER_HDR_SIZE || memcmp(packet, dst, ETH_ALEN))
		return 0;
	if (config->no_vlan && !config->seeded) {
		if (env_set("vlan", "23") || env_set("nvlan", "24"))
			return -EINVAL;
		config->seeded = true;
	}
	if (config->no_vlan) {
		put_unaligned_be16(VLAN_VID_MASK, payload + 22);
		put_unaligned_be16(VLAN_VID_MASK, payload + 29);
	}
	end = ETHER_HDR_SIZE + get_unaligned_be16(packet + 12);
	if (len != max_t(unsigned int, end, ETH_ZLEN) ||
	    memchr_inv(packet + end, 0, len - end) || idx >= PKTBUFSRX)
		return -EINVAL;
	out = priv->recv_packet_buffer[idx];
	memset(out, 0, ETH_ZLEN);
	memcpy(out, dst, ETH_ALEN);
	memcpy(out + ETH_ALEN, priv->fake_host_hwaddr, ETH_ALEN);
	if (hlen == VLAN_ETH_HLEN) {
		put_unaligned_be16(PROT_VLAN, out + 12);
		put_unaligned_be16(200, out + 14);
	}
	put_unaligned_be16(sizeof(payload), out + hlen - 2);
	memcpy(out + hlen, payload, sizeof(payload));
	/* Wire checksums for odd final octets 0x1f and 0x9f, respectively. */
	if (tagged)
		out[hlen + sizeof(payload) - 1] = 0x9f;
	/* Checksums for the regular VLANs and the no-VLAN sentinel reply. */
	put_unaligned_be16(config->no_vlan ? 0x8ab0 :
			   tagged ? 0x9b0d : 0x9a8d, out + hlen + 10);
	priv->recv_packet_length[idx] = ETH_ZLEN;
	priv->recv_packets++;
	return 0;
}

static int cdp_check(struct unit_test_state *uts)
{
	struct cdp_test_config config = {};
	int ret;

	ut_assertok(env_set("ethact", "eth@10002000"));
	ut_assertok(env_set("netretry", "no"));
	for (int i = 0; i < 2; i++) {
		config.tagged = i;
		env_set("vlan", NULL);
		env_set("nvlan", NULL);
		sandbox_eth_set_priv(0, &config);
		sandbox_eth_set_tx_handler(0, cdp_reply);
		ret = run_command("cdp", 0);
		sandbox_eth_set_tx_handler(0, NULL);
		sandbox_eth_set_priv(0, NULL);
		ut_assertok(ret);
		ut_asserteq_str(config.tagged ? "159" : "31", env_get("vlan"));
		ut_asserteq_str("17", env_get("nvlan"));
	}

	config.tagged = false;
	config.no_vlan = true;
	env_set("vlan", NULL);
	env_set("nvlan", NULL);
	sandbox_eth_set_priv(0, &config);
	sandbox_eth_set_tx_handler(0, cdp_reply);
	ret = run_command("cdp", 0);
	sandbox_eth_set_tx_handler(0, NULL);
	sandbox_eth_set_priv(0, NULL);
	ut_assertok(ret);
	ut_assertnull(env_get("vlan"));
	ut_assertnull(env_get("nvlan"));

	return 0;
}

static int dm_test_lwip_cdp(struct unit_test_state *uts)
{
	const char *const vars[] = { "ethact", "netretry", "vlan", "nvlan" };

	return lwip_test_with_env(uts, vars, ARRAY_SIZE(vars), cdp_check);
}

DM_TEST(dm_test_lwip_cdp, UTF_SCAN_FDT);
