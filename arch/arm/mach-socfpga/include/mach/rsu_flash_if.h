/* SPDX-License-Identifier: GPL-2.0 */
/*
 * RSU SPI NOR access: driver model (DM_SPI_FLASH) vs legacy spi_flash_probe().
 */
#ifndef __RSU_FLASH_IF_H__
#define __RSU_FLASH_IF_H__

#include <linux/errno.h>
#include <linux/kconfig.h>
#include <linux/types.h>
#include <spi_flash.h>

#if CONFIG_IS_ENABLED(DM_SPI_FLASH)
#include <dm/device.h>
#include <linux/mtd/spi-nor.h>

static inline u32 rsu_mtd_size(struct udevice *dev)
{
	struct spi_nor *nor = dev_get_uclass_priv(dev);

	return nor ? nor->size : 0;
}

static inline int rsu_mtd_read(struct udevice *dev, u32 off, size_t len,
			       void *buf)
{
	return spi_flash_read_dm(dev, off, len, buf);
}

static inline int rsu_mtd_write(struct udevice *dev, u32 off, size_t len,
				const void *buf)
{
	return spi_flash_write_dm(dev, off, len, buf);
}

static inline int rsu_mtd_erase(struct udevice *dev, u32 off, size_t len)
{
	return spi_flash_erase_dm(dev, off, len);
}

static inline int rsu_mtd_probe(unsigned int bus, unsigned int cs,
				struct udevice **devp)
{
	return spi_flash_probe_bus_cs(bus, cs, devp);
}

static inline void rsu_mtd_unclaim(struct udevice *dev)
{
	(void)dev;
}

/*
 * Opaque session wrapper so callers can avoid #ifdef CONFIG_DM_SPI_FLASH
 * when declaring locals (checkpatch prefers no #ifdef in .c for this).
 */
struct rsu_flash {
	struct udevice *dev;
};

#else

static inline u32 rsu_mtd_size(struct spi_flash *flash)
{
	return flash->size;
}

static inline int rsu_mtd_read(struct spi_flash *flash, u32 off, size_t len,
			       void *buf)
{
	return spi_flash_read(flash, off, len, buf);
}

static inline int rsu_mtd_write(struct spi_flash *flash, u32 off, size_t len,
				const void *buf)
{
	return spi_flash_write(flash, off, len, buf);
}

static inline int rsu_mtd_erase(struct spi_flash *flash, u32 off, size_t len)
{
	return spi_flash_erase(flash, off, len);
}

static inline int rsu_mtd_probe(unsigned int bus, unsigned int cs,
				struct spi_flash **flashp)
{
	struct spi_flash *f;

	f = spi_flash_probe(bus, cs, CONFIG_SF_DEFAULT_SPEED,
			    CONFIG_SF_DEFAULT_MODE);
	if (!f)
		return -ENODEV;
	*flashp = f;
	return 0;
}

static inline void rsu_mtd_unclaim(struct spi_flash *flash)
{
	spi_flash_free(flash);
}

struct rsu_flash {
	struct spi_flash *dev;
};

#endif

static inline int rsu_flash_probe(struct rsu_flash *rf, unsigned int bus,
				  unsigned int cs)
{
	return rsu_mtd_probe(bus, cs, &rf->dev);
}

static inline u32 rsu_flash_size(struct rsu_flash *rf)
{
	return rsu_mtd_size(rf->dev);
}

static inline int rsu_flash_read(struct rsu_flash *rf, u32 off, size_t len,
				 void *buf)
{
	return rsu_mtd_read(rf->dev, off, len, buf);
}

static inline int rsu_flash_write(struct rsu_flash *rf, u32 off, size_t len,
				  const void *buf)
{
	return rsu_mtd_write(rf->dev, off, len, buf);
}

static inline int rsu_flash_erase(struct rsu_flash *rf, u32 off, size_t len)
{
	return rsu_mtd_erase(rf->dev, off, len);
}

static inline void rsu_flash_unclaim(struct rsu_flash *rf)
{
	rsu_mtd_unclaim(rf->dev);
	rf->dev = NULL;
}

#endif /* __RSU_FLASH_IF_H__ */
