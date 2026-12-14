// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2018-2019 Intel Corporation <www.intel.com>
 * Copyright (C) 2026 Christian Marangi <ansuelsmth@gmail.com>
 */

#define LOG_CATEGORY UCLASS_FIRMWARE_LOADER

#include <dm.h>
#include <errno.h>
#include <log.h>
#include <linux/string.h>
#include <spi_flash.h>

#include "internal.h"

/**
 * struct sf_config - A place for storing serial flash configuration
 *
 * This holds information about bus and chip-select of a serial flash
 * configuration.
 *
 * @bus: SPI bus number.
 * @cs: SPI chip selection.
 */
struct sf_config {
	u32 bus;
	u32 cs;
};

/**
 * struct spi_loader_priv - A place for storing all SPI loader info
 *
 * This holds information about all SPI loader info for driver use.
 *
 * @sfconfig: Serial flash configuration.
 * @flash: SPI flash device used for RAW offset reads.
 */
struct spi_loader_priv {
	struct sf_config sfconfig;
	struct udevice *flash;
};

/**
 * fw_get_spi_firmware - load firmware into an allocated buffer.
 * @dev: An instance of a driver.
 *
 * Return: Size of total read, negative value when error.
 */
static int fw_get_spi_firmware(struct udevice *dev)
{
	struct firmware *upriv = dev_get_uclass_priv(dev);
	struct spi_loader_priv *priv = dev_get_plat(dev);
	u32 base_offset;
	char *endptr;
	int ret;

	if (!IS_ENABLED(CONFIG_SPI_FLASH))
		return -ENOSYS;

	base_offset = simple_strtoul(upriv->name, &endptr, 16);
	if (upriv->name == endptr || *endptr != '\0')
		return -EINVAL;

	ret = spi_flash_read_dm(priv->flash, base_offset + upriv->offset,
				upriv->size, (void *)upriv->data);
	if (ret) {
		debug("Error: %d Failed to read %s from flash %zu.\n",
		      ret, upriv->name, upriv->size);
		return ret;
	}

	return upriv->size;
}

static const struct fw_loader_ops spi_loader_ops = {
	.get_firmware = fw_get_spi_firmware,
};

static int spi_loader_of_to_plat(struct udevice *dev)
{
	struct spi_loader_priv *priv = dev_get_plat(dev);
	ofnode fw_loader_node;

	fw_loader_node = dev_ofnode(dev);
	if (ofnode_valid(fw_loader_node)) {
		u32 sfconfig[2];

		if (ofnode_read_u32_array(fw_loader_node, "sfconfig",
					  sfconfig, 2))
			return -EINVAL;

		priv->sfconfig.bus = sfconfig[0];
		priv->sfconfig.cs = sfconfig[1];
	}

	return 0;
}

static int spi_loader_probe(struct udevice *dev)
{
	struct spi_loader_priv *priv = dev_get_plat(dev);
	int ret;

	ret = spi_flash_probe_bus_cs(priv->sfconfig.bus,
				     priv->sfconfig.cs,
				     &priv->flash);
	if (ret) {
		debug("fs_loader: Failed to initialize SPI flash at ");
		debug("%u:%u (error %d)\n", priv->sfconfig.bus,
		      priv->sfconfig.cs, ret);
		return -ENODEV;
	}

	return 0;
}

static const struct udevice_id spi_loader_ids[] = {
	{ .compatible = "u-boot,spi-loader"},
	{ }
};

U_BOOT_DRIVER(spi_loader) = {
	.name		= "spi-loader",
	.id		= UCLASS_FIRMWARE_LOADER,
	.of_match	= spi_loader_ids,
	.of_to_plat	= spi_loader_of_to_plat,
	.probe		= spi_loader_probe,
	.ops		= &spi_loader_ops,
	.priv_auto	= sizeof(struct spi_loader_priv),
};
