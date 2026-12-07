// SPDX-License-Identifier: GPL-2.0+
/* Copyright 2026 James Hilliard <james.hilliard1@gmail.com> */

#include <dm.h>
#include <fastboot.h>
#include <linux/bitops.h>
#include <asm/unaligned.h>
#include <dm/test.h>
#include <net/fastboot_udp.h>
#include <test/ut.h>

enum fastboot_udp_id {
	FASTBOOT_UDP_ID_ERROR = 0,
	FASTBOOT_UDP_ID_QUERY = 1,
	FASTBOOT_UDP_ID_INIT,
	FASTBOOT_UDP_ID_FASTBOOT,
};

struct test_peer {
	u8 response[FASTBOOT_UDP_HEADER_SIZE + FASTBOOT_RESPONSE_LEN];
	unsigned int len, sends;
	bool refuse;
};

struct test_server {
	struct test_peer a, b, c;
	struct test_peer *client;
};

static bool test_output(void *dest, const u8 *packet, unsigned int len)
{
	struct test_peer *peer = *(struct test_peer **)dest;

	if (peer->refuse || len > sizeof(peer->response))
		return false;
	memcpy(peer->response, packet, len);
	peer->len = len;
	peer->sends++;
	return true;
}

static bool request(struct test_server *s, struct test_peer *from, u8 id, u8 flags,
		    u16 seq, const void *data, unsigned int len)
{
	u8 packet[FASTBOOT_UDP_PACKET_SIZE];

	if (FASTBOOT_UDP_HEADER_SIZE + len > sizeof(packet))
		return false;
	packet[0] = id;
	packet[1] = flags;
	put_unaligned_be16(seq, packet + 2);
	if (len)
		memcpy(packet + FASTBOOT_UDP_HEADER_SIZE, data, len);
	if (!fastboot_udp_input(packet, FASTBOOT_UDP_HEADER_SIZE + len, &from, s->client == from))
		return false;
	s->client = from;
	return true;
}

static bool init_peer(struct test_server *s, struct test_peer *from, u16 seq)
{
	const u8 init[] = { 0, 1, 4, 0 };

	return request(s, from, FASTBOOT_UDP_ID_INIT, 0, seq, init, sizeof(init));
}

static void read_reply(struct test_server *s, struct test_peer *from, u16 seq)
{
	request(s, from, FASTBOOT_UDP_ID_FASTBOOT, 0, seq, NULL, 0);
}

static int dm_test_fastboot_udp_protocol(struct unit_test_state *uts)
{
	struct test_server s = {};
	struct test_peer *a = &s.a, *b = &s.b;
	u8 cached[sizeof(a->response)];
	unsigned int cached_len, sends;

	fastboot_init(NULL, 0);
	fastboot_udp_init(&s.client, test_output, NULL);

	request(&s, a, FASTBOOT_UDP_ID_QUERY, 0, 0, NULL, 0);
	ut_asserteq(1, a->sends);
	ut_asserteq(FASTBOOT_UDP_ID_QUERY, a->response[0]);
	ut_asserteq(0, get_unaligned_be16(a->response + 2));
	ut_asserteq(1, get_unaligned_be16(a->response + 4));

	ut_assert(init_peer(&s, a, 1));
	ut_asserteq(2, a->sends);
	ut_asserteq(FASTBOOT_UDP_ID_INIT, a->response[0]);
	ut_asserteq(1, get_unaligned_be16(a->response + 2));
	ut_asserteq(1, get_unaligned_be16(a->response + 4));
	ut_asserteq(FASTBOOT_UDP_PACKET_SIZE, get_unaligned_be16(a->response + 6));
	cached_len = a->len;
	memcpy(cached, a->response, cached_len);

	/* An unknown request gets an Error without replacing the cached Init. */
	request(&s, &s.c, 0xff, 0, 0x2345, NULL, 0);
	ut_asserteq(1, s.c.sends);
	ut_asserteq(FASTBOOT_UDP_ID_ERROR, s.c.response[0]);
	ut_asserteq(0x2345, get_unaligned_be16(s.c.response + 2));
	ut_assert(s.c.len > FASTBOOT_UDP_HEADER_SIZE);

	/* Discovery by another client must not take the session or its cache. */
	request(&s, b, FASTBOOT_UDP_ID_QUERY, 0, 0x1234, NULL, 0);
	ut_asserteq(1, b->sends);
	ut_asserteq(2, get_unaligned_be16(b->response + 4));
	ut_assert(!init_peer(&s, a, 1));
	ut_asserteq(cached_len, a->len);
	ut_asserteq_mem(cached, a->response, cached_len);
	read_reply(&s, b, 2);
	ut_asserteq(1, b->sends);

	sends = a->sends;
	read_reply(&s, a, 3);
	ut_asserteq(sends, a->sends);

	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, BIT(0), 2, "getvar:", 7);
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 3, "version", 7);
	sends = a->sends;
	read_reply(&s, a, 4);
	ut_asserteq(sends, a->sends);
	request(&s, b, FASTBOOT_UDP_ID_QUERY, 0, 0, NULL, 0);
	ut_asserteq(-1, fastboot_udp_run_pending());
	ut_asserteq(sends + 1, a->sends);
	ut_asserteq(2, b->sends);
	ut_asserteq(FASTBOOT_UDP_ID_FASTBOOT, a->response[0]);
	ut_asserteq_mem("OKAY0.4", a->response + FASTBOOT_UDP_HEADER_SIZE, 7);

	/* Each read advances getvar:all once, even if an INFO is retried. */
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 5, "getvar:all", 10);
	read_reply(&s, a, 6);
	ut_asserteq(-1, fastboot_udp_run_pending());
	ut_asserteq_mem("INFO", a->response + FASTBOOT_UDP_HEADER_SIZE, 4);
	cached_len = a->len;
	memcpy(cached, a->response, cached_len);
	read_reply(&s, a, 6);
	ut_asserteq(cached_len, a->len);
	ut_asserteq_mem(cached, a->response, cached_len);
	read_reply(&s, a, 7);
	ut_asserteq_mem("INFO", a->response + FASTBOOT_UDP_HEADER_SIZE, 4);
	ut_assert(a->len != cached_len ||
		  memcmp(cached + FASTBOOT_UDP_HEADER_SIZE, a->response + FASTBOOT_UDP_HEADER_SIZE,
			 cached_len - FASTBOOT_UDP_HEADER_SIZE));
	return 0;
}
DM_TEST(dm_test_fastboot_udp_protocol, UTF_SCAN_FDT);

static int dm_test_fastboot_udp_write_fail(struct unit_test_state *uts)
{
	struct test_server s = {};
	struct test_peer *a = &s.a;
	static const char fail[] = "FAILFastboot command too long";
	char command[FASTBOOT_COMMAND_LEN];
	unsigned int sends;

	memset(command, 'x', sizeof(command));
	memcpy(command, "getvar:", 7);
	fastboot_init(NULL, 0);
	fastboot_udp_init(&s.client, test_output, NULL);
	ut_assert(init_peer(&s, a, 1));
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 2, command,
		sizeof(command));
	ut_asserteq(FASTBOOT_UDP_HEADER_SIZE, a->len);

	read_reply(&s, a, 3);
	ut_asserteq(FASTBOOT_UDP_HEADER_SIZE + sizeof(fail) - 1, a->len);
	ut_asserteq_mem(fail, a->response + FASTBOOT_UDP_HEADER_SIZE,
			sizeof(fail) - 1);
	ut_asserteq(-1, fastboot_udp_run_pending());

	/* Even a rejected write needs an empty ACK for each fragment. */
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, BIT(0), 4, command, sizeof(command));
	ut_asserteq(4, get_unaligned_be16(a->response + 2));
	ut_asserteq(FASTBOOT_UDP_HEADER_SIZE, a->len);
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, BIT(0), 5, "a", 1);
	ut_asserteq(5, get_unaligned_be16(a->response + 2));
	ut_asserteq(FASTBOOT_UDP_HEADER_SIZE, a->len);
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 6, "b", 1);
	ut_asserteq(6, get_unaligned_be16(a->response + 2));
	ut_asserteq(FASTBOOT_UDP_HEADER_SIZE, a->len);
	sends = a->sends;
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 6, "b", 1);
	ut_asserteq(sends + 1, a->sends);
	ut_asserteq(6, get_unaligned_be16(a->response + 2));
	ut_asserteq(FASTBOOT_UDP_HEADER_SIZE, a->len);
	read_reply(&s, a, 7);
	ut_asserteq(FASTBOOT_UDP_HEADER_SIZE + sizeof(fail) - 1, a->len);
	ut_asserteq_mem(fail, a->response + FASTBOOT_UDP_HEADER_SIZE, sizeof(fail) - 1);

	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 8, "getvar:version", 14);
	read_reply(&s, a, 9);
	ut_asserteq(-1, fastboot_udp_run_pending());
	ut_asserteq_mem("OKAY0.4", a->response + FASTBOOT_UDP_HEADER_SIZE, 7);

	return 0;
}

DM_TEST(dm_test_fastboot_udp_write_fail, UTF_SCAN_FDT);

static int dm_test_fastboot_udp_retry(struct unit_test_state *uts)
{
	struct test_server s = {};
	struct test_peer *a = &s.a, *b = &s.b;
	const u8 okay[] = { FASTBOOT_UDP_ID_FASTBOOT, 0, 0, 3, 'O', 'K', 'A', 'Y' };

	fastboot_init(NULL, 0);
	fastboot_udp_init(&s.client, test_output, NULL);
	ut_assert(init_peer(&s, a, 1));
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 2, "continue", 8);
	a->refuse = true;
	read_reply(&s, a, 3);
	ut_asserteq(-1, fastboot_udp_run_pending());
	read_reply(&s, a, 3);
	ut_asserteq(2, a->sends);

	a->refuse = false;
	request(&s, b, FASTBOOT_UDP_ID_QUERY, 0, 0, NULL, 0);
	ut_asserteq(4, get_unaligned_be16(b->response + 4));
	read_reply(&s, b, 3);
	ut_asserteq(1, b->sends);
	ut_asserteq(-1, fastboot_udp_run_pending());
	read_reply(&s, a, 3);
	ut_asserteq(FASTBOOT_COMMAND_CONTINUE, fastboot_udp_run_pending());
	ut_asserteq(sizeof(okay), a->len);
	ut_asserteq_mem(okay, a->response, sizeof(okay));
	read_reply(&s, a, 3);
	ut_asserteq(-1, fastboot_udp_run_pending());
	ut_asserteq_mem(okay, a->response, sizeof(okay));

	/* A new Init abandons both undelivered actions and unexecuted commands. */
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 4, "continue", 8);
	a->refuse = true;
	read_reply(&s, a, 5);
	ut_asserteq(-1, fastboot_udp_run_pending());
	ut_assert(init_peer(&s, b, 6));
	a->refuse = false;
	read_reply(&s, a, 5);
	ut_asserteq(-1, fastboot_udp_run_pending());
	request(&s, b, FASTBOOT_UDP_ID_FASTBOOT, 0, 7, "continue", 8);
	read_reply(&s, b, 8);
	ut_assert(init_peer(&s, a, 8));
	ut_asserteq(-1, fastboot_udp_run_pending());
	ut_asserteq(FASTBOOT_UDP_ID_INIT, a->response[0]);
	return 0;
}
DM_TEST(dm_test_fastboot_udp_retry, UTF_SCAN_FDT);

static int dm_test_fastboot_udp_download_restart(struct unit_test_state *uts)
{
	struct test_server s = {};
	struct test_peer *a = &s.a, *b = &s.b, *c = &s.c;
	char response[FASTBOOT_RESPONSE_LEN];
	u8 image[4];
	u16 seq;
	char boot[] = "boot";

	fastboot_init(image, sizeof(image));
	fastboot_udp_init(&s.client, test_output, NULL);
	ut_assert(init_peer(&s, a, 1));

	/* A completed image survives a transport reconnect. */
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 2,
		"download:00000004", 17);
	read_reply(&s, a, 3);
	ut_asserteq(-1, fastboot_udp_run_pending());
	ut_asserteq_mem("DATA00000004", a->response + FASTBOOT_UDP_HEADER_SIZE, 12);
	request(&s, a, FASTBOOT_UDP_ID_FASTBOOT, 0, 4, "data", 4);
	read_reply(&s, a, 5);
	ut_asserteq_mem("OKAY", a->response + FASTBOOT_UDP_HEADER_SIZE, 4);
	ut_asserteq_mem("data", image, sizeof(image));
	ut_assert(init_peer(&s, b, 6));
	ut_asserteq(FASTBOOT_COMMAND_BOOT,
		    fastboot_handle_command(boot, response));
	ut_asserteq_str("OKAY", response);

	/* Accepting a replacement invalidates the old image immediately. */
	request(&s, b, FASTBOOT_UDP_ID_FASTBOOT, 0, 7,
		"download:00000004", 17);
	read_reply(&s, b, 8);
	ut_asserteq(-1, fastboot_udp_run_pending());
	request(&s, b, FASTBOOT_UDP_ID_FASTBOOT, 0, 9, "xy", 2);
	ut_asserteq(2, fastboot_data_remaining());

	/* A new client can abandon the partial transfer using the next sequence. */
	request(&s, c, FASTBOOT_UDP_ID_QUERY, 0, 0, NULL, 0);
	seq = get_unaligned_be16(c->response + FASTBOOT_UDP_HEADER_SIZE);
	ut_assert(init_peer(&s, c, seq));
	ut_asserteq(0, fastboot_data_remaining());
	ut_asserteq(FASTBOOT_COMMAND_BOOT,
		    fastboot_handle_command(boot, response));
	ut_asserteq_str("FAILNo complete image downloaded", response);

	/* A rejected data packet also terminates and clears the transfer. */
	request(&s, c, FASTBOOT_UDP_ID_FASTBOOT, 0, seq + 1,
		"download:00000004", 17);
	read_reply(&s, c, seq + 2);
	ut_asserteq(-1, fastboot_udp_run_pending());
	request(&s, c, FASTBOOT_UDP_ID_FASTBOOT, 0, seq + 3, "12345", 5);
	ut_asserteq(FASTBOOT_UDP_HEADER_SIZE, c->len);
	read_reply(&s, c, seq + 4);
	ut_asserteq_mem("FAIL", c->response + FASTBOOT_UDP_HEADER_SIZE, 4);
	ut_asserteq(0, fastboot_data_remaining());
	ut_asserteq(FASTBOOT_COMMAND_BOOT,
		    fastboot_handle_command(boot, response));
	ut_asserteq_str("FAILNo complete image downloaded", response);

	fastboot_init(NULL, 0);
	return 0;
}

DM_TEST(dm_test_fastboot_udp_download_restart, UTF_SCAN_FDT);

#if CONFIG_IS_ENABLED(SANDBOX) && CONFIG_IS_ENABLED(FASTBOOT_FLASH_MMC)
static struct test_server *active;
static bool polled, restart;

static void poll_during_erase(void)
{
	struct test_server *s = active;
	u16 seq;

	if (polled)
		return;
	polled = true;
	request(s, &s->b, FASTBOOT_UDP_ID_QUERY, 0, 0, NULL, 0);
	seq = get_unaligned_be16(s->b.response + FASTBOOT_UDP_HEADER_SIZE);
	init_peer(s, &s->b, restart ? seq : seq + 1);
	read_reply(s, &s->a, seq);
}

static int check_progress(struct unit_test_state *uts, bool replace)
{
	struct test_server s = {};
	int action;
	u16 seq;

	fastboot_init(NULL, 0);
	fastboot_udp_init(&s.client, test_output, poll_during_erase);
	ut_assert(init_peer(&s, &s.a, 1));
	request(&s, &s.a, FASTBOOT_UDP_ID_FASTBOOT, 0, 2, "erase:0:0", 9);
	read_reply(&s, &s.a, 3);
	polled = false;
	restart = replace;
	active = &s;
	action = fastboot_udp_run_pending();
	active = NULL;

	ut_assert(polled);
	ut_asserteq(-1, action);
	ut_asserteq(1, s.b.sends); /* Query, but no acknowledgment of Init. */
	ut_asserteq(FASTBOOT_UDP_ID_QUERY, s.b.response[0]);
	ut_asserteq_mem("INFOerasing", s.a.response + FASTBOOT_UDP_HEADER_SIZE, 11);
	seq = get_unaligned_be16(s.b.response + FASTBOOT_UDP_HEADER_SIZE);
	if (!replace) {
		ut_asserteq(seq, get_unaligned_be16(s.a.response + 2));
		read_reply(&s, &s.a, seq + 1);
		ut_asserteq_mem("OKAY", s.a.response + FASTBOOT_UDP_HEADER_SIZE, 4);
		return 0;
	}

	/* The old peer's progress and final reads cannot consume the Init sequence. */
	read_reply(&s, &s.a, seq);
	ut_asserteq(3, s.a.sends);
	ut_assert(init_peer(&s, &s.b, seq));
	request(&s, &s.b, FASTBOOT_UDP_ID_FASTBOOT, 0, seq + 1, "getvar:version", 14);
	read_reply(&s, &s.b, seq + 2);
	ut_asserteq(-1, fastboot_udp_run_pending());
	ut_asserteq_mem("OKAY0.4", s.b.response + FASTBOOT_UDP_HEADER_SIZE, 7);
	return 0;
}

static int dm_test_fastboot_udp_progress(struct unit_test_state *uts)
{
	struct udevice *dev;

	/* This erase must only run against the test DT's memory-backed MMC. */
	if (CONFIG_FASTBOOT_FLASH_MMC_DEV != 0)
		return -EAGAIN;
	ut_assertok(uclass_get_device_by_seq(UCLASS_MMC, 0, &dev));
	if (!device_is_compatible(dev, "sandbox,mmc") || dev_read_string(dev, "filename"))
		return -EAGAIN;
	ut_assertok(check_progress(uts, false));
	ut_assertok(check_progress(uts, true));
	return 0;
}
DM_TEST(dm_test_fastboot_udp_progress, UTF_SCAN_FDT);
#endif
