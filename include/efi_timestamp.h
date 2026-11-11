/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (c) 2026, Siemens AG
 */

#if !defined _EFI_TIMESTAMP_H_
#define _EFI_TIMESTAMP_H_

#include <efi.h>
#include <efi_api.h>

/**
 * struct efi_timestamp_properties - properties of the timestamp counter
 *
 * @frequency:	frequency of the timestamp counter in Hz
 * @end_value:	value at which the counter rolls over to zero
 */
struct efi_timestamp_properties {
	u64 frequency;
	u64 end_value;
};

/**
 * struct efi_timestamp_protocol - EFI_TIMESTAMP_PROTOCOL
 *
 * @get_timestamp:	retrieve the current value of the timestamp counter
 * @get_properties:	retrieve the properties of the timestamp counter
 */
struct efi_timestamp_protocol {
	u64 (EFIAPI *get_timestamp)(void);
	efi_status_t (EFIAPI *get_properties)
		(struct efi_timestamp_properties *properties);
};

#endif /* _EFI_TIMESTAMP_H_ */
