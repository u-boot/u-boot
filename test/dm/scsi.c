// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2015 Google, Inc
 */

#include <blk.h>
#include <dm.h>
#include <os.h>
#include <part.h>
#include <scsi.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dm/root.h>
#include <dm/test.h>
#include <test/test.h>
#include <test/ut.h>

#define LARGE_FILE	"scsi-large.img"
#define LARGE_BLKSZ	512
#define LARGE_LIMIT	(1ULL << 32)
#define LARGE_BLOCKS	(LARGE_LIMIT + 0x800)

/* Test that sandbox SCSI works correctly */
static int dm_test_scsi_base(struct unit_test_state *uts)
{
	const struct disk_partition *info;
	const struct disk_part *part;
	struct udevice *dev;

	ut_assertok(scsi_scan(false));

	/*
	 * We expect some sort of partition on the disk image, created by
	 * test_ut_dm_init()
	 */
	ut_assertok(uclass_first_device_err(UCLASS_PARTITION, &dev));

	part = dev_get_uclass_plat(dev);
	ut_asserteq(1, part->partnum);

	info = &part->gpt_part_info;
	ut_asserteq_str("sda1", info->name);
	ut_asserteq_str("0x83", info->type);
	ut_asserteq(0x83 /* linux */, info->sys_ind);

	return 0;
}
DM_TEST(dm_test_scsi_base, UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test access to a disk with more than 2^32 blocks */
static int dm_test_scsi_large(struct unit_test_state *uts)
{
	char low[LARGE_BLKSZ], high[2 * LARGE_BLKSZ], buf[2 * LARGE_BLKSZ];
	const lbaint_t limit = (lbaint_t)LARGE_LIMIT;
	const off_t last = LARGE_BLOCKS * LARGE_BLKSZ - 1;
	struct udevice *dev, *blk;
	struct blk_desc *desc;
	ofnode node;
	bool ok;
	int fd, ret;

	if (sizeof(lbaint_t) < sizeof(u64))
		return -EAGAIN;

	node = ofnode_find_subnode(oftree_root(oftree_default()), "scsi-large");
	ut_assert(ofnode_valid(node));
	ut_assertok(lists_bind_fdt(dm_root(), node, &dev, NULL, false));

	/* Not every filesystem can hold a sparse file of this size */
	fd = os_open(LARGE_FILE, OS_O_RDWR | OS_O_CREAT | OS_O_TRUNC);
	ut_assert(fd >= 0);
	ok = os_lseek(fd, last, OS_SEEK_SET) == last && os_write(fd, "", 1) == 1;
	os_close(fd);
	if (!ok) {
		os_unlink(LARGE_FILE);
		return -EAGAIN;
	}

	/* The driver keeps the file open after the unlink */
	ret = device_probe(dev);
	os_unlink(LARGE_FILE);
	ut_assertok(ret);

	ut_assertok(scsi_scan_dev(dev, false));
	ut_assertok(blk_get_from_parent(dev, &blk));
	desc = dev_get_uclass_plat(blk);
	ut_asserteq_64(LARGE_BLOCKS, desc->lba);
	ut_asserteq(LARGE_BLKSZ, desc->blksz);

	/* A truncated block number would hit the low block */
	memset(low, 'l', sizeof(low));
	memset(high, 'h', sizeof(high));
	ut_asserteq(1, blk_write(blk, 8, 1, low));
	ut_asserteq(1, blk_write(blk, limit + 8, 1, high));
	ut_asserteq(1, blk_read(blk, 8, 1, buf));
	ut_asserteq_mem(low, buf, LARGE_BLKSZ);
	ut_asserteq(1, blk_read(blk, limit + 8, 1, buf));
	ut_asserteq_mem(high, buf, LARGE_BLKSZ);

	/* Cross the limit in one request */
	ut_asserteq(2, blk_write(blk, limit - 1, 2, high));
	ut_asserteq(2, blk_read(blk, limit - 1, 2, buf));
	ut_asserteq_mem(high, buf, sizeof(high));

	return 0;
}
DM_TEST(dm_test_scsi_large, UTF_SCAN_PDATA | UTF_SCAN_FDT);
