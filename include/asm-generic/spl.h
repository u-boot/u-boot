/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Based on arch/riscv/include/asm/spl.h.
 *
 * (C) Copyright 2012
 * Texas Instruments, <www.ti.com>
 */
#ifndef _ASM_GENERIC_SPL_H_
#define _ASM_GENERIC_SPL_H_

/*
 * SPL boot device IDs.
 * Add new entries before BOOT_DEVICE_NONE, which must stay last.
 */
enum {
	BOOT_DEVICE_RAM,
	BOOT_DEVICE_MMC1,
	BOOT_DEVICE_MMC2,
	BOOT_DEVICE_MMC2_2,
	BOOT_DEVICE_NAND,
	BOOT_DEVICE_ONENAND,
	BOOT_DEVICE_NOR,
	BOOT_DEVICE_UART,
	BOOT_DEVICE_SPI,
	BOOT_DEVICE_USB,
	BOOT_DEVICE_SATA,
	BOOT_DEVICE_NVME,
	BOOT_DEVICE_I2C,
	BOOT_DEVICE_BOARD,
	BOOT_DEVICE_DFU,
	BOOT_DEVICE_XIP,
	BOOT_DEVICE_BOOTROM,
	BOOT_DEVICE_SMH,
	BOOT_DEVICE_UFS,
	BOOT_DEVICE_NONE
};

#endif
