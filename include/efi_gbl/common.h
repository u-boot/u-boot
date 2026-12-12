/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * Android Generic Bootloader (GBL) common EFI definitions.
 *
 * Specification:
 * https://android.googlesource.com/platform/bootable/libbootloader/+/refs/heads/gbl-mainline/gbl/docs/efi_integration.md
 *
 * Copyright (C) 2024-2026 The Android Open Source Project
 */

#ifndef _EFI_GBL_COMMON_H_
#define _EFI_GBL_COMMON_H_

#include <efi_api.h>
#include <linux/bitops.h>

/**
 * DOC: Common GBL EFI definitions
 *
 * Protocol revisions are encoded with ``GBL_EFI_PROTOCOL_REVISION()``. The
 * enums in these headers only name values: the protocol interfaces use the
 * fixed-width integer types given in the specification.
 */

/* Extract 16-bit major or minor version from a 64-bit GBL revision */
#define GBL_EFI_PROTOCOL_MAJOR_REV(x) (((x) >> 16) & 0xffff)
#define GBL_EFI_PROTOCOL_MINOR_REV(x) ((x) & 0xffff)

/* Encode 16-bit major and minor versions into a 64-bit GBL revision */
#define GBL_EFI_PROTOCOL_REVISION(major, minor) \
	((((major) & 0xffffULL) << 16) | ((minor) & 0xffffULL))

/* Vendor GUID for GBL UEFI variables (5a6d92f3-a2d0-4083-91a1-a50f6c3d9830) */
#define GBL_EFI_VENDOR_GUID \
	EFI_GUID(0x5a6d92f3, 0xa2d0, 0x4083, \
		 0x91, 0xa1, 0xa5, 0x0f, 0x6c, 0x3d, 0x98, 0x30)

/* UEFI variable under GBL_EFI_VENDOR_GUID selecting Fuchsia boot target */
#define GBL_EFI_OS_BOOT_TARGET_VARNAME	u"gbl_os_boot_fuchsia"

/* ResetSystem() ResetData: NUL-terminated CHAR16 reason, GUID, u8 flags */
#define GBL_EFI_RESET_DATA_BOOTLOADER	u"bootloader"
#define GBL_EFI_RESET_DATA_FASTBOOT	u"fastboot"
#define GBL_EFI_RESET_DATA_RECOVERY	u"recovery"

/* b86bef58-5d90-41f1-b721-b3e3b31505fc */
#define GBL_EFI_RESET_DATA_GUID \
	EFI_GUID(0xb86bef58, 0x5d90, 0x41f1, \
		 0xb7, 0x21, 0xb3, 0xe3, 0xb3, 0x15, 0x05, 0xfc)

/* Set if GBL could not persist the reboot target (e.g. no misc partition) */
#define GBL_EFI_RESET_DATA_FLAG_ONE_SHOT	BIT(0)

/* Maximum GPT partition name length in UTF-16 code units */
#define GBL_EFI_PARTITION_NAME_LEN_U16		36

#endif /* _EFI_GBL_COMMON_H_ */
