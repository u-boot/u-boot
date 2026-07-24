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

#endif
