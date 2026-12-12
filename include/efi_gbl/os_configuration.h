/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * GBL EFI OS Configuration Protocol.
 *
 * Specification:
 * https://android.googlesource.com/platform/bootable/libbootloader/+/refs/heads/gbl-mainline/gbl/docs/gbl_efi_os_configuration_protocol.md
 *
 * Copyright (C) 2024-2026 The Android Open Source Project
 */

#ifndef _EFI_GBL_OS_CONFIGURATION_H_
#define _EFI_GBL_OS_CONFIGURATION_H_

#include <efi_api.h>
#include <efi_gbl/common.h>

#define GBL_EFI_OS_CONFIGURATION_PROTOCOL_REVISION \
	GBL_EFI_PROTOCOL_REVISION(1, 1)

/* dda0d135-aa5b-42ff-85ac-e3ad6efb4619 */
#define GBL_EFI_OS_CONFIGURATION_PROTOCOL_GUID \
	EFI_GUID(0xdda0d135, 0xaa5b, 0x42ff, \
		 0x85, 0xac, 0xe3, 0xad, 0x6e, 0xfb, 0x46, 0x19)

/* Values of gbl_efi_device_tree_metadata.type (u32) */
enum gbl_efi_device_tree_type {
	GBL_EFI_DEVICE_TREE_TYPE_DEVICE_TREE = 0,
	GBL_EFI_DEVICE_TREE_TYPE_OVERLAY,
	GBL_EFI_DEVICE_TREE_TYPE_PVM_DA_OVERLAY,
};

/* Values of gbl_efi_device_tree_metadata.source (u32) */
enum gbl_efi_device_tree_source {
	GBL_EFI_DEVICE_TREE_SOURCE_BOOT = 0,
	GBL_EFI_DEVICE_TREE_SOURCE_VENDOR_BOOT,
	GBL_EFI_DEVICE_TREE_SOURCE_DTBO,
	GBL_EFI_DEVICE_TREE_SOURCE_DTB,
};

/**
 * struct gbl_efi_device_tree_metadata - device tree metadata
 * @source: enum gbl_efi_device_tree_source value
 * @type: enum gbl_efi_device_tree_type value
 * @id: device tree ID
 * @rev: device tree revision
 * @custom_size: size of @custom in bytes
 * @custom: vendor-specific metadata
 */
struct gbl_efi_device_tree_metadata {
	u32 source;
	u32 type;
	u32 id;
	u32 rev;
	efi_uintn_t custom_size;
	const u8 *custom;
};

/**
 * struct gbl_efi_verified_device_tree - device tree verified by GBL
 * @metadata: device tree metadata
 * @device_tree: device tree or overlay (8-byte aligned)
 * @selected: set by firmware to use this device tree
 */
struct gbl_efi_verified_device_tree {
	struct gbl_efi_device_tree_metadata metadata;
	const void *device_tree;
	bool selected;
};

/**
 * struct gbl_efi_os_configuration_protocol - GBL OS configuration protocol
 * @revision: protocol revision
 * @fixup_bootconfig: get the bootconfig fixups
 * @select_device_trees: select the device trees and overlays to use
 * @select_fit_configuration: select the FIT configuration to use
 * @fixup_kernel_commandline: get the kernel command line fixups (since 1.1)
 */
struct gbl_efi_os_configuration_protocol {
	aligned_u64 revision;

	efi_status_t (EFIAPI * fixup_bootconfig)(struct gbl_efi_os_configuration_protocol *this,
						 efi_uintn_t bootconfig_size,
						 const char *bootconfig,
						 efi_uintn_t *fixup_buffer_size,
						 char *fixup);
	efi_status_t (EFIAPI * select_device_trees)
			(struct gbl_efi_os_configuration_protocol *this,
			 efi_uintn_t num_device_trees,
			 struct gbl_efi_verified_device_tree *device_trees);
	efi_status_t (EFIAPI * select_fit_configuration)
			(struct gbl_efi_os_configuration_protocol *this,
			 efi_uintn_t fit_size, const u8 *fit,
			 efi_uintn_t metadata_size, const u8 *metadata,
			 efi_uintn_t *selected_configuration_offset);
	efi_status_t (EFIAPI * fixup_kernel_commandline)
			(struct gbl_efi_os_configuration_protocol *this,
			 efi_uintn_t commandline_size,
			 const char *commandline,
			 efi_uintn_t *fixup_buffer_size,
			 char *fixup);
};

#endif /* _EFI_GBL_OS_CONFIGURATION_H_ */
