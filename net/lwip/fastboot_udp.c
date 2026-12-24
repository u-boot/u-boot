// SPDX-License-Identifier: BSD-2-Clause

#include <console.h>
#include <fastboot.h>
#include <net.h>
#include <net/fastboot_udp.h>
#include <lwip/udp.h>
#include "fastboot-lwip.h"

struct fastboot_peer {
	ip_addr_t addr;
	u16_t port;
};

static struct udp_pcb *server;
static struct fastboot_peer client, sender;
static struct pbuf *request;
static u8 packet[FASTBOOT_UDP_PACKET_SIZE];

static bool fastboot_udp_output(void *dest, const u8 *packet, unsigned int len)
{
	const struct fastboot_peer *peer = dest;
	struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, len, PBUF_RAM);
	err_t err = ERR_MEM;

	if (p) {
		p->flags |= PBUF_FLAG_NO_NEIGHBOR_QUEUE;
		if (pbuf_take(p, packet, len) == ERR_OK)
			err = udp_sendto(server, p, &peer->addr, peer->port);
		pbuf_free(p);
	}
	return err == ERR_OK;
}

static void receive(void *arg, struct udp_pcb *pcb, struct pbuf *p,
		    const ip_addr_t *addr, u16_t port)
{
	if (!request && p->tot_len <= FASTBOOT_UDP_PACKET_SIZE) {
		ip_addr_copy(sender.addr, *addr);
		sender.port = port;
		request = p;
		return;
	}
	pbuf_free(p);
}

static void fastboot_udp_process_request(void)
{
	bool same_peer;
	u16_t len;

	if (!request)
		return;

	len = request->tot_len;
	same_peer = sender.port == client.port && ip_addr_cmp(&sender.addr, &client.addr);
	if (pbuf_copy_partial(request, packet, len, 0) == len &&
	    fastboot_udp_input(packet, len, &sender, same_peer))
		client = sender;
	pbuf_free(request);
	request = NULL;
}

static void fastboot_udp_receive(void)
{
	if (net_lwip_poll() >= 0)
		fastboot_udp_process_request();
}

int fastboot_udp_run(void)
{
	struct net_lwip_ctx net = {};
	const ip_addr_t *addr;
	int action = -1;
	int ret;

	if (server)
		return -EBUSY;
	ret = net_lwip_start(&net, NET_LWIP_ADDR_ENV_STRICT);
	if (ret)
		return ret;
	addr = fastboot_listen_addr(&net);
	server = udp_new_ip_type(IP_GET_TYPE(addr));
	if (!server) {
		ret = -ENOMEM;
		goto out;
	}
	udp_bind_netif(server, net.netif);
	if (udp_bind(server, addr, CONFIG_UDP_FUNCTION_FASTBOOT_PORT) != ERR_OK) {
		ret = -EADDRINUSE;
		goto out;
	}
	fastboot_udp_init(&client, fastboot_udp_output, fastboot_udp_receive);
	udp_recv(server, receive, NULL);
	printf("Listening for fastboot on UDP port %u\n", CONFIG_UDP_FUNCTION_FASTBOOT_PORT);
	while (action < 0) {
		if (ctrlc()) {
			ret = -EINTR;
			break;
		}
		ret = net_lwip_poll();
		if (ret < 0)
			break;
		/* Command handlers can use the network, so run outside lwIP callbacks. */
		fastboot_udp_process_request();
		action = fastboot_udp_run_pending();
	}
out:
	if (request) {
		pbuf_free(request);
		request = NULL;
	}
	if (server)
		udp_remove(server);
	server = NULL;
	net_lwip_stop(&net);
	if (action >= 0)
		fastboot_handle_boot(action, true);
	return min(ret, 0);
}
