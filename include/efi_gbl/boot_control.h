/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * GBL EFI Boot Control Protocol.
 *
 * Specification:
 * https://android.googlesource.com/platform/bootable/libbootloader/+/refs/heads/gbl-mainline/gbl/docs/gbl_efi_boot_control_protocol.md
 *
 * Copyright (C) 2024-2026 The Android Open Source Project
 */

#ifndef _EFI_GBL_BOOT_CONTROL_H_
#define _EFI_GBL_BOOT_CONTROL_H_

#include <efi_api.h>
#include <efi_gbl/common.h>

#define GBL_EFI_BOOT_CONTROL_PROTOCOL_REVISION	GBL_EFI_PROTOCOL_REVISION(1, 0)

/* d382db1b-9ac2-11f0-84c7-047bcba96019 */
#define GBL_EFI_BOOT_CONTROL_PROTOCOL_GUID \
	EFI_GUID(0xd382db1b, 0x9ac2, 0x11f0, \
		 0x84, 0xc7, 0x04, 0x7b, 0xcb, 0xa9, 0x60, 0x19)

/* Values of gbl_efi_slot_info.unbootable_reason (u8) */
enum gbl_efi_unbootable_reason {
	GBL_EFI_UNBOOTABLE_REASON_UNKNOWN_REASON = 0,
	GBL_EFI_UNBOOTABLE_REASON_NO_MORE_TRIES,
	GBL_EFI_UNBOOTABLE_REASON_SYSTEM_UPDATE,
	GBL_EFI_UNBOOTABLE_REASON_USER_REQUESTED,
	GBL_EFI_UNBOOTABLE_REASON_VERIFICATION_FAILURE,
};

/* Result of get_one_shot_boot_mode() (u32) */
enum gbl_efi_one_shot_boot_mode {
	GBL_EFI_ONE_SHOT_BOOT_MODE_NONE = 0,
	GBL_EFI_ONE_SHOT_BOOT_MODE_BOOTLOADER,
	GBL_EFI_ONE_SHOT_BOOT_MODE_RECOVERY,
};

/**
 * struct gbl_efi_slot_info - A/B slot information
 * @suffix: slot suffix, a single UTF-8 encoded character
 * @unbootable_reason: enum gbl_efi_unbootable_reason value
 * @priority: slot priority
 * @remaining_tries: number of remaining boot attempts
 * @successful: 1 if the slot has booted successfully
 */
struct gbl_efi_slot_info {
	u32 suffix;
	u8 unbootable_reason;
	u8 priority;
	u8 remaining_tries;
	u8 successful;
};

/**
 * struct gbl_efi_loaded_os - OS images loaded by GBL
 * @kernel_size: size of the kernel in bytes
 * @kernel: physical address of the kernel
 * @ramdisk_size: size of the ramdisk in bytes
 * @ramdisk: physical address of the ramdisk
 * @device_tree_size: size of the device tree in bytes
 * @device_tree: physical address of the device tree
 * @reserved: reserved for future use
 */
struct gbl_efi_loaded_os {
	efi_uintn_t kernel_size;
	efi_physical_addr_t __aligned(8) kernel;
	efi_uintn_t ramdisk_size;
	efi_physical_addr_t __aligned(8) ramdisk;
	efi_uintn_t device_tree_size;
	efi_physical_addr_t __aligned(8) device_tree;
	aligned_u64 reserved[8];
};

/**
 * struct gbl_efi_boot_control_protocol - GBL boot control protocol
 * @revision: protocol revision
 * @get_slot_count: get the number of slots
 * @get_slot_info: get information about a slot
 * @get_current_slot: get information about the current slot
 * @set_active_slot: set the active slot
 * @get_one_shot_boot_mode: get the one-shot boot mode
 * @handle_loaded_os: handle the loaded OS images
 */
struct gbl_efi_boot_control_protocol {
	aligned_u64 revision;

	efi_status_t (EFIAPI * get_slot_count)(struct gbl_efi_boot_control_protocol *this,
					       u8 *slot_count);
	efi_status_t (EFIAPI * get_slot_info)(struct gbl_efi_boot_control_protocol *this,
					      u8 index,
					      struct gbl_efi_slot_info *info);
	efi_status_t (EFIAPI * get_current_slot)(struct gbl_efi_boot_control_protocol *this,
						 struct gbl_efi_slot_info *info);
	efi_status_t (EFIAPI * set_active_slot)(struct gbl_efi_boot_control_protocol *this,
						u8 index);
	efi_status_t (EFIAPI * get_one_shot_boot_mode)(struct gbl_efi_boot_control_protocol *this,
						       u32 *mode);
	efi_status_t (EFIAPI * handle_loaded_os)(struct gbl_efi_boot_control_protocol *this,
						 const struct gbl_efi_loaded_os *os);
};

#endif /* _EFI_GBL_BOOT_CONTROL_H_ */
