// SPDX-License-Identifier: GPL-2.0+
/* Copyright (C) 2024-2025 Linaro Ltd. */

#include <command.h>
#include <efi_loader.h>
#include <env.h>
#include <image.h>
#include <mapmem.h>
#include <limits.h>
#include <log.h>
#include <net.h>
#if CONFIG_IS_ENABLED(WGET_STREAM)
#include <stream_sink.h>
#endif
#include <vsprintf.h>
#include <lwip/altcp_tls.h>
#if CONFIG_IS_ENABLED(WGET_STREAM)
#include <linux/ctype.h>
#include <linux/sizes.h>
#endif

U_BOOT_CMD(wget, 11, 1, do_wget,
	   "boot image via network using HTTP/HTTPS protocol"
#if defined(CONFIG_WGET_CACERT)
	   "\nwget cacert - configure wget root certificates"
#endif
	   ,
	   "[loadAddress] url\n"
	   "wget [loadAddress] [host:]path\n"
	   "    - load file"
#if defined(CONFIG_WGET_STREAM)
	   "\nwget -o <interface> <dev>[.<hwpart>][:<part>|#<name>]\n"
	   "     [-s offs] [-b wbuf] [-d format] url\n"
	   "    - write the file to a block device while it arrives;\n"
	   "      without a partition to the whole device; offs is a byte\n"
	   "      offset (hex) into the device or partition; wbuf is the\n"
	   "      write buffer size (hex, default 100000)"
	   "\nwget -d format [loadAddress] url\n"
	   "    - decompress the file into memory while it arrives;\n"
	   "      format is none, gz or zstd, as the build supports"
#endif
#if defined(CONFIG_WGET_CACERT)
	   "\nwget cacert <address> <length>\n"
	   "    - provide CA certificates (0 0 to remove current)"
	   "\nwget cacert none|optional|required\n"
	   "    - set server certificate verification mode (default: optional)"
#if defined(CONFIG_WGET_BUILTIN_CACERT)
	   "\nwget cacert builtin\n"
	   "    - use the builtin CA certificates"
#endif
#endif
);

#if CONFIG_IS_ENABLED(WGET_CACERT) || CONFIG_IS_ENABLED(WGET_BUILTIN_CACERT)
char *cacert;
size_t cacert_size;
enum auth_mode cacert_auth_mode = AUTH_OPTIONAL;

#if CONFIG_IS_ENABLED(WGET_BUILTIN_CACERT)
extern const char builtin_cacert[];
extern const size_t builtin_cacert_size;
bool cacert_initialized;
#endif

static int _set_cacert(const void *addr, size_t sz)
{
	mbedtls_x509_crt crt;
	void *p;
	int ret;

	if (cacert)
		free(cacert);
	cacert = NULL;
	cacert_size = 0;

	if (!addr)
		return CMD_RET_SUCCESS;

	p = malloc(sz);
	if (!p)
		return CMD_RET_FAILURE;
	cacert = p;
	cacert_size = sz;

	memcpy(cacert, (void *)addr, sz);

	mbedtls_x509_crt_init(&crt);
	ret = mbedtls_x509_crt_parse(&crt, cacert, cacert_size);
	if (ret) {
		if (!wget_info->silent)
			printf("Could not parse certificates (%d)\n", ret);
		mbedtls_x509_crt_free(&crt);
		free(cacert);
		cacert = NULL;
		cacert_size = 0;
		return CMD_RET_FAILURE;
	}

	mbedtls_x509_crt_free(&crt);

#if CONFIG_IS_ENABLED(WGET_BUILTIN_CACERT)
	cacert_initialized = true;
#endif
	return CMD_RET_SUCCESS;
}

#if CONFIG_IS_ENABLED(WGET_BUILTIN_CACERT)
int set_cacert_builtin(void)
{
	cacert_auth_mode = AUTH_REQUIRED;
	return _set_cacert(builtin_cacert, builtin_cacert_size);
}
#endif
#endif  /* CONFIG_WGET_CACERT || CONFIG_WGET_BUILTIN_CACERT */

#if CONFIG_IS_ENABLED(WGET_CACERT)
static int set_auth(enum auth_mode auth)
{
	cacert_auth_mode = auth;

	return CMD_RET_SUCCESS;
}

static int set_cacert(char * const saddr, char * const ssz)
{
	ulong addr, sz;
	const void *p;
	int ret;

	addr = hextoul(saddr, NULL);
	sz = hextoul(ssz, NULL);

	if (!addr)
		return _set_cacert(NULL, 0);
	p = map_sysmem(addr, sz);
	ret = _set_cacert(p, sz);
	unmap_sysmem(p);
	return ret;
}
#endif

static bool server_has_port(const char *server)
{
	if (*server == '[') {
		const char *end = strchr(server, ']');

		return end && end[1] == ':';
	}

	return strchr(server, ':');
}

/*
 * Legacy syntax support
 * Convert [<server_name_or_ip>:]filename into a URL if needed
 */
static int parse_legacy_arg(const char *arg, char *nurl, size_t size)
{
	const char *col = strchr(arg, ':');
	const char *port, *server, *path;
	size_t hostlen;
	unsigned int value;
	int n;

	if (!strncasecmp(arg, "http:", 5) ||
	    !strncasecmp(arg, "https:", 6) ||
	    strstr(arg, "://"))
		return strlcpy(nurl, arg, size) >= size ? -ENOSPC : 0;

	port = env_get("httpdstp");
	if (col) {
		hostlen = col - arg;
		server = arg;
		path = col + 1;
	} else {
		server = env_get("httpserverip");
		if (!server)
			server = env_get("serverip");
		if (!server) {
			log_err("error: httpserverip/serverip has to be set\n");
			return -EINVAL;
		}
		hostlen = strlen(server);
		path = arg;
		if (server_has_port(server))
			port = NULL;
	}

	if (port && (net_lwip_parse_decimal(port, strlen(port), U16_MAX, &value) || !value)) {
		log_err("Invalid httpdstp\n");
		return -EINVAL;
	}

	n = snprintf(nurl, size, "http://%.*s%s%s%s%s", (int)hostlen, server,
		     port ? ":" : "", port ?: "", *path == '/' ? "" : "/", path);
	return n < 0 || n >= size ? -ENOSPC : 0;
}

#if CONFIG_IS_ENABLED(WGET_STREAM)
static int wget_stream_sink(void *priv, const void *buf, size_t len)
{
	return sink_write(priv, buf, len);
}

/*
 * Parse a hex number of 1 to 16 digits, with or without 0x; 0 on success.
 * simple_strtoull() alone takes "0x" for 0.
 */
static int parse_hex_u64(const char *str, u64 *val)
{
	const char *digits = str;
	char *end;

	if (digits[0] == '0' && tolower(digits[1]) == 'x')
		digits += 2;
	*val = simple_strtoull(str, &end, 16);
	if (end == digits || end - digits > 16 || *end)
		return -EINVAL;

	return 0;
}

/*
 * Download @url and write it, decoded from @format, while it arrives: to a
 * block device when @ifname is set, else into memory at @dst_addr.
 */
static int wget_stream(const char *ifname, const char *dev_part, u64 offs,
		       ulong wbuf, enum sink_format format, ulong dst_addr,
		       char *url, u64 *written)
{
	struct wget_http_info info = {
		.method = WGET_HTTP_METHOD_GET,
		.sink = wget_stream_sink,
	};
	struct stream_sink *s;
	struct blk_desc *dev;
	lbaint_t start, count;
	char size[17];
	u64 outlen;
	int ret;

	if (ifname) {
		if (sink_blk_area(ifname, dev_part, offs, &dev, &start, &count))
			return CMD_RET_FAILURE;
		s = sink_to_blk(dev, start, count, wbuf);
	} else {
		/* as far as LMB lets the output go, as for any download */
		s = sink_to_mem(dst_addr, ULONG_MAX - dst_addr);
	}
	if (!s)
		return CMD_RET_FAILURE;
	if (sink_set_format(s, format)) {
		sink_abort(s);
		return CMD_RET_FAILURE;
	}

	/*
	 * Refuse a file that cannot fit before any of it is written. The
	 * length of compressed data does not tell the length of the output.
	 */
	if (ifname && format == SINK_RAW) {
		info.buffer_size = (u64)count * dev->blksz;
		info.check_buffer_size = true;
	}
	info.sink_priv = s;
	ret = wget_request(0, url, &info);
	wget_info = &default_wget_info;

	/* a failed download leaves its buffered tail unwritten */
	if (ret) {
		sink_abort(s);
		return CMD_RET_FAILURE;
	}
	if (sink_finish(s, &outlen))
		return CMD_RET_FAILURE;

	snprintf(size, sizeof(size), "%llx", outlen);
	if (ifname) {
		/* the file is not in memory: no fileaddr goes with this filesize */
		ret = env_set("filesize", size) || env_set("fileaddr", NULL);
	} else {
		ret = env_set("filesize", size) ||
		      env_set_hex("fileaddr", dst_addr);
	}
	if (ret) {
		log_err("Could not set filesize or fileaddr\n");
		return CMD_RET_FAILURE;
	}
	printf("%llu bytes written\n", outlen);
	if (written)
		*written = outlen;

	return CMD_RET_SUCCESS;
}
#endif

int do_wget(struct cmd_tbl *cmdtp, int flag, int argc, char * const argv[])
{
	char *end;
	char *url;
	ulong dst_addr;
	char nurl[1024];
#if CONFIG_IS_ENABLED(WGET_STREAM)
	const char *ifname = NULL, *dev_part = NULL;
	u64 offs = 0, val;
	ulong wbuf = SZ_1M;
	bool has_offs = false, has_wbuf = false;
	int format = -1;
	u64 written;
#endif

	wget_info = &default_wget_info;

#if CONFIG_IS_ENABLED(WGET_STREAM)
	while (argc > 1 && argv[1][0] == '-') {
		if (!strcmp(argv[1], "-o") && argc > 3 && !ifname) {
			ifname = argv[2];
			dev_part = argv[3];
			argc -= 3;
			argv += 3;
		} else if (!strcmp(argv[1], "-s") && argc > 2 && !has_offs) {
			if (parse_hex_u64(argv[2], &offs))
				return CMD_RET_USAGE;
			has_offs = true;
			argc -= 2;
			argv += 2;
		} else if (!strcmp(argv[1], "-b") && argc > 2 && !has_wbuf) {
			if (parse_hex_u64(argv[2], &val) || val > ULONG_MAX)
				return CMD_RET_USAGE;
			wbuf = val;
			has_wbuf = true;
			argc -= 2;
			argv += 2;
		} else if (!strcmp(argv[1], "-d") && argc > 2 && format < 0) {
			format = sink_format_parse(argv[2]);
			if (format < 0)
				return CMD_RET_USAGE;
			argc -= 2;
			argv += 2;
		} else if (!strcmp(argv[1], "-o") || !strcmp(argv[1], "-s") ||
			   !strcmp(argv[1], "-b") || !strcmp(argv[1], "-d")) {
			return CMD_RET_USAGE;
		} else {
			/* a path that starts with '-' */
			break;
		}
	}
	/* -s and -b need -o, and -o takes nothing but a URL */
	if ((has_offs || has_wbuf) && !ifname)
		return CMD_RET_USAGE;
	if (ifname && argc != 2)
		return CMD_RET_USAGE;
	/*
	 * -d downloads a file: it does not go with the cacert subcommand,
	 * which takes the forms that the checks below take
	 */
	if (format >= 0 && (argc == 3 || argc == 4) &&
	    !strncmp(argv[1], "cacert", strlen("cacert")))
		return CMD_RET_USAGE;
	/* an empty line must not write the device again */
	if (ifname && (flag & CMD_FLAG_REPEAT))
		return CMD_RET_SUCCESS;
#endif

#if CONFIG_IS_ENABLED(WGET_CACERT)
	if (argc == 4 && !strncmp(argv[1], "cacert", strlen("cacert")))
		return set_cacert(argv[2], argv[3]);
	if (argc == 3 && !strncmp(argv[1], "cacert", strlen("cacert"))) {
#if CONFIG_IS_ENABLED(WGET_BUILTIN_CACERT)
		if (!strncmp(argv[2], "builtin", strlen("builtin")))
			return set_cacert_builtin();
#endif
		if (!strncmp(argv[2], "none", strlen("none")))
			return set_auth(AUTH_NONE);
		if (!strncmp(argv[2], "optional", strlen("optional")))
			return set_auth(AUTH_OPTIONAL);
		if (!strncmp(argv[2], "required", strlen("required")))
			return set_auth(AUTH_REQUIRED);
		return CMD_RET_USAGE;
	}
#endif

	if (argc < 2 || argc > 3)
		return CMD_RET_USAGE;

	dst_addr = hextoul(argv[1], &end);
	if (end == (argv[1] + strlen(argv[1]))) {
		if (argc < 3)
			return CMD_RET_USAGE;
		url = argv[2];
	} else {
		dst_addr = image_load_addr;
		url = argv[1];
	}

	if (parse_legacy_arg(url, nurl, sizeof(nurl)))
		return CMD_RET_FAILURE;

#if CONFIG_IS_ENABLED(WGET_STREAM)
	if (ifname)
		return wget_stream(ifname, dev_part, offs, wbuf,
				   format < 0 ? SINK_RAW : format, 0, nurl, NULL);
	if (format >= 0) {
		if (wget_stream(NULL, NULL, 0, 0, format, dst_addr, nurl,
				&written))
			return CMD_RET_FAILURE;
		/* the EFI boot device must not describe an earlier download */
		efi_clear_bootdev();
		/* nothing to boot, as for an empty plain download */
		if (!written)
			return CMD_RET_SUCCESS;
		image_load_addr = dst_addr;
		/* argv[0] is past the options here */
		return bootm_maybe_autostart(cmdtp, cmdtp->name);
	}
#endif

	if (wget_do_request(dst_addr, nurl))
		return CMD_RET_FAILURE;
	if (!wget_info->file_size)
		return CMD_RET_SUCCESS;

	image_load_addr = dst_addr;
	return bootm_maybe_autostart(cmdtp, argv[0]);
}
