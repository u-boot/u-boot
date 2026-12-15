// SPDX-License-Identifier: GPL-2.0+
/*
 * Hash shim layer on MbedTLS Crypto library
 *
 * Copyright (c) 2024 Linaro Limited
 * Author: Raymond Mao <raymond.mao@linaro.org>
 */
#ifndef USE_HOSTCC
#include <cyclic.h>
#endif /* USE_HOSTCC */
#include <compiler.h>
#include <u-boot/sha512.h>
#include "hash.h"

const u8 sha384_der_prefix[SHA384_DER_LEN] = {
	0x30, 0x41, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86,
	0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x02, 0x05,
	0x00, 0x04, 0x30
};

const u8 sha512_der_prefix[SHA512_DER_LEN] = {
	0x30, 0x51, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86,
	0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x03, 0x05,
	0x00, 0x04, 0x40
};

void sha384_starts(sha512_context *ctx)
{
	hash_start(ctx, PSA_ALG_SHA_384);
}

void
sha384_update(sha512_context *ctx, const uint8_t *input, uint32_t length)
{
	hash_check(ctx, psa_hash_update(ctx, input, length));
}

void sha384_finish(sha512_context *ctx, uint8_t digest[SHA384_SUM_LEN])
{
	hash_finish(ctx, digest, SHA384_SUM_LEN);
}

void sha384_csum_wd(const unsigned char *input, unsigned int length,
		    unsigned char *output, unsigned int chunk_sz)
{
	sha512_context ctx;

	sha384_starts(&ctx);
	sha384_update(&ctx, input, length);
	sha384_finish(&ctx, output);
}

void sha512_starts(sha512_context *ctx)
{
	hash_start(ctx, PSA_ALG_SHA_512);
}

void
sha512_update(sha512_context *ctx, const uint8_t *input, uint32_t length)
{
	hash_check(ctx, psa_hash_update(ctx, input, length));
}

void sha512_finish(sha512_context *ctx, uint8_t digest[SHA512_SUM_LEN])
{
	hash_finish(ctx, digest, SHA512_SUM_LEN);
}

void sha512_csum_wd(const unsigned char *input, unsigned int ilen,
		    unsigned char *output, unsigned int chunk_sz)
{
	sha512_context ctx;

	sha512_starts(&ctx);

	if (IS_ENABLED(CONFIG_HW_WATCHDOG) || IS_ENABLED(CONFIG_WATCHDOG)) {
		const unsigned char *curr = input;
		const unsigned char *end = input + ilen;
		int chunk;

		while (curr < end) {
			chunk = end - curr;
			if (chunk > chunk_sz)
				chunk = chunk_sz;
			sha512_update(&ctx, curr, chunk);
			curr += chunk;
			schedule();
		}
	} else {
		sha512_update(&ctx, input, ilen);
	}

	sha512_finish(&ctx, output);
}
