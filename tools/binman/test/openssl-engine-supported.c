// SPDX-License-Identifier: GPL-2.0+
#include "../../../include/u-boot/openssl-engine.h"

int main(void)
{
#ifdef OSSL_ENGINE_SUPPORTED
	return 0;
#else
	return 1;
#endif
}
