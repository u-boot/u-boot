// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for writing a stream to a block device or to memory
 */

#include <blk.h>
#include <lmb.h>
#include <mapmem.h>
#include <part.h>
#include <stream_sink.h>
#include <asm/global_data.h>
#include <u-boot/uuid.h>
#include <test/lib.h>
#include <test/test.h>
#include <test/ut.h>
#include <linux/sizes.h>

DECLARE_GLOBAL_DATA_PTR;

#define DATA_LEN	3000

/* No two blocks of the data are alike, so that a misplaced one shows. */
static void fill(u8 *buf, size_t len, unsigned int seed)
{
	while (len--) {
		*buf++ = seed >> 16;
		seed = seed * 1103515245 + 12345;
	}
}

/* Feed @len bytes of @src in pieces of @piece bytes. */
static int feed(struct stream_sink *s, const u8 *src, size_t len,
		size_t piece)
{
	size_t done, n;
	int ret;

	for (done = 0; done < len; done += n) {
		n = min(piece, len - done);
		ret = sink_write(s, src + done, n);
		if (ret)
			return ret;
	}

	return 0;
}

/* Give mmc2 two named partitions, as test/cmd/rw.c does, and one without. */
static int setup_partitions(struct unit_test_state *uts,
			    struct blk_desc **desc)
{
	char guid[UUID_STR_LEN + 1] = "";
	struct disk_partition parts[3] = {
		{ .start = 48, .size = 8, .name = "data" },
		{ .start = 56, .size = 16, .name = "log" },
		{ .start = 72, .size = 8, .name = "" },
	};

	ut_asserteq(2, blk_get_device_by_str("mmc", "2", desc));
	if (CONFIG_IS_ENABLED(RANDOM_UUID)) {
		gen_rand_uuid_str(parts[0].uuid, UUID_STR_FORMAT_STD);
		gen_rand_uuid_str(parts[1].uuid, UUID_STR_FORMAT_STD);
		gen_rand_uuid_str(parts[2].uuid, UUID_STR_FORMAT_STD);
		gen_rand_uuid_str(guid, UUID_STR_FORMAT_STD);
	}
	ut_assertok(gpt_restore(*desc, guid, parts, ARRAY_SIZE(parts)));

	return 0;
}

static int lib_test_sink_blk(struct unit_test_state *uts)
{
	u8 src[DATA_LEN], back[4096];
	struct blk_desc *desc, *dev;
	lbaint_t start, count;
	struct stream_sink *s;
	u64 outlen;

	ut_assertok(setup_partitions(uts, &desc));
	fill(src, sizeof(src), 2);

	/* the whole device, with a byte offset, also as hardware partition 0 */
	ut_assertok(sink_blk_area("mmc", "2", 0x400, &dev, &start, &count));
	ut_asserteq_ptr(desc, dev);
	ut_asserteq(2, start);
	ut_asserteq(desc->lba - 2, count);
	ut_assertok(sink_blk_area("mmc", "2.0", 0, &dev, &start, &count));
	ut_asserteq(0, start);
	ut_asserteq(desc->lba, count);
	ut_assertok(sink_blk_area("mmc", "2:0", 0, &dev, &start, &count));
	ut_asserteq(0, start);
	ut_asserteq(desc->lba, count);

	/* a partition left to U-Boot's choice */
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2:", 0, &dev, &start,
					   &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2:auto", 0, &dev, &start,
					   &count));

	/* a device, hardware partition or partition number that is not there */
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "", 0, &dev, &start,
					   &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "-", 0, &dev, &start,
					   &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", ":1", 0, &dev, &start,
					   &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "#log", 0, &dev, &start,
					   &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2.:1", 0, &dev, &start,
					   &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "0x", 0, &dev, &start,
					   &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2:0x", 0, &dev, &start,
					   &count));

	/* an empty name, which matches the partition that has none */
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2#", 0, &dev, &start,
					   &count));

	/* numbers that the lookups read as 2, 0, 1 and "auto" */
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "100000002", 0, &dev,
					   &start, &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2.100000000", 0, &dev,
					   &start, &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2:100000001", 0, &dev,
					   &start, &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2:ffffffff", 0, &dev,
					   &start, &count));

	/* a partition that is not on a block device */
	ut_asserteq(-ENODEV, sink_blk_area("hostfs", "0:1", 0, &dev, &start,
					   &count));

	/* a hardware partition above 7 on MMC, also at a second try */
	ut_asserteq(-ENODEV, sink_blk_area("mmc", "2.8", 0, &dev, &start,
					   &count));
	ut_asserteq(-ENODEV, sink_blk_area("mmc", "2.8", 0, &dev, &start,
					   &count));

	/* a partition by number and by name */
	ut_assertok(sink_blk_area("mmc", "2:1", 0, &dev, &start, &count));
	ut_asserteq(48, start);
	ut_asserteq(8, count);
	ut_assertok(sink_blk_area("mmc", "2#log", 0x200, &dev, &start,
				  &count));
	ut_asserteq(57, start);
	ut_asserteq(15, count);

	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2:1", 0x100, &dev, &start,
					   &count));
	ut_asserteq(-EINVAL, sink_blk_area("mmc", "2:1", 8 * 512, &dev,
					   &start, &count));
	ut_asserteq(-ENODEV, sink_blk_area("mmc", "9", 0, &dev, &start,
					   &count));
	ut_asserteq(-ENODEV, sink_blk_area("mmc", "2:7", 0, &dev, &start,
					   &count));
	ut_asserteq(-ENODEV, sink_blk_area("mmc", "2#none", 0, &dev, &start,
					   &count));

	/* 3000 bytes into "log", a 1 KiB buffer; the tail block is padded */
	memset(back, 0xff, sizeof(back));
	ut_asserteq(sizeof(back) / 512, blk_dwrite(desc, 56, 8, back));
	ut_assertok(sink_blk_area("mmc", "2#log", 0, &dev, &start, &count));
	s = sink_to_blk(dev, start, count, 1024);
	ut_assertnonnull(s);
	ut_assertok(feed(s, src, sizeof(src), 7));
	ut_assertok(sink_finish(s, &outlen));
	ut_asserteq(DATA_LEN, outlen);
	ut_asserteq(sizeof(back) / 512, blk_dread(desc, 56, 8, back));
	ut_asserteq_mem(src, back, DATA_LEN);
	ut_assert(!memchr_inv(back + DATA_LEN, 0, 3072 - DATA_LEN));
	ut_assert(!memchr_inv(back + 3072, 0xff, sizeof(back) - 3072));

	/* an aborted stream leaves the buffered tail unwritten */
	memset(back, 0xff, sizeof(back));
	ut_asserteq(sizeof(back) / 512, blk_dwrite(desc, 56, 8, back));
	s = sink_to_blk(dev, 56, 8, 1024);
	ut_assertnonnull(s);
	ut_assertok(feed(s, src, 1500, 1500));
	sink_abort(s);
	ut_asserteq(sizeof(back) / 512, blk_dread(desc, 56, 8, back));
	ut_asserteq_mem(src, back, 1024);
	ut_assert(!memchr_inv(back + 1024, 0xff, sizeof(back) - 1024));

	/* "data" is 4 KiB: the flush of the fifth KiB fails */
	s = sink_to_blk(dev, 48, 8, 1024);
	ut_assertnonnull(s);
	ut_assertok(feed(s, src, sizeof(src), sizeof(src)));
	ut_asserteq(-ENOSPC, feed(s, src, sizeof(src), sizeof(src)));
	ut_asserteq(-ENOSPC, sink_finish(s, NULL));
	/* the first block of "log" is as the aborted stream left it */
	ut_asserteq(1, blk_dread(desc, 56, 1, back));
	ut_asserteq_mem(src, back, 512);

	/* the write buffer must be a multiple of the block size */
	ut_assertnull(sink_to_blk(dev, 48, 8, 1000));

	/* a stream over the partition table: the device has none afterwards */
	ut_asserteq(PART_TYPE_EFI, desc->part_type);
	memset(back, 0, sizeof(back));
	s = sink_to_blk(dev, 0, 8, 1024);
	ut_assertnonnull(s);
	ut_assertok(feed(s, back, sizeof(back), sizeof(back)));
	ut_assertok(sink_finish(s, NULL));
	ut_asserteq(PART_TYPE_UNKNOWN, desc->part_type);
	ut_assertok(setup_partitions(uts, &desc));

	return 0;
}
LIB_TEST(lib_test_sink_blk, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);

static int sink_mem_run(struct unit_test_state *uts, ulong addr)
{
	phys_addr_t noov = addr + SZ_2M;
	u8 src[DATA_LEN], *out;
	struct stream_sink *s;
	u64 outlen;

	fill(src, sizeof(src), 3);
	out = map_sysmem(addr, SZ_2M);

	/* exactly the room there is, in pieces of 7 bytes */
	memset(out, 0xff, DATA_LEN + 1);
	s = sink_to_mem(addr, DATA_LEN);
	ut_assertnonnull(s);
	ut_assertok(feed(s, src, sizeof(src), 7));
	ut_assertok(sink_finish(s, &outlen));
	ut_asserteq(DATA_LEN, outlen);
	ut_asserteq_mem(src, out, DATA_LEN);
	ut_asserteq(0xff, out[DATA_LEN]);

	/* the same place again: the first stream's memory is free to take */
	s = sink_to_mem(addr, DATA_LEN);
	ut_assertnonnull(s);
	ut_assertok(feed(s, src, sizeof(src), sizeof(src)));
	ut_assertok(sink_finish(s, NULL));

	/* one byte too many */
	s = sink_to_mem(addr, DATA_LEN - 1);
	ut_assertnonnull(s);
	ut_asserteq(-ENOSPC, feed(s, src, sizeof(src), sizeof(src)));
	ut_asserteq(-ENOSPC, sink_finish(s, &outlen));
	ut_asserteq(DATA_LEN - 1, outlen);

	/* memory reserved with LMB_NOOVERWRITE stops the output */
	ut_assertok(lmb_alloc_mem(LMB_MEM_ALLOC_ADDR, 0, &noov, SZ_4K,
				  LMB_NOOVERWRITE));
	s = sink_to_mem(noov - 1000, SZ_1M);
	ut_assertnonnull(s);
	ut_assertok(feed(s, src, 1000, 1000));
	ut_asserteq(-EFAULT, feed(s, src, 1, 1));
	ut_asserteq(-EFAULT, sink_finish(s, &outlen));
	ut_asserteq(1000, outlen);

	/* an area that wraps around the address space */
	ut_assertnull(sink_to_mem(~0UL - 10, 100));

	unmap_sysmem(out);

	return 0;
}

static int lib_test_sink_mem(struct unit_test_state *uts)
{
	ulong addr = gd->ram_base + SZ_4M;
	struct lmb store;
	int ret;

	ut_assertok(lmb_push(&store));
	ret = lmb_add(gd->ram_base, gd->ram_size);
	if (!ret)
		ret = sink_mem_run(uts, addr);
	lmb_pop(&store);

	return ret;
}
LIB_TEST(lib_test_sink_mem, UTF_CONSOLE);
