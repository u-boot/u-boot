/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * GBL EFI Debug Protocol.
 *
 * Specification:
 * https://android.googlesource.com/platform/bootable/libbootloader/+/refs/heads/gbl-mainline/gbl/docs/gbl_efi_debug_protocol.md
 *
 * Copyright (C) 2025-2026 The Android Open Source Project
 */

#ifndef _EFI_GBL_DEBUG_H_
#define _EFI_GBL_DEBUG_H_

#include <efi_api.h>
#include <efi_gbl/common.h>

#define GBL_EFI_DEBUG_PROTOCOL_REVISION	GBL_EFI_PROTOCOL_REVISION(1, 0)

/* 98ca3da1-c1ac-4402-9c16-7558d3ed5705 */
#define GBL_EFI_DEBUG_PROTOCOL_GUID \
	EFI_GUID(0x98ca3da1, 0xc1ac, 0x4402, \
		 0x9c, 0x16, 0x75, 0x58, 0xd3, 0xed, 0x57, 0x05)

/* Error tag passed to fatal_error() (u64) */
enum gbl_efi_debug_error_tag {
	GBL_EFI_DEBUG_ERROR_TAG_ASSERTION_ERROR = 0,
	GBL_EFI_DEBUG_ERROR_TAG_PARTITION,
	GBL_EFI_DEBUG_ERROR_TAG_LOAD_IMAGE,
	GBL_EFI_DEBUG_ERROR_TAG_BOOT_ERROR,
};

/**
 * struct gbl_efi_debug_protocol - GBL debug protocol
 * @revision: protocol revision
 * @fatal_error: report a fatal error
 */
struct gbl_efi_debug_protocol {
	aligned_u64 revision;

	efi_status_t (EFIAPI * fatal_error)(struct gbl_efi_debug_protocol *this,
					    const void *frame_ptr, u64 tag);
};

#endif /* _EFI_GBL_DEBUG_H_ */
