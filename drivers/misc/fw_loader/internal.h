/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2018-2019 Intel Corporation <www.intel.com>
 */
#ifndef _FW_LOADER_INTERNAL_H_
#define _FW_LOADER_INTERNAL_H_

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
 * struct phandle_part - A place for storing phandle of node and its partition
 *
 * This holds information about a phandle of the block device, and its
 * partition where the firmware would be loaded from.
 *
 * @phandle: Phandle of storage device node
 * @partition: Partition of block device
 */
struct phandle_part {
	u32 phandle;
	u32 partition;
};

/**
 * struct fw_loader_ops - driver operations for Firmware Loader uclass
 *
 * Drivers MUST support these operation. These operations are intended
 * to be used by uclass code, not directly from other code.
 */
struct fw_loader_ops {
	/**
	 * get_firmware() - get firmware from Firmware Loader driver
	 *
	 * @dev:	Firmware Loader device to read firmware from
	 */
	int (*get_firmware)(struct udevice *dev);
};

#define fw_loader_get_ops(dev)	((const struct fw_loader_ops *)(dev)->driver->ops)

/**
 * enum data_flags - Flag to indicate data as RAW or as filesystem
 *
 * DATA_RAW: Data stored as RAW.
 * DATA_FS: DATA stored as filesystem.
 */
enum data_flags {
	DATA_RAW, /* Stored in raw */
	DATA_FS,  /* Stored within a file system */
};

/**
 * struct fw_loader_plat - A place for storing all supported storage devices
 *
 * This holds information about all supported storage devices for driver use.
 *
 * @phandlepart: Attribute data for block device.
 * @mtdpart: MTD partition for ubi partition.
 * @ubivol: UBI volume-name for ubifsmount.
 * @data_type: Data type (RAW or filesystem).
 * @sfconfig: Serial flash configuration.
 * @flash: SPI flash device used for RAW offset reads.
 */
struct fw_loader_plat {
	struct phandle_part phandlepart;
	char *mtdpart;
	char *ubivol;
	enum data_flags data_type;
	struct sf_config sfconfig;
	struct udevice *flash;
};

/**
 * struct firmware - A place for storing firmware and its attribute data.
 *
 * This holds information about a firmware and its content.
 *
 * @size: Size of a file
 * @data: Buffer for file
 * @name: Filename
 * @offset: Offset of reading a file
 */
struct firmware {
	size_t size;
	const u8 *data;
	const char *name;
	u32 offset;
};

/**
 * struct fw_loader_env_info - struct for FW loader configuration from ENV
 *
 * @storage_interface: "storage_interface" ENV value
 * @dev_part: "fw_dev_part" ENV value
 * @ubi_mtdpart: "fw_ubi_mtdpart" ENV value
 * @ubi_volume: "fw_ubi_volume" ENV value
 */
struct fw_loader_env_info {
	char *storage_interface;
	char *dev_part;
	char *ubi_mtdpart;
	char *ubi_volume;
};

int generic_fw_loader_ubi_select(char *mtdpart);
void generic_fw_loader_env_info(struct fw_loader_env_info *info);
int generic_fw_loader_get_phandle_desc(struct fw_loader_plat *plat,
				       struct blk_desc **desc);

#endif
