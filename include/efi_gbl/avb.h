/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * GBL EFI Android Verified Boot (AVB) Protocol.
 *
 * Specification:
 * https://android.googlesource.com/platform/bootable/libbootloader/+/refs/heads/gbl-mainline/gbl/docs/gbl_efi_avb_protocol.md
 *
 * Copyright (C) 2024-2026 The Android Open Source Project
 */

#ifndef _EFI_GBL_AVB_H_
#define _EFI_GBL_AVB_H_

#include <efi_api.h>
#include <efi_gbl/common.h>
#include <linux/bitops.h>

#define GBL_EFI_AVB_PROTOCOL_REVISION	GBL_EFI_PROTOCOL_REVISION(1, 0)

/* 6bc66b9a-d5c9-4c02-9da9-50af198d912c */
#define GBL_EFI_AVB_PROTOCOL_GUID \
	EFI_GUID(0x6bc66b9a, 0xd5c9, 0x4c02, \
		 0x9d, 0xa9, 0x50, 0xaf, 0x19, 0x8d, 0x91, 0x2c)

/* Bits returned by read_device_status() */
#define GBL_EFI_AVB_DEVICE_STATUS_UNLOCKED		BIT_ULL(0)
#define GBL_EFI_AVB_DEVICE_STATUS_DM_VERITY_FAILED	BIT_ULL(1)
#define GBL_EFI_AVB_DEVICE_STATUS_UNLOCKED_CRITICAL	BIT_ULL(2)
#define GBL_EFI_AVB_DEVICE_STATUS_UNLOCKABLE		BIT_ULL(3)

/* Bits of gbl_efi_avb_verification_result.color_flags */
#define GBL_EFI_AVB_BOOT_COLOR_RED			BIT_ULL(0)
#define GBL_EFI_AVB_BOOT_COLOR_ORANGE			BIT_ULL(1)
#define GBL_EFI_AVB_BOOT_COLOR_YELLOW			BIT_ULL(2)
#define GBL_EFI_AVB_BOOT_COLOR_GREEN			BIT_ULL(3)
#define GBL_EFI_AVB_BOOT_COLOR_RED_EIO			BIT_ULL(4)

/* Bits of gbl_efi_avb_partition_attributes.flags */
#define GBL_EFI_AVB_PARTITION_FLAG_VERIFY		BIT_ULL(0)
#define GBL_EFI_AVB_PARTITION_FLAG_VERIFY_IF_EXISTS	BIT_ULL(1)
#define GBL_EFI_AVB_PARTITION_FLAG_FLASH_CRITICAL	BIT_ULL(2)
#define GBL_EFI_AVB_PARTITION_FLAG_FDR			BIT_ULL(3)

/* Result of validate_vbmeta_public_key() (u32) */
enum gbl_efi_avb_key_validation_status {
	GBL_EFI_AVB_KEY_VALIDATION_STATUS_INVALID = 0,
	GBL_EFI_AVB_KEY_VALIDATION_STATUS_VALID_CUSTOM_KEY,
	GBL_EFI_AVB_KEY_VALIDATION_STATUS_VALID,
};

/* Lock type passed to write_lock_state() (u8) */
enum gbl_efi_avb_lock_type {
	GBL_EFI_AVB_LOCK_TYPE_DEVICE = 0,
	GBL_EFI_AVB_LOCK_TYPE_CRITICAL,
};

/* Lock state passed to write_lock_state() (u8) */
enum gbl_efi_avb_lock_state {
	GBL_EFI_AVB_LOCK_STATE_UNLOCKED = 0,
	GBL_EFI_AVB_LOCK_STATE_LOCKED,
};

/**
 * struct gbl_efi_avb_partition_attributes - AVB attributes of a partition
 * @base_name_len: in: size of @base_name; out: length of the name
 * @base_name: slotless partition name (UTF-8, need not be NUL-terminated)
 * @flags: GBL_EFI_AVB_PARTITION_FLAG_* bits
 */
struct gbl_efi_avb_partition_attributes {
	efi_uintn_t base_name_len;
	char *base_name;
	aligned_u64 flags;
};

/**
 * struct gbl_efi_avb_loaded_partition - partition verified by AVB
 * @base_name: slotless partition name (UTF-8, NUL-terminated)
 * @data_size: size of @data in bytes
 * @data: partition data
 */
struct gbl_efi_avb_loaded_partition {
	const char *base_name;
	efi_uintn_t data_size;
	const u8 *data;
};

/**
 * struct gbl_efi_avb_property - vbmeta property
 * @base_partition_name: slotless partition name (UTF-8, NUL-terminated)
 * @key: property key (UTF-8, NUL-terminated)
 * @value_size: size of @value in bytes, excluding the NUL terminator
 * @value: property value
 */
struct gbl_efi_avb_property {
	const char *base_partition_name;
	const char *key;
	efi_uintn_t value_size;
	const u8 *value;
};

/**
 * struct gbl_efi_avb_verification_result - AVB verification result
 * @color_flags: GBL_EFI_AVB_BOOT_COLOR_* bits
 * @digest: vbmeta digest (NUL-terminated hex string), may be NULL on failure
 * @num_partitions: number of entries in @partitions
 * @partitions: verified partitions
 * @num_properties: number of entries in @properties
 * @properties: vbmeta properties
 * @reserved: reserved for future use
 */
struct gbl_efi_avb_verification_result {
	aligned_u64 color_flags;
	const char *digest;
	efi_uintn_t num_partitions;
	const struct gbl_efi_avb_loaded_partition *partitions;
	efi_uintn_t num_properties;
	const struct gbl_efi_avb_property *properties;
	aligned_u64 reserved[8];
};

/**
 * struct gbl_efi_avb_protocol - GBL AVB protocol
 * @revision: protocol revision
 * @read_partition_attributes: read partitions that need special handling
 * @read_device_status: read the device lock and dm-verity status
 * @validate_vbmeta_public_key: validate the vbmeta public key
 * @read_rollback_index: read a rollback index
 * @write_rollback_index: write a rollback index
 * @read_persistent_value: read a persistent value
 * @write_persistent_value: write a persistent value
 * @handle_verification_result: handle the AVB verification result
 * @write_lock_state: lock or unlock the device or critical lock
 * @factory_data_reset: perform a factory data reset
 */
struct gbl_efi_avb_protocol {
	aligned_u64 revision;

	efi_status_t (EFIAPI * read_partition_attributes)
			(struct gbl_efi_avb_protocol *this,
			 efi_uintn_t *num_partitions,
			 struct gbl_efi_avb_partition_attributes *partitions);
	efi_status_t (EFIAPI * read_device_status)(struct gbl_efi_avb_protocol *this,
						   u64 *status_flags);
	efi_status_t (EFIAPI * validate_vbmeta_public_key)(struct gbl_efi_avb_protocol *this,
							   efi_uintn_t public_key_length,
							   const u8 *public_key_data,
							   efi_uintn_t public_key_metadata_length,
							   const u8 *public_key_metadata,
							   u32 *validation_status);
	efi_status_t (EFIAPI * read_rollback_index)(struct gbl_efi_avb_protocol *this,
						    efi_uintn_t index_location,
						    u64 *rollback_index);
	efi_status_t (EFIAPI * write_rollback_index)(struct gbl_efi_avb_protocol *this,
						     efi_uintn_t index_location,
						     u64 rollback_index);
	efi_status_t (EFIAPI * read_persistent_value)(struct gbl_efi_avb_protocol *this,
						      const char *name,
						      efi_uintn_t *value_size,
						      u8 *value);
	efi_status_t (EFIAPI * write_persistent_value)(struct gbl_efi_avb_protocol *this,
						       const char *name,
						       efi_uintn_t value_size,
						       const u8 *value);
	efi_status_t (EFIAPI * handle_verification_result)
			(struct gbl_efi_avb_protocol *this,
			 const struct gbl_efi_avb_verification_result *result);
	efi_status_t (EFIAPI * write_lock_state)(struct gbl_efi_avb_protocol *this,
						 u8 type, u8 state);
	efi_status_t (EFIAPI * factory_data_reset)(struct gbl_efi_avb_protocol *this);
};

#endif /* _EFI_GBL_AVB_H_ */
