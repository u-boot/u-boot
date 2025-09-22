// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2018-2019 Intel Corporation <www.intel.com>
 *
 */

#include <blk.h>
#include <dm.h>
#include <dm/device.h>
#include <env.h>
#include <errno.h>
#include <fw_loader.h>
#include <linux/types.h>
#include <spi_flash.h>

#if CONFIG_IS_ENABLED(CMD_UBIFS)
#include <ubi_uboot.h>
#endif

#include "internal.h"

#if CONFIG_IS_ENABLED(CMD_UBIFS)
int generic_fw_loader_ubi_select(char *mtdpart)
{
	int ret;

	ret = ubi_part(mtdpart, NULL);
	if (ret)
		debug("Cannot find mtd partition %s\n", mtdpart);

	return ret;
}
#else
int generic_fw_loader_ubi_select(char *mtdpart)
{
	debug("Error: Cannot select ubi partition: no UBIFS support\n");
	return -ENOSYS;
}
#endif

#if CONFIG_IS_ENABLED(BLK)
static int fw_loader_get_blk_dev_from_node(ofnode node)
{
	struct udevice *parent_dev = NULL;
	struct udevice *blk_dev;
	int ret;

	ret = device_get_global_by_ofnode(node, &parent_dev);
	if (ret)
		return ret;

	ret = blk_get_from_parent(parent_dev, &blk_dev);
	if (ret)
		debug("fw_loader: No block device: %d\n", ret);

	return ret;
}
#else
static int fw_loader_get_blk_dev_from_node(ofnode node)
{
	debug("fw_loader: No block device support\n");
	return 0;
}
#endif

void generic_fw_loader_env_info(struct fw_loader_env_info *info)
{
	info->storage_interface = env_get("storage_interface");
	info->dev_part = env_get("fw_dev_part");
	info->ubi_mtdpart = env_get("fw_ubi_mtdpart");
	info->ubi_volume = env_get("fw_ubi_volume");
}

int generic_fw_loader_get_phandle_desc(struct fw_loader_plat *plat,
				       struct blk_desc **desc)
{
	struct blk_desc *disk_desc;
	struct udevice *disk_dev;
	ofnode node;
	int ret;

	node = ofnode_get_by_phandle(plat->phandlepart.phandle);

	ret = device_get_global_by_ofnode(node, &disk_dev);
	if (ret)
		return ret;

	disk_desc = blk_get_by_device(disk_dev);
	if (!disk_desc)
		return -ENODEV;

	*desc = disk_desc;

	return 0;
}

static int fw_loader_pre_probe(struct udevice *dev)
{
	struct fw_loader_plat *plat = dev_get_uclass_plat(dev);
	ofnode fw_loader_node;
	int ret;

	fw_loader_node = dev_ofnode(dev);
	if (ofnode_valid(fw_loader_node)) {
		u32 phandlepart[2];
		u32 sfconfig[2];

		if (!ofnode_read_u32_array(fw_loader_node, "phandlepart",
					   phandlepart, 2)) {
			plat->phandlepart.phandle = phandlepart[0];
			plat->phandlepart.partition = phandlepart[1];
		}

		plat->mtdpart = (char *)ofnode_read_string(fw_loader_node,
							   "mtdpart");

		plat->ubivol = (char *)ofnode_read_string(fw_loader_node,
							  "ubivol");

		if (!ofnode_read_u32_array(fw_loader_node, "sfconfig", sfconfig,
					   2)) {
			plat->data_type = DATA_RAW;
			plat->sfconfig.bus = sfconfig[0];
			plat->sfconfig.cs = sfconfig[1];
		} else {
			plat->data_type = DATA_FS;
		}
	}

	if (IS_ENABLED(CONFIG_SPI_FLASH) &&
	    plat->data_type == DATA_RAW && !plat->flash) {
		debug("bus = %d\ncs = %d\n",
		      plat->sfconfig.bus, plat->sfconfig.cs);

		ret = spi_flash_probe_bus_cs(plat->sfconfig.bus,
					     plat->sfconfig.cs,
					     &plat->flash);
		if (ret) {
			debug("fs_loader: Failed to initialize SPI flash at ");
			debug("%u:%u (error %d)\n", plat->sfconfig.bus,
			      plat->sfconfig.cs, ret);
			return -ENODEV;
		}

		if (!plat->flash)
			return -EINVAL;
	}

	if (CONFIG_IS_ENABLED(DM) && plat->phandlepart.phandle) {
		ofnode node = ofnode_get_by_phandle(plat->phandlepart.phandle);

		ret = fw_loader_get_blk_dev_from_node(node);
		if (ret)
			return ret;
	}

	return 0;
}

UCLASS_DRIVER(fw_loader) = {
	.id		= UCLASS_FIRMWARE_LOADER,
	.name		= "fw_loader",
	.pre_probe	= fw_loader_pre_probe,
	.per_device_plat_auto = sizeof(struct fw_loader_plat),
	.per_device_auto = sizeof(struct firmware),
};

/**
 * _request_firmware_prepare - Prepare firmware struct.
 *
 * @dev: An instance of a driver.
 * @name: Name of firmware file.
 * @dbuf: Address of buffer to load firmware into.
 * @size: Size of buffer.
 * @offset: Offset of a file for start reading into buffer.
 *
 * Return: Negative value if fail, 0 for successful.
 */
static int _request_firmware_prepare(struct udevice *dev,
				     const char *name, void *dbuf,
				     size_t size, u32 offset)
{
	struct fw_loader_plat *plat = dev_get_uclass_plat(dev);
	struct firmware *upriv = dev_get_uclass_priv(dev);
	char *endptr;
	u32 fw_offset;

	if (plat->data_type == DATA_RAW) {
		if (!name)
			return -EINVAL;

		fw_offset = simple_strtoul(name, &endptr, 16);
		if (name == endptr || *endptr != '\0')
			return -EINVAL;

		upriv->offset = fw_offset + offset;
	} else {
		if (!name || name[0] == '\0')
			return -EINVAL;

		upriv->offset = offset;
	}

	upriv->name = name;
	upriv->data = dbuf;
	upriv->size = size;

	return 0;
}

int request_firmware_into_buf(struct udevice *dev,
			      const char *name,
			      void *buf, size_t size, u32 offset)
{
	const struct fw_loader_ops *ops;
	int ret;

	if (!dev)
		return -EINVAL;

	ret = _request_firmware_prepare(dev, name, buf, size, offset);
	if (ret < 0) /* error */
		return ret;

	ops = fw_loader_get_ops(dev);

	if (!ops->get_firmware)
		return -EOPNOTSUPP;

	return ops->get_firmware(dev);
}
