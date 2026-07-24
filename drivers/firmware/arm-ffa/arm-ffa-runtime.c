// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2026 Arm Limited and/or its affiliates <open-source-office@arm.com>
 *
 * Authors:
 *      Harsimran Singh Tungal <harsimransingh.tungal@arm.com>
 *      Abdellatif El Khlifi <abdellatif.elkhlifi@arm.com>
 */

#include <arm_ffa_runtime.h>
#include <arm_ffa_priv.h>
#include <log.h>
#include <linux/errno.h>
#include <linux/types.h>

/* Error mapping declarations */

int __ffa_runtime_data ffa_to_std_errmap[MAX_NUMBER_FFA_ERR] = {
	[NOT_SUPPORTED] = -EOPNOTSUPP,
	[INVALID_PARAMETERS] = -EINVAL,
	[NO_MEMORY] = -ENOMEM,
	[BUSY] = -EBUSY,
	[INTERRUPTED] = -EINTR,
	[DENIED] = -EACCES,
	[RETRY] = -EAGAIN,
	[ABORTED] = -ECANCELED,
};

static __ffa_runtime_data struct ffa_priv_runtime ffa_priv_rt = {0};
static __ffa_runtime_data bool ffa_runtime_enabled;

/* Arm FF-A driver runtime operations */
static const __ffa_runtime_rodata struct ffa_bus_ops_runtime ffa_ops_rt = {
	.sync_send_receive = ffa_msg_send_direct_req_hdlr_runtime,
};

#define ffa_get_ops_runtime()		(&ffa_ops_rt)
#define ffa_get_priv_runtime()		(&ffa_priv_rt)

#if IS_ENABLED(CONFIG_ARM_FFA_RT_MODE)
static void EFIAPI ffa_rt_exit_boot_services_notify(struct efi_event *event,
						    void *context)
{
	struct ffa_priv *priv = context;

	if (!priv) {
		log_warning("FF-A: runtime data missing, keeping RT mode disabled\n");
		return;
	}

	ffa_copy_runtime_priv(&priv->rt);
	ffa_runtime_context_enable();
}

/**
 * ffa_setup_efi_exit_boot_services_event() - register ExitBootServices event
 * @priv: pointer to the FF-A private data
 *
 * Register an EFI event that enables the FF-A runtime context when
 * ExitBootServices() is invoked.
 *
 * Return: 0 on success, -EPERM on failure to create the event.
 */
int ffa_setup_efi_exit_boot_services_event(struct ffa_priv *priv)
{
	efi_status_t efi_ret;
	struct efi_event *evt = NULL;

	efi_ret = efi_create_event(EVT_SIGNAL_EXIT_BOOT_SERVICES, TPL_CALLBACK,
				   ffa_rt_exit_boot_services_notify, priv,
				   &efi_guid_event_group_exit_boot_services,
				   &evt);
	if (efi_ret != EFI_SUCCESS) {
		log_err("FF-A: cannot install ExitBootServices event %p, err (%lu)\n",
			evt, efi_ret);
		return -EPERM;
	}

	return 0;
}
#endif

/**
 * ffa_copy_runtime_priv() - copy runtime data into resident storage
 * @priv: pointer to the runtime private data
 *
 * Copy boot-time runtime data into the resident runtime storage to be used
 * after ExitBootServices().
 */
void ffa_copy_runtime_priv(const struct ffa_priv_runtime *priv)
{
	struct ffa_priv_runtime *priv_rt = ffa_get_priv_runtime();

	if (priv)
		*priv_rt = *priv;
}

/**
 * ffa_runtime_context_enable() - Enable FF-A runtime context
 *
 * This function marks the FF-A runtime environment as ready for use by
 * EFI runtime services. It is called when ExitBootServices() is invoked,
 * after the FF-A bus device has successfully probed and U-Boot's FF-A
 * endpoint ID has been discovered and stored in the runtime private data
 * structure.
 *
 * The FF-A runtime flag allows the EFI runtime layer to verify that the
 * FF-A transport was initialized during the boot phase and that all
 * runtime-safe FF-A operations may now be used after ExitBootServices().
 *
 */
void ffa_runtime_context_enable(void)
{
	ffa_runtime_enabled = true;
}

/**
 * ffa_runtime_context_reset() - Reset FF-A runtime resident state
 *
 * Clear the resident runtime flag and private data. This is used by the
 * FF-A unit tests to avoid leaking runtime state across test cases.
 */
void ffa_runtime_context_reset(void)
{
	struct ffa_priv_runtime *priv_rt = ffa_get_priv_runtime();

	*priv_rt = (struct ffa_priv_runtime){0};
	ffa_runtime_enabled = false;
}

/**
 * ffa_runtime_context_ready() - Query FF-A runtime readiness
 *
 * This helper returns whether the FF-A runtime environment has been
 * enabled during the boot phase. Runtime FF-A operations must check this
 * flag before attempting any FF-A access, as the U-Boot driver model
 * (DM/uclass) is no longer available after ExitBootServices().
 *
 * The runtime context becomes enabled when ffa_runtime_context_enable()
 * is called, typically after the FF-A bus device has probed and the
 * endpoint ID has been discovered and stored in the runtime private
 * data structure.
 *
 * Return: true if FF-A runtime support is ready, false otherwise.
 */
bool __ffa_runtime ffa_runtime_context_ready(void)
{
	return ffa_runtime_enabled;
}

/**
 * ffa_to_std_errno() - convert FF-A error code to standard error code
 * @ffa_errno:	Error code returned by the FF-A ABI
 *
 * Map the given FF-A error code as specified
 * by the spec to a u-boot standard error code.
 *
 * Return: Standard U-Boot errno for known FF-A errors, or -EINVAL otherwise.
 */
int __ffa_runtime ffa_to_std_errno(int ffa_errno)
{
	int err_idx = -ffa_errno;

	/* Map the FF-A error code to the standard u-boot error code */
	if (err_idx > 0 && err_idx < MAX_NUMBER_FFA_ERR)
		return ffa_to_std_errmap[err_idx];
	return -EINVAL;
}

/**
 * ffa_invoke_msg_send_direct_req() - Invokes FFA_MSG_SEND_DIRECT_{REQ,RESP}
 * @endpoint_id: u-boot endpoint id
 * @dst_part_id: destination partition ID
 * @msg: pointer to the message data preallocated by the client (in/out)
 * @is_smc64: select 64-bit or 32-bit FF-A ABI
 *
 * This function invokes FFA_MSG_SEND_DIRECT_{REQ,RESP} FF-A functions.
 *
 * FFA_MSG_SEND_DIRECT_REQ is used to send the data to the secure partition.
 * The response from the secure partition is handled by reading the
 * FFA_MSG_SEND_DIRECT_RESP arguments.
 *
 * The maximum size of the data that can be exchanged is 40 bytes which is
 * sizeof(struct ffa_send_direct_data) as defined by the FF-A specification 1.0
 * in the section relevant to FFA_MSG_SEND_DIRECT_{REQ,RESP}
 *
 * Return: 0 on success, negative errno on failure.
 */
int __ffa_runtime ffa_invoke_msg_send_direct_req(u16 endpoint_id, u16 dst_part_id,
						 struct ffa_send_direct_data *msg, bool is_smc64)
{
	int ffa_errno;
	u64 req_mode;
	ffa_value_t ffa_args_rt;
	ffa_value_t ffa_res_rt;

	if (is_smc64)
		req_mode = FFA_SMC_64(FFA_MSG_SEND_DIRECT_REQ);
	else
		req_mode = FFA_SMC_32(FFA_MSG_SEND_DIRECT_REQ);
	efi_memset_runtime(&ffa_args_rt, 0, sizeof(ffa_args_rt));
	efi_memset_runtime(&ffa_res_rt, 0, sizeof(ffa_res_rt));
	ffa_args_rt.a0 = req_mode;
	ffa_args_rt.a1 = PREP_SELF_ENDPOINT_ID(endpoint_id) |
			 PREP_PART_ENDPOINT_ID(dst_part_id);
	ffa_args_rt.a2 = 0;
	ffa_args_rt.a3 = msg->data0;
	ffa_args_rt.a4 = msg->data1;
	ffa_args_rt.a5 = msg->data2;
	ffa_args_rt.a6 = msg->data3;
	ffa_args_rt.a7 = msg->data4;

	invoke_ffa_fn_runtime(&ffa_args_rt, &ffa_res_rt);

	while (ffa_res_rt.a0 == FFA_SMC_32(FFA_INTERRUPT) ||
	       ffa_res_rt.a0 == FFA_SMC_64(FFA_INTERRUPT)) {
		efi_memset_runtime(&ffa_args_rt, 0, sizeof(ffa_args_rt));
		ffa_args_rt.a0 = (ffa_res_rt.a0 == FFA_SMC_64(FFA_INTERRUPT)) ?
				  FFA_SMC_64(FFA_RUN) : FFA_SMC_32(FFA_RUN);
		ffa_args_rt.a1 = ffa_res_rt.a1;

		invoke_ffa_fn_runtime(&ffa_args_rt, &ffa_res_rt);
	}
	if (ffa_res_rt.a0 == FFA_SMC_32(FFA_SUCCESS) ||
	    ffa_res_rt.a0 == FFA_SMC_64(FFA_SUCCESS)) {
		/* Message sent with no response */
		return 0;
	}

	if (ffa_res_rt.a0 == FFA_SMC_32(FFA_MSG_SEND_DIRECT_RESP) ||
	    ffa_res_rt.a0 == FFA_SMC_64(FFA_MSG_SEND_DIRECT_RESP)) {
		/* Message sent with response extract the return data */
		msg->data0 = ffa_res_rt.a3;
		msg->data1 = ffa_res_rt.a4;
		msg->data2 = ffa_res_rt.a5;
		msg->data3 = ffa_res_rt.a6;
		msg->data4 = ffa_res_rt.a7;
		return 0;
	}

	ffa_errno = ffa_res_rt.a2;
	return ffa_to_std_errno(ffa_errno);
}

/**
 * ffa_msg_send_direct_req_hdlr_runtime() - Runtime implementation of
 * FFA_MSG_SEND_DIRECT_{REQ,RESP} handler function
 * @dst_part_id: destination partition ID
 * @msg: pointer to the message data preallocated by the client (in/out)
 * @is_smc64: select 64-bit or 32-bit FF-A ABI
 *
 * This function calls the ffa_invoke_msg_send_direct_req() function which
 * invokes FFA_MSG_SEND_DIRECT_{REQ,RESP} FF-A functions.
 *
 * Return:
 *
 * 0 on success. Otherwise, failure
 */
int __ffa_runtime ffa_msg_send_direct_req_hdlr_runtime(u16 dst_part_id,
						       struct ffa_send_direct_data *msg,
						       bool is_smc64)
{
	struct ffa_priv_runtime *priv_rt = ffa_get_priv_runtime();

	return ffa_invoke_msg_send_direct_req(priv_rt->id, dst_part_id, msg, is_smc64);
}

/**
 * ffa_sync_send_receive_runtime() - Runtime implementation of
 *                              ffa_sync_send_receive()
 * @dst_part_id: destination partition ID
 * @msg: pointer to the message data preallocated by the client (in/out)
 * @is_smc64: select 64-bit or 32-bit FF-A ABI
 *
 * Please see ffa_msg_send_direct_req_hdlr_runtime() description for more details.
 *
 * Return:
 *
 * 0 on success. Otherwise, failure
 */
int __ffa_runtime ffa_sync_send_receive_runtime(u16 dst_part_id,
						struct ffa_send_direct_data *msg,
						bool is_smc64)
{
	const struct ffa_bus_ops_runtime *ops_rt = ffa_get_ops_runtime();

	if (!ffa_runtime_context_ready())
		return -EPERM;

	if (!ops_rt->sync_send_receive)
		return -ENOSYS;

	return ops_rt->sync_send_receive(dst_part_id, msg, is_smc64);
}
