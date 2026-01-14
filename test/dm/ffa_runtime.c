// SPDX-License-Identifier: GPL-2.0+
/*
 * Functional tests for FF-A runtime helpers
 *
 * Copyright 2026 Arm Limited and/or its affiliates <open-source-office@arm.com>
 *
 * Authors:
 *      Harsimran Singh Tungal <harsimransingh.tungal@arm.com>
 */

#include <dm.h>
#include <dm/test.h>
#include <asm/sandbox_arm_ffa.h>
#include <asm/sandbox_arm_ffa_priv.h>
#include <arm_ffa_runtime.h>
#include <test/ut.h>

static int ffa_runtime_prepare(struct unit_test_state *uts, u16 *sp_id)
{
	struct ffa_partition_desc *descs;
	u32 count;
	struct udevice *dev;
	const char *svc_uuid = SANDBOX_SERVICE1_UUID;

	ut_assertok(uclass_first_device_err(UCLASS_FFA, &dev));
	ut_assertok(ffa_partition_info_get(dev, svc_uuid, &count, &descs));
	ut_assert(count > 0);

	if (sp_id)
		*sp_id = descs[0].info.id;

	return 0;
}

static void ffa_runtime_teardown(void)
{
	ffa_runtime_context_reset();
}

static int ffa_runtime_setup(struct unit_test_state *uts, u16 *sp_id)
{
	ffa_runtime_teardown();
	ut_assert(!ffa_runtime_context_ready());
	ut_assertok(ffa_runtime_prepare(uts, sp_id));

	ffa_copy_runtime_priv(&(struct ffa_priv_runtime){
		.id = NS_PHYS_ENDPOINT_ID,
	});
	ffa_runtime_context_enable();

	/* Ensure runtime context is available before attempting runtime-only paths */
	ut_assert(ffa_runtime_context_ready());

	return 0;
}

static int dm_test_ffa_runtime_no_context(struct unit_test_state *uts)
{
	struct ffa_send_direct_data msg = {0};
	u16 sp_id;

	ffa_runtime_teardown();
	ut_assert(!ffa_runtime_context_ready());

	ut_assertok(ffa_runtime_prepare(uts, &sp_id));

	/* Runtime messaging must fail until the runtime context is enabled */
	ut_asserteq(-EPERM, ffa_sync_send_receive_runtime(sp_id, &msg, true));

	ffa_runtime_teardown();
	return 0;
}

DM_TEST(dm_test_ffa_runtime_no_context, UTF_SCAN_FDT | UTF_CONSOLE);

static int dm_test_ffa_to_std_errno(struct unit_test_state *uts)
{
	ut_asserteq(-EINVAL, ffa_to_std_errno(0));
	ut_asserteq(-EINVAL, ffa_to_std_errno(MAX_NUMBER_FFA_ERR));
	ut_asserteq(-EINVAL, ffa_to_std_errno(-MAX_NUMBER_FFA_ERR));
	ut_asserteq(-EINVAL, ffa_to_std_errno(-(MAX_NUMBER_FFA_ERR + 1)));

	ut_asserteq(-EINVAL, ffa_to_std_errno(-INVALID_PARAMETERS));
	ut_asserteq(-EOPNOTSUPP, ffa_to_std_errno(-NOT_SUPPORTED));

	return 0;
}

DM_TEST(dm_test_ffa_to_std_errno, UTF_SCAN_FDT | UTF_CONSOLE);

static int dm_test_ffa_runtime_ack(struct unit_test_state *uts)
{
	struct ffa_send_direct_data msg = {0};
	u16 sp_id;
	u8 cnt;

	ut_assertok(ffa_runtime_setup(uts, &sp_id));

	/* Runtime messaging should reuse the sandbox emulator and return 0xff pattern */
	ut_assertok(ffa_sync_send_receive_runtime(sp_id, &msg, true));
	for (cnt = 0; cnt < sizeof(struct ffa_send_direct_data) / sizeof(u64); cnt++)
		ut_asserteq_64(-1UL, ((u64 *)&msg)[cnt]);

	ffa_runtime_teardown();
	return 0;
}

DM_TEST(dm_test_ffa_runtime_ack, UTF_SCAN_FDT | UTF_CONSOLE);

static int dm_test_ffa_runtime_nack(struct unit_test_state *uts)
{
	struct ffa_send_direct_data msg = {0};

	ut_assertok(ffa_runtime_setup(uts, NULL));

	/* Invalid partition IDs must be rejected and mapped to -EINVAL */
	ut_asserteq(-EINVAL, ffa_sync_send_receive_runtime(0xffff, &msg, true));

	ffa_runtime_teardown();
	return 0;
}

DM_TEST(dm_test_ffa_runtime_nack, UTF_SCAN_FDT | UTF_CONSOLE);
