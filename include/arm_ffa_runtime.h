/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright 2026 Arm Limited and/or its affiliates <open-source-office@arm.com>
 *
 * Authors:
 *   Harsimran Singh Tungal <harsimransingh.tungal@arm.com>
 *   Abdellatif El Khlifi <abdellatif.elkhlifi@arm.com>
 */

#ifndef __ARM_FFA_RUNTIME_H
#define __ARM_FFA_RUNTIME_H

#include <linux/types.h>
#include <arm_ffa.h>
#include <arm_ffa_priv.h>
#include <efi_loader.h>

/**
 *  __ffa_runtime - controls whether functions are
 * available after calling the EFI ExitBootServices service.
 * Functions tagged with these keywords are resident (available at boot time and
 * at runtime)
 */
#if IS_ENABLED(CONFIG_ARM_FFA_RT_MODE)
#define __ffa_runtime_data __efi_runtime_data
#define __ffa_runtime_rodata __efi_runtime_rodata
#define __ffa_runtime __efi_runtime
#else
#define __ffa_runtime_data
#define __ffa_runtime_rodata
#define __ffa_runtime
#endif

/**
 * invoke_ffa_fn_runtime() - Runtime-safe SMC wrapper
 * @args: FF-A ABI arguments to be copied to Xn registers
 * @res:  FF-A ABI return values copied from Xn registers
 *
 * Calls low level SMC implementation. This wrapper
 * is marked __ffa_runtime so it remains available after ExitBootServices().
 */
void __ffa_runtime invoke_ffa_fn_runtime(ffa_value_t *args, ffa_value_t *res);

/**
 * struct ffa_bus_ops_runtime - Operations for FF-A runtime
 * @sync_send_receive:	callback for the FFA_MSG_SEND_DIRECT_REQ
 *
 * The data structure providing all the runtime operations supported by the driver.
 * This structure is an EFI runtime resident.
 */
struct ffa_bus_ops_runtime {
	int (*sync_send_receive)(u16 dst_part_id, struct ffa_send_direct_data *msg,
				 bool is_smc64);
};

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
void ffa_runtime_context_enable(void);

/**
 * ffa_runtime_context_reset() - Reset FF-A runtime resident state
 *
 * Clear the resident runtime flag and private data. This is used by the
 * FF-A unit tests to avoid leaking runtime state across test cases.
 */
void ffa_runtime_context_reset(void);

/**
 * ffa_copy_runtime_priv() - copy runtime data into resident storage
 * @priv: pointer to the runtime private data
 *
 * Copy boot-time runtime data into the resident runtime storage to be used
 * after ExitBootServices().
 */
void ffa_copy_runtime_priv(const struct ffa_priv_runtime *priv);

/**
 * ffa_setup_efi_exit_boot_services_event() - register ExitBootServices event
 * @priv: pointer to the FF-A private data
 *
 * Register an EFI event that enables the FF-A runtime context when
 * ExitBootServices() is invoked.
 *
 * Return: 0 on success, -EPERM on failure to create the event.
 */
#if IS_ENABLED(CONFIG_ARM_FFA_RT_MODE)
int ffa_setup_efi_exit_boot_services_event(struct ffa_priv *priv);
#else
static inline int ffa_setup_efi_exit_boot_services_event(struct ffa_priv *priv)
{
	return 0;
}
#endif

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
bool __ffa_runtime ffa_runtime_context_ready(void);

/**
 * ffa_to_std_errno() - convert FF-A error code to standard error code
 * @ffa_errno:	Error code returned by the FF-A ABI
 *
 * Map the given FF-A error code as specified
 * by the spec to a u-boot standard error code.
 *
 * Return: Standard U-Boot errno for known FF-A errors, or -EINVAL otherwise.
 */
int __ffa_runtime ffa_to_std_errno(int ffa_errno);

/**
 * ffa_sync_send_receive_runtime() - Runtime implementation of
 *                              ffa_sync_send_receive()
 * @dst_part_id: destination partition ID
 * @msg: pointer to the message data preallocated by the client (in/out)
 * @is_smc64: select 64-bit or 32-bit FF-A ABI
 *
 * Please see ffa_msg_send_direct_req_hdlr_runtime() description for more details.
 *
 * Return: 0 on success, negative errno on failure.
 */
int __ffa_runtime ffa_sync_send_receive_runtime(u16 dst_part_id,
						struct ffa_send_direct_data *msg,
						bool is_smc64);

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
 * Return:
 *
 * 0 on success. Otherwise, error on failure
 */
int __ffa_runtime ffa_invoke_msg_send_direct_req(u16 endpoint_id, u16 dst_part_id,
						 struct ffa_send_direct_data *msg,
						 bool is_smc64);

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
						       bool is_smc64);

#endif
