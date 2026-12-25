/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef UBOOT_PSA_HASH_H
#define UBOOT_PSA_HASH_H

#include <vsprintf.h>
#include <psa/crypto.h>

/* The legacy void entry points must never return an invalid digest. */
static inline void hash_check(psa_hash_operation_t *op, psa_status_t status)
{
	if (status != PSA_SUCCESS) {
		psa_hash_abort(op);
		panic("PSA hash failed (%d)", (int)status);
	}
}

static inline void hash_start(psa_hash_operation_t *op, psa_algorithm_t alg)
{
	*op = psa_hash_operation_init();
	hash_check(op, psa_crypto_init());
	hash_check(op, psa_hash_setup(op, alg));
}

static inline void hash_finish(psa_hash_operation_t *op, u8 *out, size_t size)
{
	size_t len;

	hash_check(op, psa_hash_finish(op, out, size, &len));
	if (len != size)
		panic("Incorrect PSA digest length");
}
#endif
