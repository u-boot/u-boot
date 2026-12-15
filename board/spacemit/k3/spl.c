// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2026 Junhui Liu <junhui.liu@pigmoral.tech>
 */

#include <asm/arch/spl.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include <display_options.h>
#include <dm/device.h>
#include <dm/uclass.h>
#include <errno.h>
#include <fdt_support.h>
#include <linux/bitops.h>
#include <linux/string.h>
#include <soc/spacemit/k3-ddr.h>
#include <spl.h>
#include <tlv_eeprom.h>

#define K3_TLV_CODE_DDR_PART_NUMBER	0x45

#define K3_BOOT_MODE_REG		0xd4282d10
#define K3_BOOT_MODE_MASK		GENMASK(11, 0)

enum k3_boot_mode {
	K3_BOOT_MODE_USB = 0x55a,
	K3_BOOT_MODE_UART = 0x66b,
	K3_BOOT_MODE_EMMC = 0xb00,
	K3_BOOT_MODE_NOR = 0xb01,
	K3_BOOT_MODE_NAND = 0xb02,
	K3_BOOT_MODE_UFS = 0xb03,
	K3_BOOT_MODE_SD = 0xb10,
};

DECLARE_GLOBAL_DATA_PTR;

void spl_perform_board_fixups(struct spl_image_info *spl_image)
{
	if (spl_image->fdt_addr)
		fdt_fixup_memory(spl_image->fdt_addr, gd->ram_base, gd->ram_size);
}

static int read_ddr_part_number(char *part, size_t part_size)
{
	struct tlvinfo_header *header;
	u8 contents[TLV_INFO_MAX_LEN];
	struct tlvinfo_tlv *entry;
	u8 *end;
	int ret;

	ret = read_tlvinfo_tlv_eeprom(contents, &header, &entry, 0);
	if (ret)
		return ret;

	end = (u8 *)(header + 1) + be16_to_cpu(header->totallen);

	while ((u8 *)entry + sizeof(*entry) <= end) {
		if ((u8 *)entry + sizeof(*entry) + entry->length > end)
			return -EINVAL;

		if (entry->type == TLV_CODE_CRC_32)
			break;

		if (entry->type == K3_TLV_CODE_DDR_PART_NUMBER) {
			if (!entry->length || entry->length >= part_size)
				return -EINVAL;

			memcpy(part, entry->value, entry->length);
			part[entry->length] = '\0';

			return 0;
		}

		entry = (void *)(entry->value + entry->length);
	}

	return -ENOENT;
}

static int setup_ddr_plat(void)
{
	struct k3_ddr_plat *plat;
	struct udevice *dev;

	dev = uclass_try_first_device(UCLASS_RAM);
	if (!dev)
		return -ENODEV;

	if (!device_is_compatible(dev, "spacemit,k3-ddrc"))
		return -ENODEV;

	plat = dev_get_plat(dev);

	if (read_ddr_part_number(plat->part_number, sizeof(plat->part_number)))
		plat->part_number[0] = '\0';

	return 0;
}

int spl_board_init_f(void)
{
	int ret;

	ret = setup_ddr_plat();
	if (ret) {
		printf("DDR identification failed: %d\n", ret);
		return ret;
	}

	puts("DRAM:  ");
	ret = spl_dram_init();
	if (ret)
		return ret;
	print_size(gd->ram_size, "\n");

	return 0;
}

u32 spl_boot_device(void)
{
	u32 mode = readl((void __iomem *)K3_BOOT_MODE_REG) & K3_BOOT_MODE_MASK;

	switch (mode) {
	case K3_BOOT_MODE_USB:
		return BOOT_DEVICE_BOARD;
	case K3_BOOT_MODE_UART:
		return BOOT_DEVICE_UART;
	case K3_BOOT_MODE_EMMC:
		return BOOT_DEVICE_MMC2;
	case K3_BOOT_MODE_NOR:
		return BOOT_DEVICE_SPI;
	case K3_BOOT_MODE_NAND:
		return BOOT_DEVICE_NAND;
	case K3_BOOT_MODE_SD:
		return BOOT_DEVICE_MMC1;
	default:
		return BOOT_DEVICE_NONE;
	}
}

void *board_spl_fit_buffer_addr(ulong fit_size, int sectors, int bl_len)
{
	return (void *)CONFIG_SPL_LOAD_FIT_ADDRESS;
}
