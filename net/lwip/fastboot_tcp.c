// SPDX-License-Identifier: BSD-2-Clause

#include <console.h>
#include <fastboot.h>
#include <fastboot-internal.h>
#include <net.h>
#include <asm/unaligned.h>
#include <net/fastboot_tcp.h>
#include <linux/ctype.h>
#include <lwip/tcp.h>
#include "fastboot-lwip.h"

#define FASTBOOT_TCP_MAX_COMMAND_SIZE	4096

enum input_phase {
	HANDSHAKE,
	LENGTH,
	COMMAND,
	DISCARD_COMMAND,
	DOWNLOAD,
};

struct fastboot_conn {
	struct tcp_pcb *pcb;
	struct pbuf *rx;
	enum input_phase phase;
	u64 remaining;
	unsigned int used;
	u8 header[sizeof(u64)];
	char command[FASTBOOT_COMMAND_LEN];
	char response[FASTBOOT_RESPONSE_LEN];
	unsigned int outstanding;
	int action;
	int multi;
	bool downloading;
	bool handshake_reply;
	bool peer_closed;
};

static void reset_connection(struct fastboot_conn *conn)
{
	if (conn->downloading)
		fastboot_download_reset();
	if (conn->rx)
		pbuf_free(conn->rx);
	memset(conn, 0, sizeof(*conn));
}

static void connection_lost(void *arg, err_t err)
{
	struct fastboot_conn *conn = arg;

	/* A command may poll the network while consuming the current pbuf. */
	conn->pcb = NULL;
	conn->peer_closed = true;
}

static void disconnect(struct fastboot_conn *conn, bool graceful)
{
	struct tcp_pcb *pcb = conn->pcb;

	tcp_arg(pcb, NULL);
	tcp_sent(pcb, NULL);
	tcp_err(pcb, NULL);
	tcp_recv(pcb, NULL);
	if (!graceful || tcp_close(pcb) != ERR_OK)
		tcp_abort(pcb);
	reset_connection(conn);
}

static err_t received(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
	struct fastboot_conn *conn = arg;

	if (!p) {
		conn->peer_closed = true;
	} else if (conn->rx) {
		/* pbuf chains have a 16-bit total length. */
		if (p->tot_len > 0xffff - conn->rx->tot_len)
			return ERR_MEM;
		pbuf_cat(conn->rx, p);
	} else {
		conn->rx = p;
	}

	return ERR_OK;
}

static err_t sent(void *arg, struct tcp_pcb *pcb, u16_t len)
{
	struct fastboot_conn *conn = arg;

	conn->outstanding -= len;
	return ERR_OK;
}

static err_t accept_client(void *arg, struct tcp_pcb *pcb, err_t err)
{
	struct fastboot_conn *conn = arg;

	if (!pcb)
		return ERR_VAL;
	if (conn->pcb || conn->peer_closed) {
		tcp_abort(pcb);
		return ERR_ABRT;
	}
	conn->pcb = pcb;
	conn->action = -1;
	conn->multi = -1;
	conn->handshake_reply = true;
	tcp_arg(pcb, conn);
	tcp_recv(pcb, received);
	tcp_sent(pcb, sent);
	tcp_err(pcb, connection_lost);
	return ERR_OK;
}

static int send_reply(struct fastboot_conn *conn)
{
	u8 packet[sizeof(u64) + FASTBOOT_RESPONSE_LEN];
	unsigned int len;
	err_t err;

	if (conn->handshake_reply) {
		memcpy(packet, "FB01", 4);
		len = 4;
	} else {
		len = strlen(conn->response);
		put_unaligned_be64(len, packet);
		memcpy(packet + sizeof(u64), conn->response, len);
		len += sizeof(u64);
	}
	err = tcp_write(conn->pcb, packet, len, TCP_WRITE_FLAG_COPY);
	if (err == ERR_MEM)
		return 0;	/* Retry after polling for acknowledgments. */
	if (err != ERR_OK)
		return -EIO;
	conn->outstanding += len;
	conn->handshake_reply = false;
	conn->response[0] = '\0';
	tcp_output(conn->pcb);
	return 0;
}

static void run_command_frame(struct fastboot_conn *conn)
{
	int cmd;

	conn->command[conn->used] = '\0';
	cmd = fastboot_handle_command(conn->command, conn->response);
	if (!strncmp(conn->response, FASTBOOT_MULTIRESPONSE_START, 4)) {
		conn->multi = cmd;
		conn->response[0] = '\0';
	} else if (cmd == FASTBOOT_COMMAND_DOWNLOAD && !strncmp(conn->response, "DATA", 4)) {
		conn->downloading = true;
	} else if (fastboot_is_boot_command(cmd) && !strncmp(conn->response, "OKAY", 4)) {
		conn->action = cmd;
	}
}

static int process_input(struct fastboot_conn *conn)
{
	struct pbuf *p = conn->rx;
	unsigned int len = p->len;
	unsigned int need;

	if (!len) {
		conn->rx = p->next;
		p->next = NULL;
		pbuf_free(p);
		return 0;
	}

	switch (conn->phase) {
	case HANDSHAKE:
	case LENGTH:
		need = conn->phase == HANDSHAKE ? 4 : sizeof(u64);
		len = min(len, need - conn->used);
		memcpy(conn->header + conn->used, p->payload, len);
		conn->used += len;
		if (conn->used != need)
			break;
		if (conn->phase == HANDSHAKE) {
			if (memcmp(conn->header, "FB", 2) || !isdigit(conn->header[2]) ||
			    !isdigit(conn->header[3]) || !memcmp(conn->header + 2, "00", 2))
				return -EPROTO;
			conn->phase = LENGTH;
		} else {
			conn->remaining = get_unaligned_be64(conn->header);
			if (!conn->remaining && !conn->downloading)
				return -EPROTO;
			if (conn->remaining && conn->downloading) {
				if (conn->remaining > fastboot_data_remaining())
					return -EMSGSIZE;
				conn->phase = DOWNLOAD;
			} else if (conn->remaining) {
				if (conn->remaining > FASTBOOT_TCP_MAX_COMMAND_SIZE)
					return -EMSGSIZE;
				conn->phase = conn->remaining >= sizeof(conn->command) ?
					DISCARD_COMMAND : COMMAND;
			}
		}
		conn->used = 0;
		break;
	case COMMAND:
	case DISCARD_COMMAND:
	case DOWNLOAD:
		len = min_t(u64, len, conn->remaining);
		conn->remaining -= len;
		if (conn->phase == COMMAND) {
			memcpy(conn->command + conn->used, p->payload, len);
			conn->used += len;
			if (!conn->remaining)
				run_command_frame(conn);
		} else if (conn->phase == DOWNLOAD) {
			fastboot_data_download(p->payload, len, conn->response);
			if (!fastboot_data_remaining()) {
				fastboot_data_complete(conn->response);
				conn->downloading = false;
			}
		} else if (!conn->remaining) {
			fastboot_fail("Fastboot command too long", conn->response);
		}
		if (!conn->remaining) {
			conn->phase = LENGTH;
			conn->used = 0;
		}
		break;
	}
	conn->rx = pbuf_free_header(p, len);
	if (conn->pcb)
		tcp_recved(conn->pcb, len);
	return 0;
}

#if CONFIG_IS_ENABLED(UT_DM)
int fastboot_tcp_test_stream(const u8 *data, unsigned int len,
			     unsigned int chunk_size, char *response,
			     unsigned int max_responses,
			     unsigned int *response_count)
{
	struct fastboot_conn conn = { .action = -1, .multi = -1 };
	unsigned int offset = 0;
	int ret = 0;

	if (!response || !response_count || !max_responses)
		return -EINVAL;
	if (!chunk_size)
		chunk_size = len;
	if (!chunk_size)
		return -EINVAL;

	*response_count = 0;
	response[0] = '\0';
	while (offset < len) {
		struct pbuf *p;
		unsigned int size = min(chunk_size, len - offset);

		p = pbuf_alloc(PBUF_RAW, size, PBUF_RAM);
		if (!p) {
			ret = -ENOMEM;
			break;
		}
		if (pbuf_take(p, data + offset, size)) {
			pbuf_free(p);
			ret = -ENOMEM;
			break;
		}
		received(&conn, NULL, p, ERR_OK);
		offset += size;

		while (conn.rx) {
			ret = process_input(&conn);
			if (ret)
				goto out;
			if (conn.response[0]) {
				if (*response_count == max_responses) {
					ret = -ENOSPC;
					goto out;
				}
				strlcpy(response + *response_count * FASTBOOT_RESPONSE_LEN,
					conn.response, FASTBOOT_RESPONSE_LEN);
				(*response_count)++;
				conn.response[0] = '\0';
			}
		}
	}
out:
	reset_connection(&conn);
	return ret;
}
#endif

int fastboot_tcp_run(void)
{
	struct fastboot_conn conn = {};
	struct net_lwip_ctx net = {};
	struct tcp_pcb *pcb, *listener;
	const ip_addr_t *addr;
	int action = -1;
	int ret;

	ret = net_lwip_start(&net, NET_LWIP_ADDR_ENV_STRICT);
	if (ret)
		return ret;
	addr = fastboot_listen_addr(&net);
	pcb = tcp_new_ip_type(IP_GET_TYPE(addr));
	if (!pcb) {
		ret = -ENOMEM;
		goto out;
	}
	tcp_bind_netif(pcb, net.netif);
	if (tcp_bind(pcb, addr, FASTBOOT_TCP_PORT) != ERR_OK) {
		ret = -EADDRINUSE;
		goto close;
	}
	listener = tcp_listen(pcb);
	if (!listener) {
		ret = -ENOMEM;
		goto close;
	}
	pcb = listener;
	tcp_arg(listener, &conn);
	tcp_accept(listener, accept_client);
	printf("Listening for fastboot on TCP port %u\n", FASTBOOT_TCP_PORT);
	for (;;) {
		if (ctrlc()) {
			ret = -EINTR;
			break;
		}
		ret = net_lwip_poll();
		if (ret < 0)
			break;
		if (!conn.pcb) {
			if (conn.peer_closed)
				reset_connection(&conn);
			continue;
		}
		if (conn.handshake_reply || conn.response[0]) {
			if (send_reply(&conn))
				disconnect(&conn, false);
		} else if (conn.multi >= 0) {
			fastboot_multiresponse(conn.multi, conn.response);
			if (strncmp(conn.response, "INFO", 4))
				conn.multi = -1;
		} else if (conn.action >= 0) {
			if (!conn.outstanding) {
				action = conn.action;
				disconnect(&conn, true);
				ret = 0;
				break;
			}
		} else if (conn.rx) {
			if (process_input(&conn) && conn.pcb)
				disconnect(&conn, false);
		} else if (conn.peer_closed) {
			disconnect(&conn, true);
		}
	}
	if (conn.pcb)
		disconnect(&conn, false);
	else
		reset_connection(&conn);
close:
	tcp_close(pcb);
out:
	net_lwip_stop(&net);
	if (action >= 0)
		fastboot_handle_boot(action, true);
	return ret;
}
