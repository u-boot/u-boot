/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Copyright (C) 2026 Junhui Liu <junhui.liu@pigmoral.tech>
 */

#ifndef _SPACEMIT_K3_DDR_H_
#define _SPACEMIT_K3_DDR_H_

#include <linux/bitops.h>
#include <linux/kernel.h>
#include <linux/types.h>

#define K3_DDR_NUM_CHANNELS		2
#define K3_DDR_REG_TIMEOUT_US		100000

/* PHY PMU memory bases and sizes are in 16-bit CSR words. */
#define K3_PHY_PMU_IMEM_BASE		0x50000
#define K3_PHY_PMU_IMEM_SIZE		0x8000
#define K3_PHY_PMU_DMEM_BASE		0x58000
#define K3_PHY_PMU_DMEM_SIZE		0x8000

#define K3_DDR_PHY_OFFSET		0x800000
#define K3_DDR_CFG_OFFSET		0x600000

#define K3_DDR_SWCTL			0x10c80
#define K3_DDR_SWSTAT			0x10c84
#define K3_DDR_PWRCTL			0x10180

#define K3_DDR_CFG_PLL_SWCR2		0x0c
#define  K3_DDR_PLLA_SWCR2_MMD_EN	BIT(22)
#define  K3_DDR_PLLA_SWCR2_EN		BIT(16)
#define  K3_DDR_PLLA_SWCR2_OUT_EN	GENMASK(7, 0)

#define K3_DDR_CFG_PLL_STATUS		0x1c
#define  K3_DDR_CFG_PLL_LOCK		BIT(0)

#define K3_DDR_CFG_CLK_CTRL		0x18
#define  K3_DDR_CFG_CLK_FC		BIT(25)
#define  K3_DDR_CFG_CLK_SEL		GENMASK(21, 19)
#define  K3_DDR_CFG_CLK_DIV		GENMASK(18, 16)
#define  K3_DDR_CFG_CLK_EN		BIT(0)

#define K3_DDR_PHY_CFG_OP		GENMASK(31, 24)
#define K3_DDR_PHY_CFG_ADDR		GENMASK(23, 0)

#define K3_DDR_PHY_CFG_SINGLE		0
#define K3_DDR_PHY_CFG_RANGE		1

#define K3_DDR_PHY_SKIP			BIT(0)

struct k3_ddr_phy_cfg {
	/* Bits [31:24] encode the operation. Bits [23:0] hold the PHY CSR address. */
	u32 opaddr;
	union {
		u16 value;
		struct {
			const u16 *values;
			u16 count;
		} range;
	};
};

#define K3_DDR_PHY_WRITE_SINGLE(_csr, _value)					\
{										\
	.opaddr	= (_csr) | (K3_DDR_PHY_CFG_SINGLE << 24),			\
	.value	= (_value),							\
}

#define K3_DDR_PHY_WRITE_RANGE(_csr, _values)					\
{										\
	.opaddr	= (_csr) | (K3_DDR_PHY_CFG_RANGE << 24),			\
	.range	= {								\
		.values	= (_values),						\
		.count	= ARRAY_SIZE(_values),					\
	},									\
}

struct k3_ddr_phy_table {
	const struct k3_ddr_phy_cfg *cfg;
	size_t count;
};

struct k3_ddr_phy_override {
	u32 csr;
	u16 value;
	u16 flags;
};

struct k3_ddr_phy_overrides {
	const struct k3_ddr_phy_override *regs;
	size_t count;
};

enum k3_ddr_phy_odt {
	K3_DDR_PHY_R_OFF = 0,
	K3_DDR_PHY_R_120 = 0x08,
	K3_DDR_PHY_R_60 = 0x0c,
	K3_DDR_PHY_R_40 = 0x0e,
	K3_DDR_PHY_R_30 = 0x0f,
};

enum k3_ddr_odt {
	K3_DDR_R_OFF = 0,
	K3_DDR_R_240,
	K3_DDR_R_120,
	K3_DDR_R_80,
	K3_DDR_R_60,
	K3_DDR_R_48,
	K3_DDR_R_40,
};

struct k3_ddr_io_para {
	u8 write_ds;
	u8 rx_odt;
	u8 pdds;
	u8 dq_odt;
	u8 ca_odt;
	u8 nt_odt;
	u8 soc_odt;
};

struct k3_ddr_profile {
	const char *part_number;
	u32 part_size_mb;
	u8 ranks;
	u8 device_width;
};

struct k3_ddr {
	struct udevice *dev;
	const struct k3_ddr_profile *profile;

	void __iomem *ctrl[K3_DDR_NUM_CHANNELS];
	void __iomem *cfg[K3_DDR_NUM_CHANNELS];
	void __iomem *phy[K3_DDR_NUM_CHANNELS];

	void __iomem *apmu;
	u32 apmu_offset;

	const u8 *imem_fw;
	size_t imem_fw_size;
};

extern const struct k3_ddr_phy_table k3_ddr_lpddr5_phy_init_table;
extern const struct k3_ddr_phy_table k3_ddr_lpddr5_pre_train_table;
extern const struct k3_ddr_phy_table k3_ddr_lpddr5_post_train_table;

extern const struct k3_ddr_phy_overrides k3_ddr_lpddr5_pre_srank_x16_overrides;
extern const struct k3_ddr_phy_overrides k3_ddr_lpddr5_pre_drank_x16_overrides;
extern const struct k3_ddr_phy_overrides k3_ddr_lpddr5_post_srank_x16_overrides;
extern const struct k3_ddr_phy_overrides k3_ddr_lpddr5_post_drank_x16_overrides;

int k3_ddr_clock_init(struct k3_ddr *ddr, unsigned int channel);
void k3_ddr_start_sw_done(struct k3_ddr *ddr, unsigned int channel);
int k3_ddr_wait_sw_done_ack(struct k3_ddr *ddr, unsigned int channel);
void k3_ddr_configure_sar(struct k3_ddr *ddr, unsigned int channel);

void k3_phy_write(struct k3_ddr *ddr, unsigned int channel, u32 csr, u16 value);
int k3_ddr_phy_load_imem(struct k3_ddr *ddr, unsigned int channel);
void k3_ddr_phy_zero_dmem(struct k3_ddr *ddr, unsigned int channel);
void k3_ddr_phy_start_pmu(struct k3_ddr *ddr, unsigned int channel);
void k3_ddr_phy_halt_pmu(struct k3_ddr *ddr, unsigned int channel);
int k3_ddr_phy_wait_training(struct k3_ddr *ddr, unsigned int channel);

const struct k3_ddr_profile *k3_ddr_find_profile(const char *part_number);

int k3_ddr_lpddr5_init(struct k3_ddr *ddr);

#endif /* _SPACEMIT_K3_DDR_H_ */
