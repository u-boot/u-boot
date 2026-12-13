// SPDX-License-Identifier: GPL-2.0+
/* Copyright (C) 2024 Linaro Ltd. */

#include <command.h>
#include <console.h>
#include <display_options.h>
#include <efi_loader.h>
#include <env.h>
#include <linux/ctype.h>
#include <linux/kconfig.h>
#include <linux/math64.h>
#include <lwip/apps/http_client.h>
#include "lwip/altcp_tls.h"
#include <lwip/errno.h>
#include <lwip/timeouts.h>
#include <rng.h>
#include <mapmem.h>
#include <net.h>
#include <time.h>
#include <dm/uclass.h>

#define SERVER_NAME_SIZE 254
#define HTTP_PORT_DEFAULT 80
#define HTTPS_PORT_DEFAULT 443
#define HASHES_PER_LINE 65

enum done_state {
	NOT_DONE = 0,
	SUCCESS = 1,
	FAILURE = 2
};

struct wget_ctx {
	char server_name[SERVER_NAME_SIZE];
	u16 port;
	char *path;
	ulong daddr;
	ulong saved_daddr;
	u64 size;
	ulong prevsize;
	ulong start_time;
	u64 content_len;
	ulong hash_count;
	ulong blocks;
	enum done_state done;
	bool aborted;
#if CONFIG_IS_ENABLED(WGET_STREAM)
	/* why headers_done refused the body, for the message */
	u32 bad_status;
	bool coded;
#endif
};

static bool wget_has_sink(void)
{
#if CONFIG_IS_ENABLED(WGET_STREAM)
	return wget_info->sink;
#else
	return false;
#endif
}

static void wget_lwip_fill_info(struct pbuf *hdr, u16_t hdr_len, u64_t hdr_cont_len)
{
	if (wget_info->headers) {
		if (hdr_len < MAX_HTTP_HEADERS_SIZE)
			pbuf_copy_partial(hdr, (void *)wget_info->headers, hdr_len, 0);
		else
			hdr_len = 0;
		wget_info->headers[hdr_len] = 0;
	}
	/* hdr_cont_len is 32 bits: a longer length gets the value of none */
	wget_info->hdr_cont_len = min_t(u64, hdr_cont_len, U32_MAX);
}

static void wget_lwip_set_file_size(u64_t rx_content_len)
{
	wget_info->file_size = (ulong)rx_content_len;
}

bool wget_validate_uri(char *uri);

int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len,
			  size_t *olen)
{
	struct udevice *dev;
	int ret;

	*olen = 0;

	ret = uclass_get_device(UCLASS_RNG, 0, &dev);
	if (ret) {
		log_err("Failed to get an rng: %d\n", ret);
		return ret;
	}
	ret = dm_rng_read(dev, output, len);
	if (ret)
		return ret;

	*olen = len;

	return 0;
}

static int parse_url(char *url, char *host, u16 *port, char **path,
		     bool *is_https)
{
	char *p, *pp, *host_end;
	unsigned int lport;
	size_t prefix_len = 0;

	if (!wget_validate_uri(url)) {
		log_err("Invalid URL. Use http(s)://\n");
		return -EINVAL;
	}

	*is_https = false;
	*port = HTTP_PORT_DEFAULT;
	prefix_len = strlen("http://");
	p = url;
	if (strncmp(p, "http://", prefix_len)) {
		prefix_len = strlen("https://");
		*port = HTTPS_PORT_DEFAULT;
		*is_https = true;
	}

	p += prefix_len;

	/* Parse hostname */
	pp = strchr(p, '/');
	if (!pp || strcspn(p, "\r\n\t @#") < pp - p)
		return -EINVAL;
	if (*p == '[') {
		host_end = strchr(++p, ']');
		if (!host_end || host_end >= pp ||
		    (host_end[1] != ':' && host_end[1] != '/'))
			return -EINVAL;
		pp = host_end + 1;
	} else {
		host_end = memchr(p, ':', pp - p);
		if (host_end)
			pp = host_end;
		else
			host_end = pp;
	}
	if (host_end == p || host_end - p >= SERVER_NAME_SIZE)
		return -EINVAL;

	memcpy(host, p, host_end - p);
	host[host_end - p] = '\0';

	if (*pp == ':') {
		/* Parse port number */
		p = pp + 1;
		pp = strchr(p, '/');
		if (!pp || net_lwip_parse_decimal(p, pp - p, U16_MAX, &lport) || !lport)
			return -EINVAL;
		*port = (u16)lport;
	}

	if (*pp != '/')
		return -EINVAL;
	*path = pp;

	return 0;
}

/**
 * copy_block() - copy received data to memory
 *
 * This function copies a block of data into its final location (ctx->daddr).
 * Before doing so, it checks if the copy is allowed.
 *
 * @ctx: the context for the current transfer
 * @src: the data received from the TCP stack
 * @len: the length of the data
 */
static int copy_block(struct wget_ctx *ctx, void *src, u16_t len)
{
	ulong store_addr = ctx->daddr;
	uchar *ptr;

	if (CONFIG_IS_ENABLED(LMB) && wget_info->set_bootdev) {
		if (store_addr + len < store_addr ||
		    lmb_read_check(store_addr, len)) {
			if (!wget_info->silent) {
				printf("\nwget error: ");
				printf("trying to overwrite reserved memory\n");
			}
			return -1;
		}
	}

	ptr = map_sysmem(store_addr, len);
	memcpy(ptr, src, len);
	unmap_sysmem(ptr);

	return 0;
}

/**
 * store_block() - store received data
 *
 * The receive callback calls this function to pass a block of data to the
 * client's sink or, without one, to copy it to memory.
 *
 * @ctx: the context for the current transfer
 * @src: the data received from the TCP stack
 * @len: the length of the data
 */
static int store_block(struct wget_ctx *ctx, void *src, u16_t len)
{
	u64 pos;
	int ret;

	/* Avoid overflow */
	if (wget_info->buffer_size && wget_info->buffer_size < ctx->size + len) {
		if (!wget_info->silent)
			log_err("\nwget: the file does not fit in %llu bytes\n",
				wget_info->buffer_size);
		return -1;
	}

	/* data past the Content-Length is no part of the file */
	if (wget_has_sink() && ctx->content_len != HTTPC_CONTENT_LEN_INVALID &&
	    ctx->size + len > ctx->content_len) {
		if (!wget_info->silent)
			log_err("\nwget: the server sent more than its Content-Length\n");
		return -1;
	}

	if (wget_has_sink())
		ret = wget_info->sink(wget_info->sink_priv, src, len);
	else
		ret = copy_block(ctx, src, len);
	if (ret < 0)
		return -1;

	ctx->daddr += len;
	ctx->size += len;

	if (wget_info->silent)
		return 0;

	if (ctx->content_len == HTTPC_CONTENT_LEN_INVALID) {
		/* no length to scale to: a mark every 10 blocks */
		if (++ctx->blocks % 10)
			return 0;
		putc('#');
		if (++ctx->hash_count % HASHES_PER_LINE == 0)
			putc('\n');
		return 0;
	}

	pos = min(ctx->size, ctx->content_len);

	while (ctx->content_len &&
	       ctx->hash_count < div64_u64(pos * 50, ctx->content_len)) {
		putc('#');
		ctx->hash_count++;
	}

	return 0;
}

static err_t httpc_recv_cb(void *arg, struct altcp_pcb *pcb, struct pbuf *pbuf,
			   err_t err)
{
	struct wget_ctx *ctx = arg;
	struct pbuf *buf;
	err_t ret;

	if (!pbuf)
		return ERR_BUF;

	if (!ctx->start_time)
		ctx->start_time = get_timer(0);

	for (buf = pbuf; buf; buf = buf->next) {
		if (store_block(ctx, buf->payload, buf->len) < 0) {
			altcp_abort(pcb);
			ret = ERR_ABRT;
			goto out;
		}
	}
	altcp_recved(pcb, pbuf->tot_len);
	ret = ERR_OK;
out:
	pbuf_free(pbuf);
	return ret;
}

static void httpc_result_cb(void *arg, httpc_result_t httpc_result,
			    u64_t rx_content_len, u32_t srv_res, err_t err)
{
	struct wget_ctx *ctx = arg;
	ulong elapsed;

	wget_info->status_code = (u32)srv_res;

	if (err == ERR_BUF) {
		ctx->done = FAILURE;
		return;
	}
	if (httpc_result == HTTPC_RESULT_LOCAL_ABORT && ctx->aborted) {
		ctx->done = FAILURE;
		return;
	}
#if CONFIG_IS_ENABLED(WGET_STREAM)
	if (ctx->bad_status) {
		log_err("\nHTTP server error %d\n", ctx->bad_status);
		ctx->done = FAILURE;
		return;
	}
	if (ctx->coded) {
		log_err("\nwget: the server sent a Transfer-Encoding, which wget does not decode\n");
		ctx->done = FAILURE;
		return;
	}
#endif

	if (httpc_result != HTTPC_RESULT_OK) {
		log_err("\nHTTP client error %d\n", httpc_result);
		ctx->done = FAILURE;
		return;
	}
	if (srv_res != 200) {
		log_err("\nHTTP server error %d\n", srv_res);
		ctx->done = FAILURE;
		return;
	}

	/* Print hash marks for the last packet received */
	if (!wget_info->silent && ctx->content_len &&
	    ctx->content_len != HTTPC_CONTENT_LEN_INVALID) {
		while (ctx->hash_count < 49) {
			putc('#');
			ctx->hash_count++;
		}
	}

	elapsed = ctx->start_time ? get_timer(ctx->start_time) : 1;
	if (!elapsed)
		elapsed = 1;
	if (!wget_info->silent) {
		printf("\n%llu bytes transferred in %lu ms (", rx_content_len,
		       elapsed);
		print_size(div64_u64(rx_content_len, elapsed) * 1000, "/s)\n");
		printf("Bytes transferred = %llu (%llx hex)\n", ctx->size,
		       ctx->size);
	}
	if (wget_info->set_bootdev && !wget_has_sink())
		efi_set_bootdev("Http", ctx->server_name, ctx->path, map_sysmem(ctx->saved_daddr, 0),
				rx_content_len);
	wget_lwip_set_file_size(rx_content_len);
	/* the client of a sink sets filesize once its output is complete */
	if (!wget_has_sink() &&
	    (env_set_hex("filesize", rx_content_len) ||
	     env_set_hex("fileaddr", ctx->saved_daddr))) {
		log_err("Could not set filesize or fileaddr\n");
		ctx->done = FAILURE;
		return;
	}

	ctx->done = SUCCESS;
}

#if CONFIG_IS_ENABLED(WGET_STREAM)
/* Status code from the "HTTP/1.x NNN ..." line, or 0 if there is none */
static u32 http_status(struct pbuf *hdr)
{
	char line[16];
	u16_t n;

	n = pbuf_copy_partial(hdr, line, sizeof(line) - 1, 0);
	line[n] = '\0';
	if (n < 12 || strncmp(line, "HTTP/", 5))
		return 0;

	return simple_strtoul(line + 9, NULL, 10);
}

/* True if the reply has a Transfer-Encoding header: lwIP decodes none */
static bool http_transfer_coded(struct pbuf *hdr, u16_t hdr_len)
{
	static const char name[] = "\ntransfer-encoding:";
	u16_t i, n = 0;
	char c;

	for (i = 0; i < hdr_len; i++) {
		c = tolower(pbuf_get_at(hdr, i));
		if (c == name[n]) {
			if (!name[++n])
				return true;
		} else {
			n = c == name[0];
		}
	}

	return false;
}
#endif

static err_t httpc_headers_done_cb(httpc_state_t *connection, void *arg, struct pbuf *hdr,
				   u16_t hdr_len, u64_t content_len)
{
	struct wget_ctx *ctx = arg;
#if CONFIG_IS_ENABLED(WGET_STREAM)
	u32 status;
#endif

	wget_lwip_fill_info(hdr, hdr_len, content_len);

#if CONFIG_IS_ENABLED(WGET_STREAM)
	/* the body of an error page must not reach a sink */
	status = http_status(hdr);
	if (wget_info->sink && status != 200) {
		ctx->bad_status = status;
		return ERR_VAL;
	}
	/* nor must the framing of a transfer coding */
	if (wget_info->sink && http_transfer_coded(hdr, hdr_len)) {
		ctx->coded = true;
		return ERR_VAL;
	}
#endif

	if (wget_info->check_buffer_size &&
	    content_len != HTTPC_CONTENT_LEN_INVALID &&
	    content_len > wget_info->buffer_size) {
		if (!wget_info->silent)
			log_err("wget: %llu bytes do not fit in %llu bytes\n",
				content_len, wget_info->buffer_size);
		return ERR_BUF;
	}

	ctx->content_len = content_len;

	return ERR_OK;
}

static int wget_handle_request(struct wget_ctx *ctx, bool is_https,
			       struct net_lwip_ctx *net)
{
#if CONFIG_IS_ENABLED(WGET_HTTPS)
	struct altcp_tls_config *tls_config = NULL;
	altcp_allocator_t tls_allocator;
#endif
	httpc_connection_t conn;
	httpc_state_t *state;
	ip_addr_t server;
	char host[SERVER_NAME_SIZE + sizeof("[]:65535")];
	err_t err;
	int ret;

	ret = net_lwip_resolve(net, ctx->server_name, &server, IPADDR_TYPE_ANY);
	if (ret)
		return ret;
	ret = net_lwip_prepare_addr(net, &server);
	if (ret)
		return ret;
	if (strchr(ctx->server_name, ':'))
		snprintf(host, sizeof(host), "[%s]:%u", ctx->server_name, ctx->port);
	else
		snprintf(host, sizeof(host), "%s:%u", ctx->server_name, ctx->port);

	memset(&conn, 0, sizeof(conn));
#if CONFIG_IS_ENABLED(WGET_HTTPS)
	if (is_https) {
		char *ca = NULL;
		size_t ca_sz = 0;

#if CONFIG_IS_ENABLED(WGET_CACERT) || CONFIG_IS_ENABLED(WGET_BUILTIN_CACERT)
#if CONFIG_IS_ENABLED(WGET_BUILTIN_CACERT)
		if (!cacert_initialized)
			set_cacert_builtin();
#endif
		ca = cacert;
		ca_sz = cacert_size;

		if (cacert_auth_mode == AUTH_REQUIRED) {
			if (!ca || !ca_sz) {
				if (!wget_info->silent)
					printf("Error: cacert authentication "
					       "mode is 'required' but no CA "
					       "certificates given\n");
				return -EINVAL;
		       }
		} else if (cacert_auth_mode == AUTH_NONE) {
			ca = NULL;
			ca_sz = 0;
		} else if (cacert_auth_mode == AUTH_OPTIONAL) {
			/*
			 * Nothing to do, this is the default behavior of
			 * altcp_tls to check server certificates against CA
			 * certificates when the latter are provided and proceed
			 * with no verification if not.
			 */
		}
#endif
		if (!ca && !wget_info->silent) {
			printf("WARNING: no CA certificates, ");
			printf("HTTPS connections not authenticated\n");
		}
		tls_allocator.alloc = &altcp_tls_alloc;
		tls_config = altcp_tls_create_config_client(ca, ca_sz,
							    ctx->server_name);
		tls_allocator.arg = tls_config;

		if (!tls_config) {
			log_err("error: Cannot create a TLS connection\n");
			return -ENODEV;
		}

		conn.altcp_allocator = &tls_allocator;
	}
#endif

	conn.result_fn = httpc_result_cb;
	conn.headers_done_fn = httpc_headers_done_cb;
	err = httpc_get_file_host(&server, host, ctx->port, ctx->path, &conn,
				  httpc_recv_cb, ctx, &state);
	if (err) {
		ret = -ENODEV;
		goto out;
	}

	errno = 0;

	while (!ctx->done) {
		if (net_lwip_poll() < 0 && !ctx->done) {
			ctx->aborted = true;
			httpc_abort(state);
			break;
		}
		if (!ctx->done && ctrlc()) {
			ctx->aborted = true;
			httpc_abort(state);
			break;
		}
	}

	if (ctx->done == SUCCESS) {
		ret = 0;
	} else {
		if (errno == EPERM && !wget_info->silent)
			printf("Certificate verification failed\n");
		ret = -errno ?: -EIO;
	}

out:
#if CONFIG_IS_ENABLED(WGET_HTTPS)
	if (tls_config)
		altcp_tls_free_config(tls_config);
#endif
	return ret;
}

int wget_do_request(ulong dst_addr, char *uri)
{
	struct net_lwip_ctx net = {};
	struct wget_ctx ctx;
	bool is_https;
	int ret;

	ctx.daddr = dst_addr;
	ctx.saved_daddr = dst_addr;
	ctx.done = NOT_DONE;
	ctx.size = 0;
	ctx.prevsize = 0;
	ctx.start_time = 0;
	ctx.content_len = 0;
	ctx.hash_count = 0;
	ctx.blocks = 0;
	ctx.aborted = false;
#if CONFIG_IS_ENABLED(WGET_STREAM)
	ctx.bad_status = 0;
	ctx.coded = false;
#endif

	ret = parse_url(uri, ctx.server_name, &ctx.port, &ctx.path, &is_https);
	if (ret)
		return ret;

	ret = net_lwip_start(&net, NET_LWIP_ADDR_ENV_STRICT);
	if (ret)
		return ret;

	if (!wget_info)
		wget_info = &default_wget_info;

	ret = wget_handle_request(&ctx, is_https, &net);

	net_lwip_stop(&net);

	return ret;
}

/**
 * wget_validate_uri() - validate the uri for wget
 *
 * @uri:	uri string
 *
 * Supported schemes: HTTP and, when enabled, HTTPS.
 * authority:
 *   - user information: not supported
 *   - host: supported
 *   - port: optional; validated by the URL parser
 *
 * Uri is expected to be correctly percent encoded.
 * This is the minimum check, control codes(0x1-0x19, 0x7F, except '\0')
 * and space character(0x20) are not allowed.
 *
 * TODO: stricter uri conformance check
 *
 * Return:	true on success, false on failure
 */
bool wget_validate_uri(char *uri)
{
	char c;
	bool ret = true;
	char *str_copy, *s, *authority;
	size_t prefix_len = 0;

	for (c = 0x1; c < 0x21; c++) {
		if (strchr(uri, c)) {
			log_err("invalid character is used\n");
			return false;
		}
	}

	if (strchr(uri, 0x7f)) {
		log_err("invalid character is used\n");
		return false;
	}

	if (!strncmp(uri, "http://", strlen("http://"))) {
		prefix_len = strlen("http://");
	} else if (CONFIG_IS_ENABLED(WGET_HTTPS)) {
		if (!strncmp(uri, "https://", strlen("https://"))) {
			prefix_len = strlen("https://");
		} else {
			log_err("only http(s):// is supported\n");
			return false;
		}
	} else {
		log_err("only http:// is supported\n");
		return false;
	}

	str_copy = strdup(uri);
	if (!str_copy)
		return false;

	s = str_copy + prefix_len;
	authority = strsep(&s, "/");
	if (!s) {
		log_err("invalid uri, no file path\n");
		ret = false;
		goto out;
	}
	s = strchr(authority, '@');
	if (s) {
		log_err("user information is not supported\n");
		ret = false;
		goto out;
	}

out:
	free(str_copy);

	return ret;
}
