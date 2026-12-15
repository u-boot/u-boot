// SPDX-License-Identifier: GPL-2.0+
/* Exercise the U-Boot hash API across PSA operation boundaries. */
#include <command.h>
#include <test/lib.h>
#include <test/test.h>
#include <test/ut.h>
#include <u-boot/sha256.h>

static int lib_test_mbedtls_sha256(struct unit_test_state *uts)
{
	static const u8 empty[] = {
		0xe3, 0xb0, 0xc4, 0x42, 0x98, 0xfc, 0x1c, 0x14,
		0x9a, 0xfb, 0xf4, 0xc8, 0x99, 0x6f, 0xb9, 0x24,
		0x27, 0xae, 0x41, 0xe4, 0x64, 0x9b, 0x93, 0x4c,
		0xa4, 0x95, 0x99, 0x1b, 0x78, 0x52, 0xb8, 0x55,
	};
	u8 actual[SHA256_SUM_LEN], expected[SHA256_SUM_LEN];
	u8 input[129] = { 1, 2, 3 };
	sha256_context ctx;
	size_t len;
	int i;

	sha256_starts(&ctx);
	sha256_update(&ctx, input, 0);
	sha256_finish(&ctx, actual);
	ut_asserteq_mem(empty, actual, sizeof(empty));

	/* Force an error and restart with the same operation storage. */
	sha256_starts(&ctx);
	ut_asserteq(PSA_ERROR_BUFFER_TOO_SMALL,
		    psa_hash_finish(&ctx, actual, 1, &len));
	ut_assertok(psa_hash_abort(&ctx));

	ut_assertok(psa_hash_compute(PSA_ALG_SHA_256, input, sizeof(input),
				     expected, sizeof(expected), &len));
	ut_asserteq(sizeof(expected), len);
	for (i = 63; i <= 65; i++) {
		sha256_starts(&ctx);
		sha256_update(&ctx, input, i);
		sha256_update(&ctx, input + i, sizeof(input) - i);
		sha256_finish(&ctx, actual);
		ut_asserteq_mem(expected, actual, sizeof(expected));
	}

	return 0;
}

LIB_TEST(lib_test_mbedtls_sha256, 0);

#if CONFIG_IS_ENABLED(PKCS7_MESSAGE_PARSER_MBEDTLS)
#include <crypto/pkcs7.h>
#include <linux/err.h>

static int lib_test_mbedtls_bad_pkcs7(struct unit_test_state *uts)
{
	static const u8 truncated[] = { 0x30, 0x03, 0x02, 0x01 };
	struct pkcs7_message *msg;

	msg = pkcs7_parse_message(truncated, sizeof(truncated));
	ut_assert(IS_ERR(msg));
	ut_asserteq(-EBADMSG, PTR_ERR(msg));

	return 0;
}

LIB_TEST(lib_test_mbedtls_bad_pkcs7, 0);
#endif
