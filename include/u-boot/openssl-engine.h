/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef __U_BOOT_OPENSSL_ENGINE_H__
#define __U_BOOT_OPENSSL_ENGINE_H__

#include <openssl/opensslconf.h>

#if OPENSSL_VERSION_NUMBER < 0x40000000L && !defined(OPENSSL_NO_ENGINE)
# define OSSL_ENGINE_SUPPORTED
# include <openssl/engine.h>
#endif
#endif
