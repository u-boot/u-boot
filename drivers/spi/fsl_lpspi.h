/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * NXP LPSPI register definitions
 *
 * Copyright 2020 NXP
 */

#ifndef _FSL_LPSPI_H_
#define _FSL_LPSPI_H_

#include <linux/bitops.h>
#include <linux/types.h>

struct fsl_lpspi_regs {
	u32 verid;
	u32 param;
	u32 reserved0[2];
	u32 cr;
	u32 sr;
	u32 ier;
	u32 der;
	u32 cfgr0;
	u32 cfgr1;
	u32 reserved1[6];
	u32 ccr;
	u32 reserved2[5];
	u32 fcr;
	u32 fsr;
	u32 tcr;
	u32 tdr;
	u32 reserved3[2];
	u32 rsr;
	u32 rdr;
};

#define LPSPI_PARAM_TXFIFO	GENMASK(7, 0)
#define LPSPI_PARAM_RXFIFO	GENMASK(15, 8)
#define LPSPI_CR_MEN		BIT(0)
#define LPSPI_CR_RST		BIT(1)
#define LPSPI_CR_RTF		BIT(8)
#define LPSPI_CR_RRF		BIT(9)
#define LPSPI_SR_TEF		BIT(11)
#define LPSPI_SR_REF		BIT(12)
#define LPSPI_SR_MBF		BIT(24)
#define LPSPI_SR_CLEAR		GENMASK(13, 8)
#define LPSPI_CFGR1_MASTER	BIT(0)
#define LPSPI_CCR_SCKDIV		GENMASK(7, 0)
#define LPSPI_CCR_DBT		GENMASK(15, 8)
#define LPSPI_CCR_PCSSCK		GENMASK(23, 16)
#define LPSPI_FSR_TXCOUNT	GENMASK(7, 0)
#define LPSPI_FSR_RXCOUNT	GENMASK(23, 16)
#define LPSPI_TCR_FRAMESZ	GENMASK(11, 0)
#define LPSPI_TCR_PCS		GENMASK(25, 24)
#define LPSPI_TCR_PRESCALE	GENMASK(29, 27)
#define LPSPI_TCR_CPHA		BIT(30)
#define LPSPI_TCR_CPOL		BIT(31)

#endif /* _FSL_LPSPI_H_ */
