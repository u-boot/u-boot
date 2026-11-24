/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * GBL EFI Android Virtualization Framework (AVF) Protocol.
 *
 * Specification:
 * https://android.googlesource.com/platform/bootable/libbootloader/+/refs/heads/gbl-mainline/gbl/docs/gbl_efi_avf_protocol.md
 *
 * Copyright (C) 2025-2026 The Android Open Source Project
 */

#ifndef _EFI_GBL_AVF_H_
#define _EFI_GBL_AVF_H_

#include <efi_api.h>
#include <efi_gbl/common.h>

#define GBL_EFI_AVF_PROTOCOL_REVISION	GBL_EFI_PROTOCOL_REVISION(1, 0)

/* e7f1c4a6-0a52-4f61-bd98-9e60b559452a */
#define GBL_EFI_AVF_PROTOCOL_GUID \
	EFI_GUID(0xe7f1c4a6, 0x0a52, 0x4f61, \
		 0xbd, 0x98, 0x9e, 0x60, 0xb5, 0x59, 0x45, 0x2a)

/**
 * struct gbl_efi_avf_protocol - GBL AVF protocol
 * @revision: protocol revision
 * @read_vendor_dice_handover: read the vendor DICE handover
 * @read_secretkeeper_public_key: read the Secretkeeper public key
 */
struct gbl_efi_avf_protocol {
	aligned_u64 revision;

	efi_status_t (EFIAPI * read_vendor_dice_handover)(struct gbl_efi_avf_protocol *this,
							  efi_uintn_t *handover_size,
							  u8 *handover);
	efi_status_t (EFIAPI * read_secretkeeper_public_key)(struct gbl_efi_avf_protocol *this,
							     efi_uintn_t *public_key_size,
							     u8 *public_key);
};

#endif /* _EFI_GBL_AVF_H_ */
