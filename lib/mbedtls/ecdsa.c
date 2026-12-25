// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2026 Philippe Reynes <philippe.reynes@softathome.com>
 */

#include <linux/kernel.h>
#include <linux/errno.h>
#include <linux/string.h>
#include <linux/types.h>

#include <crypto/internal/ecdsa.h>
#include <psa/crypto.h>

static const struct {
	const char *name;
	unsigned int bits;
	psa_ecc_family_t family;
} curves[] = {
	{ "prime256v1", 256, PSA_ECC_FAMILY_SECP_R1 },
	{ "secp256r1", 256, PSA_ECC_FAMILY_SECP_R1 },
	{ "secp384r1", 384, PSA_ECC_FAMILY_SECP_R1 },
	{ "secp521r1", 521, PSA_ECC_FAMILY_SECP_R1 },
	{ "secp256k1", 256, PSA_ECC_FAMILY_SECP_K1 },
	{ "brainpoolP256r1", 256, PSA_ECC_FAMILY_BRAINPOOL_P_R1 },
	{ "brainpoolP384r1", 384, PSA_ECC_FAMILY_BRAINPOOL_P_R1 },
	{ "brainpoolP512r1", 512, PSA_ECC_FAMILY_BRAINPOOL_P_R1 },
};

int ecdsa_hash_verify(const struct ecdsa_public_key *pubkey,
		      const void *hash, size_t hash_len,
		      const void *signature, size_t sig_len)
{
	psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
	size_t len = DIV_ROUND_UP(pubkey->size_bits, 8);
	u8 point[1 + 2 * DIV_ROUND_UP(521, 8)];
	mbedtls_svc_key_id_t id;
	psa_algorithm_t alg;
	psa_status_t ret;
	unsigned int i;

	if (!pubkey->curve_name || sig_len != 2 * len)
		return -EINVAL;

	/* TF-PSA-Crypto removed curves with 224 bits or fewer. */
	if (pubkey->size_bits <= 224)
		return -EOPNOTSUPP;

	for (i = 0; i < ARRAY_SIZE(curves); i++) {
		if (curves[i].bits == pubkey->size_bits &&
		    !strcmp(curves[i].name, pubkey->curve_name))
			break;
	}
	if (i == ARRAY_SIZE(curves))
		return -EINVAL;

	switch (hash_len) {
	case 20:
		alg = PSA_ALG_ECDSA(PSA_ALG_SHA_1);
		break;
	case 32:
		alg = PSA_ALG_ECDSA(PSA_ALG_SHA_256);
		break;
	case 48:
		alg = PSA_ALG_ECDSA(PSA_ALG_SHA_384);
		break;
	case 64:
		alg = PSA_ALG_ECDSA(PSA_ALG_SHA_512);
		break;
	default:
		return -EINVAL;
	}

	if (psa_crypto_init())
		return -EIO;

	/* PSA accepts an uncompressed SEC1 point and the FIT raw r || s. */
	point[0] = 4;
	memcpy(point + 1, pubkey->x, len);
	memcpy(point + 1 + len, pubkey->y, len);
	psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_PUBLIC_KEY(curves[i].family));
	psa_set_key_bits(&attr, pubkey->size_bits);
	psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_VERIFY_HASH);
	psa_set_key_algorithm(&attr, alg);
	ret = psa_import_key(&attr, point, 1 + 2 * len, &id);
	if (ret)
		return -EKEYREJECTED;

	ret = psa_verify_hash(id, alg, hash, hash_len, signature, sig_len);
	if (psa_destroy_key(id))
		return -EIO;

	return ret ? -EINVAL : 0;
}
