// SPDX-License-Identifier: GPL-2.0+
/*
 * efi_selftest_timestamp
 *
 * Test the EFI_TIMESTAMP_PROTOCOL.
 */

#include <efi_selftest.h>
#include <efi_timestamp.h>

/* Give up waiting for the next RTC second after this many polls */
#define MAX_POLLS 3000

static struct efi_boot_services *boottime;
static struct efi_runtime_services *runtime;
static efi_guid_t efi_timestamp_guid = EFI_TIMESTAMP_PROTOCOL_GUID;

/*
 * Setup unit test.
 *
 * @handle:	handle of the loaded image
 * @systable:	system table
 * Return:	EFI_ST_SUCCESS for success
 */
static int setup(const efi_handle_t handle,
		 const struct efi_system_table *systable)
{
	boottime = systable->boottime;
	runtime = systable->runtime;
	return EFI_ST_SUCCESS;
}

/*
 * wait_next_second() - wait until the RTC seconds value changes
 *
 * @ts:		timestamp protocol
 * @stamp:	receives the timestamp taken right after the change
 * Return:	EFI_SUCCESS, EFI_UNSUPPORTED if there is no RTC, or
 *		EFI_TIMEOUT if the RTC does not advance
 */
static efi_status_t wait_next_second(struct efi_timestamp_protocol *ts,
				     u64 *stamp)
{
	struct efi_time tm;
	efi_status_t ret;
	u8 second;
	int i;

	ret = runtime->get_time(&tm, NULL);
	if (ret != EFI_SUCCESS)
		return ret;
	second = tm.second;

	for (i = 0; i < MAX_POLLS; ++i) {
		ret = runtime->get_time(&tm, NULL);
		if (ret != EFI_SUCCESS)
			return ret;
		if (tm.second != second) {
			*stamp = ts->get_timestamp();
			return EFI_SUCCESS;
		}
		boottime->stall(1000);
	}

	return EFI_TIMEOUT;
}

/*
 * Execute unit test.
 *
 * Check the properties of the timestamp counter. Then compare the reported
 * frequency against the real-time clock by counting the ticks between two
 * consecutive RTC seconds edges.
 *
 * Return:	EFI_ST_SUCCESS for success
 */
static int execute(void)
{
	struct efi_timestamp_protocol *ts;
	struct efi_timestamp_properties props;
	efi_status_t ret;
	u64 t0, t1, delta, tolerance;

	ret = boottime->locate_protocol(&efi_timestamp_guid, NULL,
					(void **)&ts);
	if (ret != EFI_SUCCESS) {
		efi_st_error("Timestamp protocol not available\n");
		return EFI_ST_FAILURE;
	}

	ret = ts->get_properties(NULL);
	if (ret != EFI_INVALID_PARAMETER) {
		efi_st_error("GetProperties(NULL) did not fail\n");
		return EFI_ST_FAILURE;
	}

	ret = ts->get_properties(&props);
	if (ret != EFI_SUCCESS) {
		efi_st_error("GetProperties failed\n");
		return EFI_ST_FAILURE;
	}
	if (!props.frequency) {
		efi_st_error("Frequency is zero\n");
		return EFI_ST_FAILURE;
	}
	if (props.end_value != ~0ULL) {
		efi_st_error("Unexpected end value\n");
		return EFI_ST_FAILURE;
	}

	/* Align to a seconds edge, then measure exactly one RTC second */
	ret = wait_next_second(ts, &t0);
	if (ret == EFI_SUCCESS)
		ret = wait_next_second(ts, &t1);
	if (ret == EFI_UNSUPPORTED) {
		efi_st_printf("No RTC, skipping frequency check\n");
		return EFI_ST_SUCCESS;
	}
	if (ret != EFI_SUCCESS) {
		efi_st_error("Could not read RTC\n");
		return EFI_ST_FAILURE;
	}

	/* Allow for the 1 ms polling interval and RTC update jitter */
	delta = t1 - t0;
	tolerance = props.frequency / 20;
	if (delta < props.frequency - tolerance ||
	    delta > props.frequency + tolerance) {
		efi_st_error("Frequency mismatch: %u ticks per second, expected %u\n",
			     (unsigned int)delta, (unsigned int)props.frequency);
		return EFI_ST_FAILURE;
	}

	return EFI_ST_SUCCESS;
}

EFI_UNIT_TEST(timestamp) = {
	.name = "timestamp",
	.phase = EFI_EXECUTE_BEFORE_BOOTTIME_EXIT,
	.setup = setup,
	.execute = execute,
};
