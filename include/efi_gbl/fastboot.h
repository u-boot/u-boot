/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * GBL EFI Fastboot Protocol.
 *
 * Specification:
 * https://android.googlesource.com/platform/bootable/libbootloader/+/refs/heads/gbl-mainline/gbl/docs/gbl_efi_fastboot_protocol.md
 *
 * Copyright (C) 2024-2026 The Android Open Source Project
 */

#ifndef _EFI_GBL_FASTBOOT_H_
#define _EFI_GBL_FASTBOOT_H_

#include <efi_api.h>
#include <efi_gbl/common.h>

#define GBL_EFI_FASTBOOT_PROTOCOL_REVISION	GBL_EFI_PROTOCOL_REVISION(1, 0)

/* c67e48a0-5eb8-4127-be89-df2ed93d8a9a */
#define GBL_EFI_FASTBOOT_PROTOCOL_GUID \
	EFI_GUID(0xc67e48a0, 0x5eb8, 0x4127, \
		 0xbe, 0x89, 0xdf, 0x2e, 0xd9, 0x3d, 0x8a, 0x9a)

#define GBL_EFI_FASTBOOT_SERIAL_NUMBER_MAX_LEN_UTF8	32
#define GBL_EFI_FASTBOOT_PARTITION_TYPE_BUF_LEN		56

/* Message type passed to the command_exec() sender callback (u32) */
enum gbl_efi_fastboot_message_type {
	GBL_EFI_FASTBOOT_MESSAGE_TYPE_OKAY = 0,
	GBL_EFI_FASTBOOT_MESSAGE_TYPE_FAIL,
	GBL_EFI_FASTBOOT_MESSAGE_TYPE_INFO,
};

/* Result of command_exec() (u32) */
enum gbl_efi_fastboot_command_exec_result {
	GBL_EFI_FASTBOOT_COMMAND_EXEC_RESULT_PROHIBITED = 0,
	GBL_EFI_FASTBOOT_COMMAND_EXEC_RESULT_DEFAULT_IMPL,
	GBL_EFI_FASTBOOT_COMMAND_EXEC_RESULT_CUSTOM_IMPL,
};

/**
 * struct gbl_efi_fastboot_protocol - GBL fastboot protocol
 * @revision: protocol revision
 * @serial_number: device serial number (UTF-8, NUL-terminated if shorter)
 * @get_var: get the value of a fastboot variable
 * @get_var_all: iterate over all fastboot variables
 * @get_staged: read the payload for 'fastboot get_staged'
 * @command_exec: filter or override a fastboot command
 * @get_partition_type: get the type of a partition
 */
struct gbl_efi_fastboot_protocol {
	aligned_u64 revision;
	char serial_number[GBL_EFI_FASTBOOT_SERIAL_NUMBER_MAX_LEN_UTF8];

	efi_status_t (EFIAPI * get_var)(struct gbl_efi_fastboot_protocol *this,
					efi_uintn_t num_args,
					const char *const *args,
					efi_uintn_t *buffer_size,
					char *buffer);
	efi_status_t (EFIAPI * get_var_all)(struct gbl_efi_fastboot_protocol *this,
					    void *context,
					    void (EFIAPI * cb)(void *context,
							       efi_uintn_t num_args,
							       const char *const *args,
							       const char *val));
	efi_status_t (EFIAPI * get_staged)(struct gbl_efi_fastboot_protocol *this,
					   efi_uintn_t *buffer_size,
					   efi_uintn_t *buffer_remains,
					   u8 *buffer);
	efi_status_t (EFIAPI * command_exec)(struct gbl_efi_fastboot_protocol *this,
					     efi_uintn_t num_args,
					     const char *const *args,
					     efi_uintn_t download_buffer_size,
					     efi_uintn_t download_buffer_used_size,
					     u8 *download_buffer,
					     u32 *implementation,
					     efi_status_t (EFIAPI * sender)(void *context,
									    u32 msg_type,
									    efi_uintn_t msg_len,
									    const char *msg),
					     void *context);
	efi_status_t (EFIAPI * get_partition_type)(struct gbl_efi_fastboot_protocol *this,
						   const char *part_name,
						   efi_uintn_t *part_type_len,
						   char *part_type);
};

#endif /* _EFI_GBL_FASTBOOT_H_ */
