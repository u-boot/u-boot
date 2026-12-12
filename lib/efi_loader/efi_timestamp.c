// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2026, Siemens AG
 *
 * Provides access to a monotonic 64-bit timestamp counter.
 */

#define LOG_CATEGORY LOGC_EFI

#include <efi_loader.h>
#include <efi_timestamp.h>
#include <log.h>
#include <time.h>

const efi_guid_t efi_guid_timestamp_protocol = EFI_TIMESTAMP_PROTOCOL_GUID;

/**
 * get_timestamp() - retrieve the current value of the timestamp counter
 *
 * This function implements the GetTimestamp() service of the
 * EFI_TIMESTAMP_PROTOCOL.
 *
 * Return:	current value of the timestamp counter
 */
static u64 EFIAPI get_timestamp(void)
{
	EFI_ENTRY("");

	return EFI_EXIT(get_ticks());
}

/**
 * get_properties() - retrieve the properties of the timestamp counter
 *
 * This function implements the GetProperties() service of the
 * EFI_TIMESTAMP_PROTOCOL.
 *
 * @properties:	buffer receiving the properties
 * Return:	status code
 */
static efi_status_t EFIAPI
get_properties(struct efi_timestamp_properties *properties)
{
	EFI_ENTRY("%p", properties);

	if (!properties)
		return EFI_EXIT(EFI_INVALID_PARAMETER);

	properties->frequency = get_tbclk();
	properties->end_value = get_ticks_end_value();

	return EFI_EXIT(EFI_SUCCESS);
}

static const struct efi_timestamp_protocol efi_timestamp_protocol = {
	.get_timestamp = get_timestamp,
	.get_properties = get_properties,
};

/**
 * efi_timestamp_register() - install the EFI_TIMESTAMP_PROTOCOL
 *
 * The protocol is installed on the root node.
 *
 * Return:	status code
 */
efi_status_t efi_timestamp_register(void)
{
	efi_status_t ret;

	ret = efi_add_protocol(efi_root, &efi_guid_timestamp_protocol,
			       (void *)&efi_timestamp_protocol);
	if (ret != EFI_SUCCESS)
		log_err("Cannot install EFI_TIMESTAMP_PROTOCOL\n");

	return ret;
}
