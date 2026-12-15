// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * SpacemiT K3 LPDDR5 initialization
 *
 * Copyright (C) 2025 SpacemiT
 * Copyright (C) 2026 Junhui Liu <junhui.liu@pigmoral.tech>
 */

#include <asm/io.h>
#include <dm.h>
#include <dm/device_compat.h>
#include <linux/bitfield.h>
#include <linux/errno.h>
#include <linux/iopoll.h>
#include <linux/sizes.h>

#include "k3_ddr.h"

#define K3_DDR_STAT		0x10014
#define K3_DDR_RFSHCTL0		0x10208
#define K3_DDR_ZQCTL0		0x10280
#define K3_DDR_ZQCTL2		0x10288
#define K3_DDR_DFIUPD0		0x10508
#define K3_DDR_DFIMISC		0x10510
#define K3_DDR_DFISTAT		0x10514
#define K3_DDR_OPCTRL1		0x10b84
#define K3_DDR_INITTMG0		0x10d00

#define K3_DDR_ADDRMAP(n)	(0x30000 + (n) * 4)

#define K3_PHY_MB_MR3		0x58031
#define K3_PHY_MB_MR11		0x58035
#define K3_PHY_MB_MR17		0x58041
#define K3_PHY_MB_MR41		0x58065
#define K3_PHY_MB_DISABLE_2D	0x58067

static const struct k3_ddr_io_para k3_ddr_lpddr5_io_para = {
	.write_ds = K3_DDR_PHY_R_30,
	.rx_odt = K3_DDR_PHY_R_60,
	.pdds = K3_DDR_R_40,
	.dq_odt = K3_DDR_R_60,
	.ca_odt = K3_DDR_R_80,
	.nt_odt = K3_DDR_R_OFF,
	.soc_odt = K3_DDR_R_OFF,
};

static void k3_lpddr5_configure_controller(struct k3_ddr *ddr, unsigned int channel)
{
	const struct k3_ddr_profile *profile = ddr->profile;
	void __iomem *ctrl = ddr->ctrl[channel];
	bool x8 = profile->device_width == 8;

	writel(profile->ranks > 1 ? 0x03080008 : 0x01080008, ctrl + 0x00010000);
	clrsetbits_le32(ddr->apmu + ddr->apmu_offset, GENMASK(31, 24),
			FIELD_PREP(GENMASK(31, 24), readl(ctrl + 0x00010000) & 0xff));

	writel(0x00000000, ctrl + 0x00010008);
	writel(0x00010005, ctrl + 0x00010510);
	writel(0x70000000, ctrl + 0x00010518);
	writel(0x00000000, ctrl + 0x00010208);

	if (profile->ranks == 1)
		writel(0x010003f3, ctrl + 0x00010200);
	else
		writel(0x00000361, ctrl + 0x00010200);

	writel(0x00000000, ctrl + 0x00010280);
	writel(0x0a000100, ctrl + 0x00010220);
	writel(0x00000000, ctrl + 0x00010224);
	writel(0x00000000, ctrl + 0x00010288);
	writel(0x80012010, ctrl + 0x00010380);
	writel(0x00000020, ctrl + 0x00010100);
	writel(x8 ? 0x0000000f : 0x00000005, ctrl + 0x00010104);
	writel(x8 ? 0x0000000f : 0x00000005, ctrl + 0x00010108);
	writel(0x00000000, ctrl + 0x00010118);
	writel(0x0000000f, ctrl + 0x00010c90);
	writel(0x00000000, ctrl + 0x00010b80);
	writel(0x00400040, ctrl + 0x00010300);
	writel(0x00002000, ctrl + 0x00010384);
	writel(0x04040208, ctrl + 0x0001038c);
	writel(0x08400810, ctrl + 0x00010390);
	writel(0x00100000, ctrl + 0x00010500);
	writel(0xc0000000, ctrl + 0x00010508);
	writel(0x00000000, ctrl + 0x00010ca0);
	writel(0x00000001, ctrl + 0x00010c80);
	writel(0x80008200, ctrl + 0x00010f00);
	writel(0x00110011, ctrl + 0x00010580);
	writel(0x00000000, ctrl + 0x00010ca4);
	writel(0x00000000, ctrl + 0x00010308);
	writel(0x0000003f, ctrl + 0x0001018c);
	writel(0x00000003, ctrl + 0x00010184);
	writel(0x00000001, ctrl + 0x00010114);
	writel(0x00000000, ctrl + 0x00010128);
	writel(0x00000001, ctrl + 0x00010c94);
	writel(0x00000003, ctrl + 0x00010b84);
	writel(0x00000011, ctrl + 0x00010180);
	writel(0x00020002, ctrl + 0x00010d00);
	writel(0x00000100, ctrl + 0x00010010);
	writel(0x00000000, ctrl + 0x00010084);
	writel(0x00000000, ctrl + 0x00010284);
	writel(0x00000000, ctrl + 0x00010b8c);
	writel(0x00000000, ctrl + 0x00010b98);
	writel(0x71a4000d, ctrl + 0x000005a8);
	writel(0x00000000, ctrl + 0x000005a0);
	writel(0x00000300, ctrl + 0x000005a4);
	writel(0x00000004, ctrl + 0x000005b0);
	writel(0x00000001, ctrl + 0x00000d00);
	writel(0xe000012c, ctrl + 0x000005b4);
}

static void k3_lpddr5_configure_parameters(struct k3_ddr *ddr, unsigned int channel)
{
	bool x8 = ddr->profile->device_width == 8;
	void __iomem *ctrl = ddr->ctrl[channel];

	writel(x8 ? 0x29103622 : 0x28103622, ctrl + 0x00000000);
	writel(0x00100630, ctrl + 0x00000004);
	writel(x8 ? 0x09121219 : 0x09111117, ctrl + 0x00000008);
	writel(x8 ? 0x000c2230 : 0x000c212f, ctrl + 0x0000000c);
	writel(0x0f04040f, ctrl + 0x00000010);
	writel(0x02040c09, ctrl + 0x00000014);
	writel(0x00000012, ctrl + 0x00000018);
	writel(0x00c90003, ctrl + 0x0000001c);
	writel(x8 ? 0x00020412 : 0x00020410, ctrl + 0x00000024);
	writel(0x00030000, ctrl + 0x00000030);
	writel(0x0c100002, ctrl + 0x00000034);
	writel(0x002000e6, ctrl + 0x00000038);
	writel(x8 ? 0x0010170e : 0x000f160e, ctrl + 0x00000060);
	writel(x8 ? 0x00002906 : 0x00002806, ctrl + 0x00000064);
	writel(x8 ? 0x001a1419 : 0x00191318, ctrl + 0x00000078);
	writel(0x00030408, ctrl + 0x00000080);
	writel(0xc03f0c34, ctrl + 0x00000600);
	writel(0x00e00070, ctrl + 0x00000604);
	writel(0x06480000, ctrl + 0x00000608);
	writel(0x3f000000, ctrl + 0x0000060c);
	writel(0x00000000, ctrl + 0x00000610);
	writel(0x001804d7, ctrl + 0x00000800);
	writel(0x02800100, ctrl + 0x00000804);
	writel(0x00400010, ctrl + 0x00000d0c);
	writel(0x0f00007f, ctrl + 0x00000c84);
	writel(0x00000000, ctrl + 0x00000b80);
	writel(0x1024100a, ctrl + 0x00000b04);
	writel(0x00000033, ctrl + 0x00000b08);
	writel(0x00800000, ctrl + 0x00000b00);
	writel(0x00000e12, ctrl + 0x00000d04);
	writel(x8 ? 0x0343021f : 0x033f021f, ctrl + 0x00000580);
	writel(0x00080303, ctrl + 0x00000584);
	writel(x8 ? 0x0018431f : 0x00183f1f, ctrl + 0x00000588);
	writel(x8 ? 0x1c0c0403 : 0x180c0403, ctrl + 0x00000590);
	writel(0x0410000f, ctrl + 0x00000594);
	writel(0x00000000, ctrl + 0x00000500);
	writel(0x00000000, ctrl + 0x00000504);
	writel(0x00000000, ctrl + 0x00000508);
	writel(0x00000000, ctrl + 0x0000050c);
	writel(0x009d0009, ctrl + 0x0000005c);
	writel(0x00000000, ctrl + 0x00000c00);
	writel(0x00010001, ctrl + 0x000005ac);
	writel(0x12c00147, ctrl + 0x000005b8);
	writel(0x00000070, ctrl + 0x00000a80);
	writel(x8 ? 0x0000160a : 0x0000150b, ctrl + 0x00000d08);
	writel(0x0f000001, ctrl + 0x00000c80);
	writel(0x0f00007f, ctrl + 0x00000c88);
	writel(0x00000098, ctrl + 0x00000650);
	writel(0x002faf09, ctrl + 0x00000d30);
	writel(0x180009c5, ctrl + 0x00000d34);
}

static void k3_lpddr5_configure_ports(struct k3_ddr *ddr, unsigned int channel)
{
	void __iomem *ctrl = ddr->ctrl[channel];

	writel(0x00000000, ctrl + 0x00020000);
	writel(0x0000501f, ctrl + 0x00020004);
	writel(0x0000501f, ctrl + 0x00021004);
	writel(0x0000501f, ctrl + 0x00022004);
	writel(0x0000501f, ctrl + 0x00023004);
	writel(0x0000501f, ctrl + 0x00024004);
	writel(0x0000501f, ctrl + 0x00020008);
	writel(0x0000501f, ctrl + 0x00021008);
	writel(0x0000501f, ctrl + 0x00022008);
	writel(0x0000501f, ctrl + 0x00023008);
	writel(0x0000501f, ctrl + 0x00024008);
	writel(0x00000000, ctrl + 0x00020090);
	writel(0x00000000, ctrl + 0x00021090);
	writel(0x00000000, ctrl + 0x00022090);
	writel(0x00000000, ctrl + 0x00023090);
	writel(0x00000000, ctrl + 0x00024090);
	writel(0x00000000, ctrl + 0x00020094);
	writel(0x00000000, ctrl + 0x00021094);
	writel(0x00000000, ctrl + 0x00022094);
	writel(0x00000000, ctrl + 0x00023094);
	writel(0x00000000, ctrl + 0x00024094);
	writel(0x00000000, ctrl + 0x00020098);
	writel(0x00000000, ctrl + 0x00021098);
	writel(0x00000000, ctrl + 0x00022098);
	writel(0x00000000, ctrl + 0x00023098);
	writel(0x00000000, ctrl + 0x00024098);
	writel(0x00000e00, ctrl + 0x0002009c);
	writel(0x00000e00, ctrl + 0x0002109c);
	writel(0x00000e00, ctrl + 0x0002209c);
	writel(0x00000e00, ctrl + 0x0002309c);
	writel(0x00000e00, ctrl + 0x0002409c);
	writel(0x00000000, ctrl + 0x000200a0);
	writel(0x00000000, ctrl + 0x000210a0);
	writel(0x00000000, ctrl + 0x000220a0);
	writel(0x00000000, ctrl + 0x000230a0);
	writel(0x00000000, ctrl + 0x000240a0);
}

static int k3_lpddr5_configure_addrmap(struct k3_ddr *ddr, unsigned int channel)
{
	const struct k3_ddr_profile *profile = ddr->profile;
	void __iomem *ctrl = ddr->ctrl[channel];
	u32 cs_map, addrmap7;
	u32 addrmap12 = 0;

	switch (profile->part_size_mb) {
	case SZ_4G / SZ_1M:
		cs_map = 0x0000003f;
		addrmap7 = 0x1f1f0808;
		break;
	case SZ_8G / SZ_1M:
		cs_map = 0x00000018;
		addrmap7 = 0x1f1f0808;
		break;
	case (SZ_8G + SZ_4G) / SZ_1M:
		cs_map = 0x00000019;
		addrmap7 = 0x1f080808;
		/* Exclude the unused quarter of the 16 GiB address range. */
		addrmap12 = 0x00000004;
		break;
	case SZ_16G / SZ_1M:
		cs_map = 0x00000019;
		addrmap7 = 0x1f080808;
		break;
	default:
		return -EOPNOTSUPP;
	}

	writel(cs_map, ctrl + K3_DDR_ADDRMAP(1));
	writel(0x003f0903, ctrl + K3_DDR_ADDRMAP(3));
	writel(0x00000101, ctrl + K3_DDR_ADDRMAP(4));
	writel(0x1f030303, ctrl + K3_DDR_ADDRMAP(5));
	writel(0x03030300, ctrl + K3_DDR_ADDRMAP(6));
	writel(addrmap7, ctrl + K3_DDR_ADDRMAP(7));
	writel(0x08080808, ctrl + K3_DDR_ADDRMAP(8));
	writel(0x08080808, ctrl + K3_DDR_ADDRMAP(9));
	writel(0x08080808, ctrl + K3_DDR_ADDRMAP(10));
	writel(0x00000808, ctrl + K3_DDR_ADDRMAP(11));
	writel(addrmap12, ctrl + K3_DDR_ADDRMAP(12));

	return 0;
}

static int k3_lpddr5_controller_pre_train(struct k3_ddr *ddr, unsigned int channel)
{
	void __iomem *ctrl = ddr->ctrl[channel];
	int ret;

	writel(0x00000002, ctrl + K3_DDR_OPCTRL1);
	writel(0xc0020002, ctrl + K3_DDR_INITTMG0);
	writel(0x00000811, ctrl + K3_DDR_PWRCTL);
	writel(0x00000800, ctrl + K3_DDR_PWRCTL);
	writel(0x00000001, ctrl + K3_DDR_RFSHCTL0);

	setbits_le32(ddr->cfg[channel] + K3_DDR_CFG_CLK_CTRL, BIT(22));
	setbits_le32(ddr->cfg[channel] + K3_DDR_CFG_CLK_CTRL, BIT(1));

	writel(0x80000000, ctrl + K3_DDR_ZQCTL0);
	writel(0xc000012c, ctrl + 0x000005b4);

	k3_ddr_start_sw_done(ddr, channel);
	writel(0x00000001, ctrl + K3_DDR_ZQCTL2);
	ret = k3_ddr_wait_sw_done_ack(ddr, channel);
	if (ret)
		return ret;

	k3_ddr_start_sw_done(ddr, channel);
	writel(0x00010014, ctrl + K3_DDR_DFIMISC);
	ret = k3_ddr_wait_sw_done_ack(ddr, channel);
	if (ret)
		return ret;

	writel(0x00000000, ctrl + K3_DDR_RFSHCTL0);

	return 0;
}

static int k3_lpddr5_ctrl_init(struct k3_ddr *ddr, unsigned int channel)
{
	int ret;

	ret = k3_ddr_clock_init(ddr, channel);
	if (ret)
		return ret;

	k3_lpddr5_configure_controller(ddr, channel);
	k3_lpddr5_configure_parameters(ddr, channel);
	k3_lpddr5_configure_ports(ddr, channel);
	k3_ddr_configure_sar(ddr, channel);

	ret = k3_lpddr5_configure_addrmap(ddr, channel);
	if (ret)
		return ret;

	return k3_lpddr5_controller_pre_train(ddr, channel);
}

static u16 k3_lpddr5_phy_io_value(bool x8, u32 csr, u16 value)
{
	const struct k3_ddr_io_para *io = &k3_ddr_lpddr5_io_para;
	u32 reg_offset = csr & 0xfff;
	u32 reg_base = csr & ~0xfff;

	if (reg_base >= 0x10000 && reg_base <= 0x13000) {
		switch (reg_offset) {
		case 0x40:
		case 0x42:
		case 0x43:
		case 0x44:
		case 0x45:
			return io->write_ds | (io->write_ds << 8);
		}
	}

	if ((reg_base == 0x30000 || reg_base == 0x31000) &&
	    reg_offset >= 0x40 && reg_offset <= 0x43)
		return io->write_ds | (io->write_ds << 8);

	if (reg_base >= 0x10000 && reg_base <= 0x13000) {
		switch (reg_offset) {
		case 0x48:
		case 0x4a:
		case 0x4b:
		case 0x4c:
		case 0x4d:
			return io->rx_odt << 8;
		}
	}

	if (csr == K3_PHY_MB_MR3 || csr == K3_PHY_MB_MR3 + 1)
		return io->pdds | (io->pdds << 8);

	if (csr == K3_PHY_MB_MR11 || csr == K3_PHY_MB_MR11 + 1) {
		value = io->dq_odt | (io->ca_odt << 4);
		value |= (io->nt_odt != K3_DDR_R_OFF) << 3;
		return value | (value << 8);
	}

	if (csr == K3_PHY_MB_MR17 || csr == K3_PHY_MB_MR17 + 1) {
		value = BIT(3) | BIT(5);
		value |= io->soc_odt | (io->soc_odt << 8);
		value |= (x8 << 7) | (x8 << 15);
		return value;
	}

	if (csr == K3_PHY_MB_MR41 || csr == K3_PHY_MB_MR41 + 1) {
		value = io->nt_odt << 5;
		return value | (value << 8);
	}

	/* Always enable 2D training (0) for supported LPDDR5 profiles. */
	if (csr == K3_PHY_MB_DISABLE_2D)
		return 0;

	return value;
}

static void k3_lpddr5_phy_write_cfg(struct k3_ddr *ddr, unsigned int channel,
				    const struct k3_ddr_phy_table *table,
				    const struct k3_ddr_phy_overrides *overrides)
{
	const struct k3_ddr_phy_override *regs = overrides->regs;
	bool x8 = ddr->profile->device_width == 8;
	const struct k3_ddr_phy_cfg *cfg;
	const u16 *values;
	u32 base, csr;
	int i, j, k;
	int count;
	u16 value;

	for (i = 0; i < table->count; i++) {
		cfg = &table->cfg[i];
		base = FIELD_GET(K3_DDR_PHY_CFG_ADDR, cfg->opaddr);

		if (FIELD_GET(K3_DDR_PHY_CFG_OP, cfg->opaddr) == K3_DDR_PHY_CFG_RANGE) {
			values = cfg->range.values;
			count = cfg->range.count;
		} else {
			values = &cfg->value;
			count = 1;
		}

		for (j = 0; j < count; j++) {
			value = values[j];
			csr = base + j;

			for (k = 0; k < overrides->count; k++) {
				if (regs[k].csr == csr)
					break;
			}

			if (k < overrides->count) {
				if (regs[k].flags & K3_DDR_PHY_SKIP)
					continue;

				value = regs[k].value;
			}

			value = k3_lpddr5_phy_io_value(x8, csr, value);

			k3_phy_write(ddr, channel, csr, value);
		}
	}
}

static int k3_lpddr5_phy_train(struct k3_ddr *ddr, unsigned int channel)
{
	const struct k3_ddr_profile *profile = ddr->profile;
	struct k3_ddr_phy_overrides post = {};
	struct k3_ddr_phy_overrides pre = {};
	int ret;

	if (profile->device_width == 16) {
		if (profile->ranks == 1) {
			pre = k3_ddr_lpddr5_pre_srank_x16_overrides;
			post = k3_ddr_lpddr5_post_srank_x16_overrides;
		} else {
			pre = k3_ddr_lpddr5_pre_drank_x16_overrides;
			post = k3_ddr_lpddr5_post_drank_x16_overrides;
		}
	}

	k3_lpddr5_phy_write_cfg(ddr, channel, &k3_ddr_lpddr5_phy_init_table, &pre);

	ret = k3_ddr_phy_load_imem(ddr, channel);
	if (ret)
		return ret;

	k3_ddr_phy_zero_dmem(ddr, channel);
	k3_lpddr5_phy_write_cfg(ddr, channel, &k3_ddr_lpddr5_pre_train_table, &pre);

	setbits_le32(ddr->ctrl[channel] + K3_DDR_PWRCTL, BIT(11));

	k3_ddr_phy_start_pmu(ddr, channel);
	ret = k3_ddr_phy_wait_training(ddr, channel);
	k3_ddr_phy_halt_pmu(ddr, channel);
	if (ret)
		return ret;

	k3_lpddr5_phy_write_cfg(ddr, channel, &k3_ddr_lpddr5_post_train_table, &post);

	return 0;
}

static int k3_lpddr5_ctrl_enable(struct k3_ddr *ddr, unsigned int channel)
{
	void __iomem *ctrl = ddr->ctrl[channel];
	int port, ret;
	u32 value;

	k3_ddr_start_sw_done(ddr, channel);
	writel(0x00010034, ctrl + K3_DDR_DFIMISC);
	ret = k3_ddr_wait_sw_done_ack(ddr, channel);
	if (ret)
		return ret;

	ret = readl_poll_timeout(ctrl + K3_DDR_DFISTAT, value, value & BIT(0),
				 K3_DDR_REG_TIMEOUT_US);
	if (ret)
		return ret;

	k3_ddr_start_sw_done(ddr, channel);
	writel(0x00010015, ctrl + K3_DDR_DFIMISC);
	ret = k3_ddr_wait_sw_done_ack(ddr, channel);
	if (ret)
		return ret;

	writel(0, ctrl + K3_DDR_PWRCTL);

	ret = readl_poll_timeout(ctrl + K3_DDR_STAT, value, (value & GENMASK(1, 0)) == 1,
				 K3_DDR_REG_TIMEOUT_US);
	if (ret)
		return ret;

	k3_ddr_start_sw_done(ddr, channel);
	writel(0xc0000000, ctrl + K3_DDR_DFIUPD0);
	ret = k3_ddr_wait_sw_done_ack(ddr, channel);
	if (ret)
		return ret;

	writel(0, ctrl + K3_DDR_ZQCTL0);

	k3_ddr_start_sw_done(ddr, channel);
	writel(0, ctrl + K3_DDR_ZQCTL2);
	ret = k3_ddr_wait_sw_done_ack(ddr, channel);
	if (ret)
		return ret;

	writel(0, ctrl + K3_DDR_RFSHCTL0);
	writel(0x10, ctrl + K3_DDR_PWRCTL);
	writel(0xe000012c, ctrl + 0x5b4);
	writel(0, ctrl + K3_DDR_OPCTRL1);

	for (port = 0; port < 5; port++)
		writel(1, ctrl + 0x20090 + port * 0x1000);

	return 0;
}

int k3_ddr_lpddr5_init(struct k3_ddr *ddr)
{
	unsigned int channel;
	int ret;

	for (channel = 0; channel < K3_DDR_NUM_CHANNELS; channel++) {
		ret = k3_lpddr5_ctrl_init(ddr, channel);
		if (ret) {
			dev_err(ddr->dev, "channel %u controller init failed: %d\n", channel, ret);
			return ret;
		}

		ret = k3_lpddr5_phy_train(ddr, channel);
		if (ret) {
			dev_err(ddr->dev, "channel %u PHY training failed: %d\n", channel, ret);
			return ret;
		}

		ret = k3_lpddr5_ctrl_enable(ddr, channel);
		if (ret) {
			dev_err(ddr->dev, "channel %u controller enable failed: %d\n",
				channel, ret);
			return ret;
		}
	}

	return 0;
}
