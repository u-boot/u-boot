// SPDX-License-Identifier: BSD-2-Clause
/*
 * Copyright (C) 2016 The Android Open Source Project
 */

#include <fastboot.h>
#include <fastboot-internal.h>
#include <asm/byteorder.h>
#include <asm/unaligned.h>
#include <net/fastboot_udp.h>
#include <linux/build_bug.h>
#include <linux/kernel.h>
#include <linux/printk.h>
#include <linux/string.h>

enum {
	FASTBOOT_ERROR = 0,
	FASTBOOT_QUERY = 1,
	FASTBOOT_INIT = 2,
	FASTBOOT_FASTBOOT = 3,
};

struct __packed fastboot_header {
	u8 id;
	u8 flags;
	__be16 seq;
};

#define FASTBOOT_UDP_MIN_PACKET_SIZE	512
#define FASTBOOT_UDP_CONTINUATION	BIT(0)

static enum {
	UDP_COMMAND,	/* collecting command fragments */
	UDP_READY,	/* complete command, waiting for a host read */
	UDP_QUEUED,	/* read received, run outside the receive callback */
	UDP_RUNNING,
	UDP_DISCARD,	/* acknowledge the rest of a failed host write */
	UDP_RESULT,	/* response pending for the next host read */
	UDP_DOWNLOAD,
	UDP_MORE,
} state;

static void *session_peer;
static fastboot_udp_output_fn send_packet;
static void (*poll_rx)(void);
static u16 sequence_number, max_packet_size;
static bool initialized;

struct fastboot_packet {
	struct fastboot_header header;
	char data[FASTBOOT_RESPONSE_LEN];
};

static struct fastboot_packet last_packet;
static_assert(sizeof(last_packet) <= FASTBOOT_UDP_MIN_PACKET_SIZE);
static unsigned int last_packet_len;
static int cached_action, boot_action;

static struct fastboot_header command_read;
static char command[FASTBOOT_COMMAND_LEN], result[FASTBOOT_RESPONSE_LEN];
static unsigned int command_len;
static int command_id;
static bool read_answered;
static const char *progress_message;

static void send_uncached(const struct fastboot_header *header, const void *data,
			  unsigned int len, void *peer)
{
	struct fastboot_packet packet;

	packet.header = *header;
	memcpy(packet.data, data, len);
	send_packet(peer, (const u8 *)&packet, sizeof(*header) + len);
}

static void send_cached(void *peer)
{
	if (send_packet(peer, (const u8 *)&last_packet, last_packet_len) && cached_action >= 0) {
		boot_action = cached_action;
		cached_action = -1;
	}
}

static void cache_reply(const struct fastboot_header *header, unsigned int len,
			int action, void *peer)
{
	last_packet.header = *header;
	last_packet.header.flags = 0;
	last_packet_len = sizeof(*header) + len;
	cached_action = action;
	sequence_number++;
	send_cached(peer);
}

static void reply(const struct fastboot_header *header, const char *response,
		  int action, void *peer)
{
	strlcpy(last_packet.data, response, sizeof(last_packet.data));
	cache_reply(header, strlen(last_packet.data), action, peer);
}

static void send_result(const struct fastboot_header *header, void *peer)
{
	int action = -1;

	if (!strncmp(result, "DATA", 4) && command_id == FASTBOOT_COMMAND_DOWNLOAD) {
		state = UDP_DOWNLOAD;
	} else if (!strncmp(result, "INFO", 4)) {
		state = UDP_MORE;
	} else {
		state = UDP_COMMAND;
		if (!strncmp(result, "OKAY", 4) && fastboot_is_boot_command(command_id))
			action = command_id;
	}
	reply(header, result, action, peer);
}

static void ack_failed_write(const struct fastboot_header *header, void *peer)
{
	state = header->flags & FASTBOOT_UDP_CONTINUATION ? UDP_DISCARD : UDP_RESULT;
	reply(header, "", -1, peer);
}

static void fail_write(const struct fastboot_header *header, const char *reason,
		       void *peer)
{
	command_id = -1;
	fastboot_fail(reason, result);
	ack_failed_write(header, peer);
}

static void send_progress(const struct fastboot_header *header, void *peer)
{
	char response[FASTBOOT_RESPONSE_LEN];

	fastboot_response("INFO", response, "%s", progress_message ?: "");
	read_answered = true;
	reply(header, response, -1, peer);
}

static void fastboot_udp_progress(const char *msg)
{
	if (state != UDP_RUNNING || !initialized)
		return;

	progress_message = msg;
	if (!read_answered)
		send_progress(&command_read, session_peer);
	poll_rx();
	progress_message = NULL;
}

bool fastboot_udp_input(const u8 *packet, unsigned int len, void *sender, bool same_peer)
{
	struct fastboot_header header;
	u16 version, packet_size, seq;

	if (len < sizeof(header) || len > FASTBOOT_UDP_PACKET_SIZE)
		return false;
	memcpy(&header, packet, sizeof(header));
	packet += sizeof(header);
	len -= sizeof(header);
	seq = be16_to_cpu(header.seq);
	if (header.flags & ~FASTBOOT_UDP_CONTINUATION ||
	    (header.id != FASTBOOT_FASTBOOT && header.flags))
		return false;

	if (header.id == FASTBOOT_QUERY) {
		__be16 next = cpu_to_be16(sequence_number);

		if (len)
			return false;
		send_uncached(&header, &next, sizeof(next), sender);
		return false;
	}

	if (header.id == FASTBOOT_INIT) {
		if (len != 4)
			return false;
		version = get_unaligned_be16(packet);
		packet_size = get_unaligned_be16(packet + 2);
		if (!version || packet_size < FASTBOOT_UDP_MIN_PACKET_SIZE)
			return false;
	} else if (header.id != FASTBOOT_FASTBOOT) {
		static const char error[] = "An error occurred.";

		header.id = FASTBOOT_ERROR;
		send_uncached(&header, error, sizeof(error) - 1, sender);
		return false;
	} else if (!initialized || !same_peer || sizeof(header) + len > max_packet_size) {
		return false;
	}

	if (seq != sequence_number) {
		if (seq == (u16)(sequence_number - 1) && same_peer &&
		    last_packet_len && header.id == last_packet.header.id)
			send_cached(sender);
		return false;
	}
	if (boot_action >= 0)
		return false;

	if (header.id == FASTBOOT_INIT) {
		if (state == UDP_RUNNING) {
			/* Reserve this sequence for the Init retry after the command returns. */
			initialized = false;
			return false;
		}
		/* Abandon data from a download that did not finish. */
		if (state == UDP_DOWNLOAD)
			fastboot_download_reset();
		state = UDP_COMMAND;
		command_len = 0;
		initialized = true;
		max_packet_size = min_t(u16, packet_size, FASTBOOT_UDP_PACKET_SIZE);
		put_unaligned_be16(1, last_packet.data);
		put_unaligned_be16(max_packet_size, last_packet.data + sizeof(u16));
		cache_reply(&header, 2 * sizeof(u16), -1, sender);
		return true;
	}

	switch (state) {
	case UDP_COMMAND:
		if (len >= sizeof(command) - command_len) {
			command_len = 0;
			fail_write(&header, "Fastboot command too long", sender);
			break;
		}
		memcpy(command + command_len, packet, len);
		command_len += len;
		command[command_len] = '\0';
		if (!header.flags && command_len)
			state = UDP_READY;
		reply(&header, "", -1, sender);
		break;
	case UDP_READY:
		if (len) {
			command_len = 0;
			fail_write(&header, "Unexpected Fastboot data", sender);
		} else if (!header.flags) {
			command_read = header;
			state = UDP_QUEUED;
		}
		break;
	case UDP_RUNNING:
		if (!len && !header.flags)
			send_progress(&header, sender);
		break;
	case UDP_DISCARD:
		ack_failed_write(&header, sender);
		break;
	case UDP_RESULT:
		if (!len && !header.flags)
			send_result(&header, sender);
		break;
	case UDP_DOWNLOAD:
		if (len) {
			fastboot_data_download(packet, len, result);
			if (result[0]) {
				fastboot_download_reset();
				ack_failed_write(&header, sender);
			} else {
				reply(&header, "", -1, sender);
			}
		} else if (!fastboot_data_remaining()) {
			fastboot_data_complete(result);
			send_result(&header, sender);
		} else {
			reply(&header, "", -1, sender);
		}
		break;
	case UDP_MORE:
		if (len) {
			fail_write(&header, "Unexpected Fastboot data", sender);
		} else {
			fastboot_multiresponse(command_id, result);
			send_result(&header, sender);
		}
		break;
	case UDP_QUEUED:
		break;
	}

	return false;
}

int fastboot_udp_run_pending(void)
{
	int action;

	if (state == UDP_QUEUED) {
		state = UDP_RUNNING;
		read_answered = false;
		result[0] = '\0';
		if (poll_rx)
			fastboot_set_progress_callback(fastboot_udp_progress);
		command_id = fastboot_handle_command(command, result);
		fastboot_set_progress_callback(NULL);
		command_len = 0;

		if (!initialized) {
			state = UDP_COMMAND;
			return -1;
		}
		if (!strncmp(result, FASTBOOT_MULTIRESPONSE_START, 4))
			fastboot_multiresponse(command_id, result);
		if (read_answered)
			state = UDP_RESULT;
		else
			send_result(&command_read, session_peer);
	}

	action = boot_action;
	boot_action = -1;
	return action;
}

void fastboot_udp_init(void *peer, fastboot_udp_output_fn output, void (*poll)(void))
{
	session_peer = peer;
	send_packet = output;
	poll_rx = poll;
	initialized = false;
	sequence_number = 1;
	last_packet_len = 0;
	cached_action = -1;
	boot_action = -1;
	command_len = 0;
	state = UDP_COMMAND;
}
