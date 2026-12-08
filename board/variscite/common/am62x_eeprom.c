// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2023-2025 Variscite Ltd. - https://www.variscite.com/
 *
 */

#include <asm/arch/hardware.h>
#include <asm/io.h>
#include <command.h>
#include <cpu_func.h>
#include <dm.h>
#include <errno.h>
#include <fdt_support.h>
#include <i2c.h>
#include <u-boot/crc.h>

#include "am62x_eeprom.h"

int var_eeprom_is_valid(struct var_eeprom *ep)
{
	if (htons(ep->magic) != VAR_EEPROM_MAGIC) {
		debug("Invalid EEPROM magic 0x%04x, expected 0x%04x\n",
		      htons(ep->magic), VAR_EEPROM_MAGIC);
		return 0;
	}

	return 1;
}

int read_eeprom_header(void)
{
	struct var_eeprom *ep = VAR_EEPROM_DATA;
	struct var_eeprom eeprom = {0};
	int ret = 0;

	if (!var_eeprom_is_valid(ep)) {
		ret = var_eeprom_read_header(&eeprom);
		if (ret) {
			printf("%s EEPROM read failed.\n", __func__);
			return -EIO;
		}
		memcpy(ep, &eeprom, sizeof(*ep));
	}

	return ret;
}

int var_eeprom_get_dram_size(struct var_eeprom *ep, uint64_t *size)
{
	/* No data in EEPROM - return default DRAM size */
	if (!var_eeprom_is_valid(ep)) {
		*size = DEFAULT_SDRAM_SIZE;
		return 0;
	}

	*size = ((uint64_t)ep->dramsize * 128UL) * (1UL << 20);

	return 0;
}

static int var_eeprom_get_dev(struct udevice **devp)
{
	int ret;
	struct udevice *bus;

	ret = uclass_get_device_by_name(UCLASS_I2C, VAR_EEPROM_I2C_BUS_NAME, &bus);
	if (ret) {
		printf("%s: No EEPROM I2C bus %s\n", __func__, VAR_EEPROM_I2C_BUS_NAME);
		return ret;
	}

	ret = dm_i2c_probe(bus, VAR_EEPROM_I2C_ADDR, 0, devp);
	if (ret) {
		printf("%s: I2C EEPROM probe failed\n", __func__);
		return ret;
	}

	i2c_set_chip_offset_len(*devp, 1);
	i2c_set_chip_addr_offset_mask(*devp, 1);

	return 0;
}

int var_eeprom_read_header(struct var_eeprom *e)
{
	int ret;
	struct udevice *dev;

	ret = var_eeprom_get_dev(&dev);
	if (ret) {
		printf("%s: Failed to detect I2C EEPROM\n", __func__);
		return ret;
	}

	/* Read EEPROM header to memory */
	ret = dm_i2c_read(dev, VAR_EEPROM_HEADER_ADDR, (void *)e, sizeof(*e));
	if (ret) {
		printf("%s: EEPROM read failed, ret=%d\n", __func__, ret);
		return ret;
	}

	return 0;
}

#ifndef CONFIG_SPL_BUILD
void var_eeprom_print_prod_info(struct var_eeprom *ep)
{
	u8 partnum[8] = {0};

	flush_dcache_all();

	if (!var_eeprom_is_valid(ep)) {
		printf("%s Error: EEPROM is not valid\n", __func__);
		return;
	}

	/* Read first part of P/N  */
	memcpy(partnum, ep->partnum, sizeof(ep->partnum));

	/* Read second part of P/N  */
	memcpy(partnum + sizeof(ep->partnum), ep->partnum2, sizeof(ep->partnum2));

	printf("\nPart number: VSM-AM62P-%.*s\n", (int)sizeof(partnum), partnum);

	printf("Assembly: AS%.*s\n", (int)sizeof(ep->assembly), (char *)ep->assembly);

	printf("Production date: %.*s %.*s %.*s\n",
	       4, /* YYYY */
	       (char *)ep->date,
	       3, /* MMM */
	       ((char *)ep->date) + 4,
	       2, /* DD */
	       ((char *)ep->date) + 4 + 3);

	printf("Serial Number: %02x:%02x:%02x:%02x:%02x:%02x\n",
	       ep->mac[0], ep->mac[1], ep->mac[2], ep->mac[3], ep->mac[4], ep->mac[5]);

	debug("EEPROM version: 0x%x\n", ep->version);
	debug("SOM features: 0x%x\n", ep->features);

	printf("SOM revision: %d.%d\n",
	       (int)SOMREV_MAJOR(ep->somrev),
	       (int)SOMREV_MINOR(ep->somrev));

	if (ep->dramsize < 8)
		debug("DRAM size: %d MiB\n", ep->dramsize * 128);
	else
		debug("DRAM size: %d GiB\n", (ep->dramsize * 128) / 1024);

	printf("DRAM PN: VIC%04d\n\n", ep->ddr_partnum);
}
#endif
