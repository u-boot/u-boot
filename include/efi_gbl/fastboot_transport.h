/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * GBL EFI Fastboot Transport Protocol.
 *
 * Specification:
 * https://android.googlesource.com/platform/bootable/libbootloader/+/refs/heads/gbl-mainline/gbl/docs/gbl_efi_fastboot_transport_protocol.md
 *
 * Copyright (C) 2024-2026 The Android Open Source Project
 */

#ifndef _EFI_GBL_FASTBOOT_TRANSPORT_H_
#define _EFI_GBL_FASTBOOT_TRANSPORT_H_

#include <efi_api.h>
#include <efi_gbl/common.h>

#define GBL_EFI_FASTBOOT_TRANSPORT_PROTOCOL_REVISION \
	GBL_EFI_PROTOCOL_REVISION(1, 0)

/* edade92c-5c48-440d-849c-e2a0c7e55143 */
#define GBL_EFI_FASTBOOT_TRANSPORT_PROTOCOL_GUID \
	EFI_GUID(0xedade92c, 0x5c48, 0x440d, \
		 0x84, 0x9c, 0xe2, 0xa0, 0xc7, 0xe5, 0x51, 0x43)

/* Receive mode passed to receive() (u32) */
enum gbl_efi_fastboot_rx_mode {
	GBL_EFI_FASTBOOT_RX_MODE_SINGLE_PACKET = 0,
	GBL_EFI_FASTBOOT_RX_MODE_FIXED_LENGTH = 1,
};

/**
 * struct gbl_efi_fastboot_transport_protocol - GBL fastboot transport protocol
 * @revision: protocol revision
 * @description: transport name (NUL-terminated)
 * @start: start the transport
 * @stop: stop the transport
 * @receive: receive data from the host
 * @send: send data to the host
 * @flush: wait for pending sends to complete
 */
struct gbl_efi_fastboot_transport_protocol {
	aligned_u64 revision;
	const char *description;

	efi_status_t (EFIAPI * start)(struct gbl_efi_fastboot_transport_protocol *this);
	efi_status_t (EFIAPI * stop)(struct gbl_efi_fastboot_transport_protocol *this);
	efi_status_t (EFIAPI * receive)(struct gbl_efi_fastboot_transport_protocol *this,
					efi_uintn_t *buffer_size, void *buffer,
					u32 mode);
	efi_status_t (EFIAPI * send)(struct gbl_efi_fastboot_transport_protocol *this,
				     efi_uintn_t *buffer_size,
				     const void *buffer);
	efi_status_t (EFIAPI * flush)(struct gbl_efi_fastboot_transport_protocol *this);
};

#endif /* _EFI_GBL_FASTBOOT_TRANSPORT_H_ */
