// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2026 Kuan-Wei Chiu <visitorckw@gmail.com>
 *
 * VirtIO PMEM driver
 */

#define LOG_CATEGORY UCLASS_VIRTIO

#include <blk.h>
#include <dm.h>
#include <log.h>
#include <mapmem.h>
#include <part.h>
#include <time.h>
#include <virtio_types.h>
#include <virtio.h>
#include <virtio_ring.h>
#include <linux/types.h>

#define VIRTIO_PMEM_REQ_TYPE_FLUSH	0
#define VIRTIO_PMEM_TIMEOUT_MS		5000

struct virtio_pmem_config {
	__le64 start;
	__le64 size;
};

struct virtio_pmem_req {
	__le32 type;
};

struct virtio_pmem_resp {
	__le32 ret;
};

struct virtio_pmem_priv {
	struct virtqueue *vq;
	phys_addr_t start;
};

static ulong virtio_pmem_read(struct udevice *dev, lbaint_t start,
			      lbaint_t blkcnt, void *buffer)
{
	struct virtio_pmem_priv *priv = dev_get_priv(dev);
	struct blk_desc *desc = dev_get_uclass_plat(dev);
	phys_addr_t offset;
	size_t bytes;
	void *src;

	if (!blkcnt)
		return 0;

	if (start >= desc->lba || blkcnt > desc->lba - start)
		return -EINVAL;

	offset = (phys_addr_t)start << desc->log2blksz;
	bytes = (size_t)blkcnt << desc->log2blksz;

	src = map_sysmem(priv->start + offset, bytes);
	memcpy(buffer, src, bytes);
	unmap_sysmem(src);

	return blkcnt;
}

static ulong virtio_pmem_write(struct udevice *dev, lbaint_t start,
			       lbaint_t blkcnt, const void *buffer)
{
	struct virtio_pmem_priv *priv = dev_get_priv(dev);
	struct blk_desc *desc = dev_get_uclass_plat(dev);
	struct virtio_pmem_req req = {
		.type = cpu_to_le32(VIRTIO_PMEM_REQ_TYPE_FLUSH),
	};
	struct virtio_pmem_resp resp = {};
	struct virtio_sg req_sg = { .addr = &req, .length = sizeof(req) };
	struct virtio_sg resp_sg = { .addr = &resp, .length = sizeof(resp) };
	struct virtio_sg *sgs[2] = { &req_sg, &resp_sg };
	phys_addr_t offset;
	size_t bytes;
	unsigned int len;
	ulong start_time;
	void *dst;
	int ret;

	if (!blkcnt)
		return 0;

	if (start >= desc->lba || blkcnt > desc->lba - start)
		return -EINVAL;

	offset = (phys_addr_t)start << desc->log2blksz;
	bytes = (size_t)blkcnt << desc->log2blksz;

	dst = map_sysmem(priv->start + offset, bytes);
	memcpy(dst, buffer, bytes);
	unmap_sysmem(dst);

	ret = virtqueue_add(priv->vq, sgs, 1, 1);
	if (ret)
		return ret;

	virtqueue_kick(priv->vq);

	start_time = get_timer(0);
	while (!virtqueue_get_buf(priv->vq, &len)) {
		if (get_timer(start_time) > VIRTIO_PMEM_TIMEOUT_MS)
			return -ETIMEDOUT;
	}

	if (len < sizeof(resp) || le32_to_cpu(resp.ret) != 0)
		return -EIO;

	return blkcnt;
}

static int virtio_pmem_bind(struct udevice *dev)
{
	struct virtio_dev_priv *uc_priv = dev_get_uclass_priv(dev->parent);
	struct blk_desc *desc = dev_get_uclass_plat(dev);
	int devnum;

	desc->uclass_id = UCLASS_VIRTIO;
	desc->devnum = -ENODEV;
	devnum = blk_next_free_devnum(UCLASS_VIRTIO);
	if (devnum < 0)
		return devnum;
	desc->devnum = devnum;
	desc->part_type = PART_TYPE_UNKNOWN;

	if (uc_priv->vendor == VIRTIO_VENDOR_QEMU)
		strcpy(desc->vendor, "QEMU");
	else
		sprintf(desc->vendor, "%08x", uc_priv->vendor);
	desc->bdev = dev;

	virtio_driver_features_init(uc_priv, NULL, 0, NULL, 0);

	return 0;
}

static int virtio_pmem_probe(struct udevice *dev)
{
	struct virtio_pmem_priv *priv = dev_get_priv(dev);
	struct blk_desc *desc = dev_get_uclass_plat(dev);
	u64 start, size;

	virtio_cread(dev, struct virtio_pmem_config, start, &start);
	virtio_cread(dev, struct virtio_pmem_config, size, &size);

	if (size < 512 || (u64)(phys_addr_t)start != start ||
	    (u64)(size_t)size != size ||
	    (phys_addr_t)start + (size_t)size < (phys_addr_t)start) {
		debug("%s: invalid memory range start=0x%llx size=0x%llx\n",
		      dev->name, (unsigned long long)start,
		      (unsigned long long)size);
		return -EINVAL;
	}

	debug("%s: start = 0x%llx, size = 0x%llx (%llu MB)\n",
	      dev->name, (unsigned long long)start,
	      (unsigned long long)size, (unsigned long long)(size >> 20));

	priv->start = (phys_addr_t)start;

	desc->blksz = 512;
	desc->log2blksz = 9;
	desc->lba = size >> desc->log2blksz;

	return virtio_find_vqs(dev, 1, &priv->vq);
}

static const struct blk_ops virtio_pmem_blk_ops = {
	.read	= virtio_pmem_read,
	.write	= virtio_pmem_write,
};

U_BOOT_DRIVER(virtio_pmem) = {
	.name	= VIRTIO_PMEM_DRV_NAME,
	.id	= UCLASS_BLK,
	.ops	= &virtio_pmem_blk_ops,
	.bind	= virtio_pmem_bind,
	.probe	= virtio_pmem_probe,
	.remove	= virtio_reset,
	.priv_auto	= sizeof(struct virtio_pmem_priv),
	.flags	= DM_FLAG_ACTIVE_DMA,
};
