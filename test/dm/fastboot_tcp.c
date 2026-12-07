// SPDX-License-Identifier: GPL-2.0+
/* Copyright 2026 James Hilliard <james.hilliard1@gmail.com> */

#include <fastboot.h>
#include <asm/unaligned.h>
#include <dm/test.h>
#include <test/ut.h>

extern int fastboot_tcp_test_stream(const u8 *data, unsigned int len,
				    unsigned int chunk_size, char *response,
				    unsigned int max_responses,
				    unsigned int *response_count);

static unsigned int fastboot_tcp_test_frame(u8 *stream, const void *data,
					    unsigned int len)
{
	put_unaligned_be64(len, stream);
	if (len)
		memcpy(stream + sizeof(u64), data, len);

	return sizeof(u64) + len;
}

static int dm_test_fastboot_tcp_stream(struct unit_test_state *uts)
{
	static const char command[] = "getvar:version";
	static const char download[] = "download:00000003";
	char response[2][FASTBOOT_RESPONSE_LEN];
	u8 stream[64], download_buf[3];
	unsigned int len, response_count;

	/* Split the handshake, length prefix and command across TCP segments. */
	memcpy(stream, "FB01", 4);
	len = 4 + fastboot_tcp_test_frame(stream + 4, command,
						  sizeof(command) - 1);
	fastboot_init(NULL, 0);
	ut_assertok(fastboot_tcp_test_stream(stream, len, 3, &response[0][0],
					     ARRAY_SIZE(response),
					     &response_count));
	ut_asserteq(1, response_count);
	ut_assert(!strncmp(response[0], "OKAY", 4));

	/* Stream a download command and its data in differently sized chunks. */
	memcpy(stream, "FB01", 4);
	len = 4 + fastboot_tcp_test_frame(stream + 4, download,
						  sizeof(download) - 1);
	len += fastboot_tcp_test_frame(stream + len, "abc", 3);
	fastboot_init(download_buf, sizeof(download_buf));
	ut_assertok(fastboot_tcp_test_stream(stream, len, 11, &response[0][0],
					     ARRAY_SIZE(response),
					     &response_count));
	ut_asserteq(2, response_count);
	ut_assert(!strncmp(response[0], "DATA00000003", 12));
	ut_assert(!strncmp(response[1], "OKAY", 4));
	ut_asserteq_mem("abc", download_buf, sizeof(download_buf));

	return 0;
}

DM_TEST(dm_test_fastboot_tcp_stream, UTF_SCAN_FDT);

static int dm_test_fastboot_tcp_empty_download_frame(struct unit_test_state *uts)
{
	static const char download[] = "download:00000003";
	char response[2][FASTBOOT_RESPONSE_LEN];
	u8 stream[64], image[3];
	unsigned int len, response_count;

	memcpy(stream, "FB01", 4);
	len = 4 + fastboot_tcp_test_frame(stream + 4, download,
						  sizeof(download) - 1);
	len += fastboot_tcp_test_frame(stream + len, "a", 1);
	len += fastboot_tcp_test_frame(stream + len, NULL, 0);
	len += fastboot_tcp_test_frame(stream + len, "bc", 2);

	fastboot_init(image, sizeof(image));
	ut_assertok(fastboot_tcp_test_stream(stream, len, 3, &response[0][0],
					     ARRAY_SIZE(response),
					     &response_count));
	ut_asserteq(2, response_count);
	ut_assert(!strncmp(response[0], "DATA00000003", 12));
	ut_asserteq_str("OKAY", response[1]);
	ut_asserteq_mem("abc", image, sizeof(image));
	fastboot_init(NULL, 0);

	return 0;
}

DM_TEST(dm_test_fastboot_tcp_empty_download_frame, UTF_SCAN_FDT);

static int fastboot_tcp_test_oversized_command(struct unit_test_state *uts,
					       unsigned int command_len)
{
	static const char next_command[] = "getvar:version";
	static u8 stream[4 + sizeof(u64) + 4096 + sizeof(u64) +
			  sizeof(next_command) - 1];
	static u8 command[4096];
	char response[2][FASTBOOT_RESPONSE_LEN];
	unsigned int len, response_count;

	memset(command, 'x', command_len);
	memcpy(stream, "FB01", 4);
	len = 4 + fastboot_tcp_test_frame(stream + 4, command, command_len);
	len += fastboot_tcp_test_frame(stream + len, next_command,
				       sizeof(next_command) - 1);

	fastboot_init(NULL, 0);
	ut_assertok(fastboot_tcp_test_stream(stream, len, 0, &response[0][0],
					     ARRAY_SIZE(response),
					     &response_count));
	ut_asserteq(2, response_count);
	ut_asserteq_str("FAILFastboot command too long", response[0]);
	ut_asserteq_str("OKAY0.4", response[1]);

	return 0;
}

static int dm_test_fastboot_tcp_long_command(struct unit_test_state *uts)
{
	ut_assertok(fastboot_tcp_test_oversized_command(uts, FASTBOOT_COMMAND_LEN));
	ut_assertok(fastboot_tcp_test_oversized_command(uts, 4096));

	return 0;
}

DM_TEST(dm_test_fastboot_tcp_long_command, UTF_SCAN_FDT);

static int dm_test_fastboot_tcp_download_restart(struct unit_test_state *uts)
{
	static const char download[] = "download:00000004";
	char response[2][FASTBOOT_RESPONSE_LEN], boot[] = "boot";
	u8 stream[64], image[4];
	unsigned int len, response_count;

	fastboot_init(image, sizeof(image));
	memcpy(stream, "FB01", 4);
	len = 4 + fastboot_tcp_test_frame(stream + 4, download,
						  sizeof(download) - 1);
	len += fastboot_tcp_test_frame(stream + len, "old!", 4);
	ut_assertok(fastboot_tcp_test_stream(stream, len, 7, &response[0][0],
					     ARRAY_SIZE(response),
					     &response_count));
	ut_asserteq(2, response_count);
	ut_assert(!strncmp(response[0], "DATA00000004", 12));
	ut_assert(!strncmp(response[1], "OKAY", 4));
	ut_asserteq_mem("old!", image, sizeof(image));

	/* A new connection that drops a replacement cannot leave it bootable. */
	memcpy(stream, "FB01", 4);
	len = 4 + fastboot_tcp_test_frame(stream + 4, download,
						  sizeof(download) - 1);
	len += fastboot_tcp_test_frame(stream + len, "xy", 2);
	ut_assertok(fastboot_tcp_test_stream(stream, len, 11, &response[0][0],
					     ARRAY_SIZE(response),
					     &response_count));
	ut_asserteq(1, response_count);
	ut_asserteq(0, fastboot_data_remaining());
	ut_asserteq(FASTBOOT_COMMAND_BOOT,
		    fastboot_handle_command(boot, response[0]));
	ut_asserteq_str("FAILNo complete image downloaded", response[0]);

	/* A later complete transfer replaces it normally. */
	memcpy(stream, "FB01", 4);
	len = 4 + fastboot_tcp_test_frame(stream + 4, download,
						  sizeof(download) - 1);
	len += fastboot_tcp_test_frame(stream + len, "new!", 4);
	ut_assertok(fastboot_tcp_test_stream(stream, len, 5, &response[0][0],
					     ARRAY_SIZE(response),
					     &response_count));
	ut_asserteq(2, response_count);
	ut_asserteq_mem("new!", image, sizeof(image));
	ut_asserteq(FASTBOOT_COMMAND_BOOT,
		    fastboot_handle_command(boot, response[0]));
	ut_asserteq_str("OKAY", response[0]);

	fastboot_init(NULL, 0);
	return 0;
}

DM_TEST(dm_test_fastboot_tcp_download_restart, UTF_SCAN_FDT);
