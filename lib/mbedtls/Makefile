# SPDX-License-Identifier: GPL-2.0+
#
# Copyright (c) 2024 Linaro Limited
# Author: Raymond Mao <raymond.mao@linaro.org>

MBEDTLS_LIB_DIR = external/mbedtls/library

# shim layer for hash
obj-$(CONFIG_$(PHASE_)MD5_MBEDTLS) += md5.o
obj-$(CONFIG_$(PHASE_)SHA1_MBEDTLS) += sha1.o
obj-$(CONFIG_$(PHASE_)SHA256_MBEDTLS) += sha256.o
obj-$(CONFIG_$(PHASE_)SHA512_MBEDTLS) += sha512.o

# shim layer for ecdsa verify
obj-$(CONFIG_$(PHASE_)ECDSA_VERIFY_MBEDTLS) += ecdsa.o

# x509 libraries
obj-$(CONFIG_$(PHASE_)ASYMMETRIC_PUBLIC_KEY_MBEDTLS) += \
	public_key.o
obj-$(CONFIG_$(PHASE_)X509_CERTIFICATE_PARSER_MBEDTLS) += \
	x509_cert_parser.o
obj-$(CONFIG_$(PHASE_)PKCS7_MESSAGE_PARSER_MBEDTLS) += pkcs7_parser.o
obj-$(CONFIG_$(PHASE_)MSCODE_PARSER_MBEDTLS) += mscode_parser.o
obj-$(CONFIG_$(PHASE_)RSA_PUBLIC_KEY_PARSER_MBEDTLS) += rsa_helper.o

psa := external/mbedtls/tf-psa-crypto
builtin := $(psa)/drivers/builtin/src

ccflags-y += -I$(srctree)/$(src)/$(MBEDTLS_LIB_DIR)
ccflags-y += $(addprefix -I$(srctree)/$(src)/$(psa)/,core dispatch utilities extras platform drivers/builtin/src)

obj-y += rng.o
obj-y += $(addprefix $(psa)/core/,psa_crypto.o psa_crypto_client.o \
	psa_crypto_slot_management.o psa_crypto_driver_wrappers_no_static.o \
	psa_crypto_random.o psa_util.o tf_psa_crypto_config.o)
obj-y += $(psa)/platform/platform_util.o $(psa)/utilities/constant_time.o
obj-y += $(builtin)/psa_crypto_hash.o
ifndef CONFIG_$(PHASE_)MBEDTLS_LIB_HASHING_ALT
obj-$(CONFIG_$(PHASE_)MD5) += $(builtin)/md5.o
obj-$(CONFIG_$(PHASE_)SHA1) += $(builtin)/sha1.o
obj-$(CONFIG_$(PHASE_)SHA256) += $(builtin)/sha256.o
obj-$(CONFIG_$(PHASE_)SHA512) += $(builtin)/sha512.o
endif
obj-$(CONFIG_$(PHASE_)SHA256) += $(builtin)/psa_crypto_mac.o

obj-$(CONFIG_$(PHASE_)ASN1_DECODER_MBEDTLS) += \
	$(addprefix $(psa)/utilities/,asn1parse.o asn1write.o oid.o) \
	$(psa)/extras/md.o $(builtin)/psa_util_internal.o
obj-$(CONFIG_$(PHASE_)ASYMMETRIC_PUBLIC_KEY_MBEDTLS) += \
	$(addprefix $(psa)/extras/,pk.o pk_wrap.o pkparse.o pkwrite.o)
obj-$(CONFIG_$(PHASE_)RSA_PUBLIC_KEY_PARSER_MBEDTLS) += \
	$(addprefix $(builtin)/,rsa.o rsa_alt_helpers.o psa_crypto_rsa.o) \
	$(psa)/extras/pk_rsa.o
ifneq ($(filter y,$(CONFIG_$(PHASE_)RSA_PUBLIC_KEY_PARSER_MBEDTLS) $(CONFIG_$(PHASE_)ECC_MBEDTLS)),)
obj-y += $(addprefix $(builtin)/,bignum.o bignum_core.o bignum_mod.o bignum_mod_raw.o)
endif
obj-$(CONFIG_$(PHASE_)ECC_MBEDTLS) += $(psa)/extras/pk_ecc.o \
	$(addprefix $(builtin)/,ecp.o ecp_curves.o ecp_curves_new.o psa_crypto_ecp.o)
obj-$(CONFIG_$(PHASE_)ECDSA_MBEDTLS) += $(builtin)/ecdsa.o
obj-$(CONFIG_$(PHASE_)X509_CERTIFICATE_PARSER_MBEDTLS) += \
	$(addprefix $(MBEDTLS_LIB_DIR)/,mbedtls_config.o x509.o x509_oid.o x509_crl.o x509_crt.o)
obj-$(CONFIG_$(PHASE_)PKCS7_MESSAGE_PARSER_MBEDTLS) += $(MBEDTLS_LIB_DIR)/pkcs7.o
obj-$(CONFIG_$(PHASE_)MBEDTLS_LIB_TLS) += \
	$(addprefix $(MBEDTLS_LIB_DIR)/,ssl_ciphersuites.o ssl_client.o \
	ssl_msg.o ssl_tls.o ssl_tls12_client.o ssl_debug_helpers_generated.o) \
	$(addprefix $(builtin)/,aes.o gcm.o block_cipher.o cipher.o cipher_wrap.o \
	psa_crypto_cipher.o psa_crypto_aead.o)
