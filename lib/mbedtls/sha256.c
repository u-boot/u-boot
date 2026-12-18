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
#include <u-boot/sha256.h>
#include "hash.h"

const u8 sha256_der_prefix[SHA256_DER_LEN] = {
	0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86,
	0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05,
	0x00, 0x04, 0x20
};

void sha256_starts(sha256_context *ctx)
{
	hash_start(ctx, PSA_ALG_SHA_256);
}

void
sha256_update(sha256_context *ctx, const uint8_t *input, uint32_t length)
{
	hash_check(ctx, psa_hash_update(ctx, input, length));
}

void sha256_finish(sha256_context *ctx, uint8_t digest[SHA256_SUM_LEN])
{
	hash_finish(ctx, digest, SHA256_SUM_LEN);
}

int sha256_hmac(const unsigned char *key, int keylen,
		const unsigned char *input, unsigned int ilen,
		unsigned char *output)
{
	psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
	psa_algorithm_t alg = PSA_ALG_HMAC(PSA_ALG_SHA_256);
	mbedtls_svc_key_id_t id;
	psa_status_t ret, cleanup;
	size_t len;
	u8 zero = 0;

	if (keylen < 0)
		return -EINVAL;
	ret = psa_crypto_init();
	if (ret)
		return ret;

	/* An empty HMAC key and a single zero byte pad to the same block. */
	psa_set_key_type(&attr, PSA_KEY_TYPE_HMAC);
	psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_SIGN_MESSAGE);
	psa_set_key_algorithm(&attr, alg);
	ret = psa_import_key(&attr, keylen ? key : &zero, keylen ?: 1, &id);
	if (ret)
		return ret;
	ret = psa_mac_compute(id, alg, input, ilen, output, SHA256_SUM_LEN, &len);
	cleanup = psa_destroy_key(id);
	if (!ret && len != SHA256_SUM_LEN)
		return -EIO;

	return ret ?: cleanup;
}

#if CONFIG_IS_ENABLED(HKDF_MBEDTLS)
int sha256_hkdf(const unsigned char *salt, int saltlen,
		const unsigned char *ikm, int ikmlen,
		const unsigned char *info, int infolen,
		unsigned char *output, int outputlen)
{
	psa_key_derivation_operation_t op = PSA_KEY_DERIVATION_OPERATION_INIT;
	psa_status_t ret, cleanup;

	if (saltlen < 0 || ikmlen < 0 || infolen < 0 || outputlen < 0)
		return -EINVAL;
	ret = psa_crypto_init();
	if (ret)
		return ret;
	ret = psa_key_derivation_setup(&op, PSA_ALG_HKDF(PSA_ALG_SHA_256));
	if (!ret)
		ret = psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SALT,
						     salt, saltlen);
	if (!ret)
		ret = psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SECRET,
						     ikm, ikmlen);
	if (!ret)
		ret = psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_INFO,
						     info, infolen);
	if (!ret)
		ret = psa_key_derivation_output_bytes(&op, output, outputlen);
	cleanup = psa_key_derivation_abort(&op);

	return ret ?: cleanup;
}
#endif
