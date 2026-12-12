/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * GBL EFI Boot Memory Protocol.
 *
 * Specification:
 * https://android.googlesource.com/platform/bootable/libbootloader/+/refs/heads/gbl-mainline/gbl/docs/gbl_efi_boot_memory_protocol.md
 *
 * Copyright (C) 2025-2026 The Android Open Source Project
 */

#ifndef _EFI_GBL_BOOT_MEMORY_H_
#define _EFI_GBL_BOOT_MEMORY_H_

#include <efi_api.h>
#include <efi_gbl/common.h>
#include <linux/bitops.h>

#define GBL_EFI_BOOT_MEMORY_PROTOCOL_REVISION	GBL_EFI_PROTOCOL_REVISION(1, 0)

/* 309f2874-ad59-4fd2-af5e-ce0f4ab401a6 */
#define GBL_EFI_BOOT_MEMORY_PROTOCOL_GUID \
	EFI_GUID(0x309f2874, 0xad59, 0x4fd2, \
		 0xaf, 0x5e, 0xce, 0x0f, 0x4a, 0xb4, 0x01, 0xa6)

/* Buffer type passed to get_boot_buffer() (u32) */
enum gbl_efi_boot_buffer_type {
	GBL_EFI_BOOT_BUFFER_TYPE_GENERAL_LOAD = 0,
	GBL_EFI_BOOT_BUFFER_TYPE_KERNEL,
	GBL_EFI_BOOT_BUFFER_TYPE_RAMDISK,
	GBL_EFI_BOOT_BUFFER_TYPE_FDT,
	GBL_EFI_BOOT_BUFFER_TYPE_PVMFW_DATA,
	GBL_EFI_BOOT_BUFFER_TYPE_FASTBOOT_DOWNLOAD,
};

/* Flags returned by get_partition_buffer() (u32) */
enum gbl_efi_partition_buffer_flag {
	GBL_EFI_PARTITION_BUFFER_FLAG_PRELOADED = BIT(0),
};

/**
 * struct gbl_efi_boot_memory_protocol - GBL boot memory protocol
 * @revision: protocol revision
 * @get_partition_buffer: get the buffer for a partition image
 * @sync_partition_buffer: synchronize the partition buffers
 * @get_boot_buffer: get a buffer for building boot images
 */
struct gbl_efi_boot_memory_protocol {
	aligned_u64 revision;

	efi_status_t (EFIAPI * get_partition_buffer)(struct gbl_efi_boot_memory_protocol *this,
						     const char *base_name,
						     efi_uintn_t *size,
						     void **addr, u32 *flag);
	efi_status_t (EFIAPI * sync_partition_buffer)(struct gbl_efi_boot_memory_protocol *this,
						      bool sync_preloaded);
	efi_status_t (EFIAPI * get_boot_buffer)(struct gbl_efi_boot_memory_protocol *this,
						u32 buf_type,
						efi_uintn_t *size,
						void **addr);
};

#endif /* _EFI_GBL_BOOT_MEMORY_H_ */
