// SPDX-License-Identifier: GPL-2.0+
/*
 * RSA helper functions using MbedTLS
 *
 * Copyright (c) 2024 Linaro Limited
 * Author: Raymond Mao <raymond.mao@linaro.org>
 */

#include <linux/err.h>
#include <crypto/internal/rsa.h>
#include <mbedtls/pk.h>
#include <mbedtls/asn1.h>

/**
 * rsa_parse_pub_key() - decodes the BER encoded buffer and stores in the
 *                       provided struct rsa_key, pointers to the raw key as is,
 *                       so that the caller can copy it or MPI parse it, etc.
 *
 * @rsa_key:	struct rsa_key key representation
 * @key:	key in BER format
 * @key_len:	length of key
 *
 * Return:	0 on success or error code in case of error
 */
int rsa_parse_pub_key(struct rsa_key *rsa_key, const void *key,
		      unsigned int key_len)
{
	mbedtls_pk_context pk;
	unsigned char *p, *buf;
	const unsigned char *end;
	size_t len, size;
	int ret;

	if (psa_crypto_init())
		return -EIO;

	mbedtls_pk_init(&pk);
	ret = mbedtls_pk_parse_public_key(&pk, key, key_len);
	if (ret) {
		ret = -EINVAL;
		goto out;
	}
	if (mbedtls_pk_get_key_type(&pk) != PSA_KEY_TYPE_RSA_PUBLIC_KEY) {
		ret = -EKEYREJECTED;
		goto out;
	}

	/* PSA exports a validated PKCS#1 RSAPublicKey (modulus, exponent). */
	size = PSA_KEY_EXPORT_RSA_PUBLIC_KEY_MAX_SIZE(mbedtls_pk_get_bitlen(&pk));
	buf = kmalloc(size, GFP_KERNEL);
	if (!buf) {
		ret = -ENOMEM;
		goto out;
	}
	ret = -EINVAL;
	if (mbedtls_pk_write_pubkey_psa(&pk, buf, size, &len))
		goto free_buf;
	p = buf;
	end = p + len;
	if (mbedtls_asn1_get_tag(&p, end, &len, MBEDTLS_ASN1_CONSTRUCTED |
				 MBEDTLS_ASN1_SEQUENCE) || len != end - p)
		goto free_buf;
	if (mbedtls_asn1_get_tag(&p, end, &len, MBEDTLS_ASN1_INTEGER) || !len)
		goto free_buf;
	if (!*p) {
		p++;
		len--;
	}
	rsa_key->n = kmemdup(p, len, GFP_KERNEL);
	if (!rsa_key->n) {
		ret = -ENOMEM;
		goto free_buf;
	}
	rsa_key->n_sz = len;
	p += len;
	if (mbedtls_asn1_get_tag(&p, end, &len, MBEDTLS_ASN1_INTEGER) ||
	    !len || len != end - p)
		goto free_n;
	if (!*p) {
		p++;
		len--;
	}
	rsa_key->e = kmemdup(p, len, GFP_KERNEL);
	if (!rsa_key->e) {
		ret = -ENOMEM;
		goto free_n;
	}
	rsa_key->e_sz = len;
	ret = 0;
	goto free_buf;

free_n:
	kfree(rsa_key->n);
free_buf:
	kfree(buf);
out:
	mbedtls_pk_free(&pk);
	return ret;
}
