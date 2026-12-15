// SPDX-License-Identifier: GPL-2.0+
#include <dm.h>
#include <rng.h>
#include <psa/crypto.h>

psa_status_t mbedtls_psa_external_get_random(mbedtls_psa_external_random_context_t *ctx,
					     u8 *out, size_t size, size_t *len)
{
	struct udevice *dev;

	*len = 0;
	if (!CONFIG_IS_ENABLED(DM_RNG) ||
	    uclass_get_device(UCLASS_RNG, 0, &dev) ||
	    dm_rng_read(dev, out, size))
		return PSA_ERROR_INSUFFICIENT_ENTROPY;

	*len = size;
	return PSA_SUCCESS;
}
