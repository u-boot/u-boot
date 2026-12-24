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
/* the vectors below hold this: 256 bytes of fill(.., 4), then zeroes */
#define VEC_LEN		4000
#define VEC_FILLED	256

/* gzip -9 -n */
static const u8 vec_gz[] = {
	0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x03, 0x63, 0x90,
	0x4c, 0xfb, 0x5d, 0xaf, 0x3f, 0xa1, 0x69, 0xaa, 0x93, 0xb7, 0x6b, 0xe5,
	0x5c, 0xf1, 0xf4, 0xa7, 0x5b, 0x27, 0x37, 0x34, 0x6a, 0x9e, 0xfa, 0x2c,
	0x50, 0xe5, 0xcc, 0x1f, 0xdb, 0x75, 0xfc, 0xc5, 0xe3, 0x6b, 0x1f, 0x3e,
	0xdb, 0x17, 0x97, 0xa5, 0x84, 0x9d, 0xb2, 0xf4, 0x70, 0x13, 0xe6, 0x4b,
	0xe4, 0x9b, 0xe4, 0x75, 0xf4, 0xcf, 0x14, 0x7e, 0xd3, 0x5b, 0x1a, 0x91,
	0x76, 0xd7, 0xe7, 0x1d, 0x17, 0x32, 0x3f, 0xa8, 0xa5, 0xb2, 0xeb, 0xf2,
	0xf9, 0xd6, 0xb3, 0xbe, 0x3d, 0x8c, 0xc5, 0xc1, 0xbd, 0x3f, 0x3e, 0xfd,
	0xbc, 0xf3, 0xcf, 0xd6, 0x62, 0xa3, 0x91, 0xea, 0xba, 0xfa, 0x78, 0x3b,
	0xc9, 0xdd, 0x57, 0x26, 0x4d, 0xca, 0x62, 0xe6, 0xe8, 0x2c, 0xbc, 0x33,
	0xa9, 0x65, 0xce, 0x73, 0xa9, 0xe9, 0x39, 0x2a, 0x5a, 0x8b, 0x16, 0x2e,
	0x8e, 0xf5, 0xed, 0x7a, 0xd4, 0x79, 0x84, 0xff, 0xe5, 0x2a, 0xe3, 0x6a,
	0xf5, 0x5e, 0x06, 0x2e, 0x6e, 0xc7, 0xd3, 0x66, 0x49, 0xb6, 0xea, 0x87,
	0x8a, 0x03, 0x45, 0x9b, 0xef, 0xf8, 0xb9, 0x7e, 0xd4, 0x2a, 0xe1, 0x2e,
	0xb4, 0x5e, 0xa0, 0x94, 0x10, 0x62, 0xa4, 0x72, 0x9f, 0x69, 0xff, 0xd1,
	0xc4, 0x8d, 0x35, 0x97, 0xbf, 0xf2, 0xa5, 0xbe, 0x0b, 0x91, 0x31, 0x60,
	0x5f, 0x25, 0xf1, 0x75, 0xa6, 0x2a, 0xdf, 0xac, 0x55, 0x76, 0xe6, 0x0c,
	0x0d, 0xa7, 0x24, 0xdf, 0xab, 0xec, 0x8f, 0x3d, 0x34, 0xe3, 0x78, 0xfe,
	0xa5, 0xeb, 0xed, 0x37, 0x16, 0x4f, 0x5c, 0x13, 0x7d, 0x71, 0xf1, 0xae,
	0x8b, 0x3b, 0x22, 0x26, 0x1f, 0x79, 0x96, 0x74, 0xea, 0x9c, 0xd3, 0xb4,
	0xa5, 0x1b, 0x7e, 0x66, 0x7f, 0x31, 0xd4, 0x31, 0x98, 0xb2, 0x37, 0x4a,
	0xe0, 0xd0, 0xce, 0xfe, 0x13, 0x8a, 0xcb, 0xbd, 0x94, 0x3a, 0xff, 0xe9,
	0x5b, 0x4c, 0x3d, 0x5e, 0x98, 0xf5, 0xfa, 0xfb, 0x5f, 0x19, 0xaf, 0xfe,
	0x74, 0x83, 0xd0, 0x32, 0x86, 0x51, 0x30, 0x0a, 0x46, 0xc1, 0x28, 0x18,
	0x05, 0xa3, 0x60, 0x14, 0x8c, 0x82, 0x51, 0x30, 0x0a, 0x46, 0xc1, 0x28,
	0x18, 0x05, 0xa3, 0x60, 0x10, 0x00, 0x00, 0x2b, 0x50, 0xc4, 0x76, 0xa0,
	0x0f, 0x00, 0x00,
};

/* zstd of no data at all */
static const u8 empty_zst[] = {
	0x28, 0xb5, 0x2f, 0xfd, 0x24, 0x00, 0x01, 0x00, 0x00, 0x99, 0xe9, 0xd8,
	0x51,
};

/* zstd -19, with a checksum */
static const u8 vec_zst[] = {
	0x28, 0xb5, 0x2f, 0xfd, 0x64, 0xa0, 0x0e, 0x55, 0x08, 0x00, 0x14, 0x10,
	0x00, 0x19, 0x66, 0xfb, 0x7f, 0x2f, 0x90, 0x82, 0x95, 0x42, 0x4b, 0x45,
	0x79, 0x9d, 0x17, 0x67, 0xe5, 0xb5, 0x93, 0x80, 0x81, 0x29, 0xca, 0xf3,
	0x10, 0x7a, 0x43, 0x0f, 0x5d, 0x8a, 0xc7, 0xe8, 0xe3, 0xd6, 0xf0, 0xf3,
	0x3f, 0x73, 0x76, 0x64, 0x56, 0xca, 0x39, 0x48, 0x46, 0x13, 0x0e, 0x61,
	0x0e, 0x92, 0x4a, 0xc5, 0xfc, 0x94, 0x0f, 0x35, 0xda, 0x28, 0x59, 0x3e,
	0xd7, 0x9e, 0xc7, 0x12, 0x37, 0xc1, 0x2a, 0x24, 0xba, 0xd3, 0xcf, 0x85,
	0xcd, 0x4d, 0x8c, 0x01, 0x73, 0x53, 0x8d, 0xf8, 0xf2, 0xf9, 0xdc, 0xfe,
	0x3d, 0x38, 0xb1, 0x32, 0x25, 0xae, 0x7f, 0x5f, 0x3e, 0x19, 0xbb, 0xd4,
	0x92, 0x92, 0x6a, 0x03, 0x08, 0x89, 0x71, 0xdc, 0x92, 0x84, 0x9c, 0xe7,
	0x1a, 0x97, 0x6c, 0x24, 0x2a, 0xa2, 0xa1, 0xa3, 0x5d, 0x4d, 0x8a, 0xe2,
	0x89, 0xc4, 0x0f, 0xe9, 0xaa, 0x33, 0x7b, 0x27, 0x8d, 0x00, 0x0a, 0x0b,
	0x41, 0xcb, 0x36, 0x62, 0x3d, 0x27, 0xc2, 0x73, 0x51, 0x15, 0x83, 0xdc,
	0x4e, 0x45, 0xf1, 0x2a, 0x74, 0x0b, 0x71, 0x3b, 0xa0, 0x22, 0x60, 0x54,
	0x32, 0x24, 0xdf, 0x02, 0xbf, 0xc5, 0x61, 0xb1, 0x7c, 0xd3, 0xf5, 0x0e,
	0x65, 0xee, 0x54, 0x1c, 0x30, 0x07, 0xaa, 0x18, 0xf5, 0x99, 0x25, 0x0e,
	0x9a, 0xaa, 0x3e, 0x37, 0x00, 0x80, 0xca, 0x19, 0xef, 0x24, 0xbf, 0x5d,
	0xc2, 0x98, 0xc7, 0x6f, 0xd2, 0xd7, 0x87, 0xd8, 0xa3, 0x91, 0xac, 0x5b,
	0xd1, 0xa3, 0xba, 0xd1, 0xb8, 0x58, 0x93, 0xc4, 0xe6, 0x62, 0xca, 0xce,
	0x42, 0x96, 0xa5, 0xb0, 0xf9, 0x6b, 0xf4, 0x31, 0x2c, 0x30, 0x94, 0xbd,
	0x5a, 0x10, 0xc2, 0xb9, 0x8f, 0xc8, 0x21, 0xa7, 0x4a, 0x22, 0x89, 0xfe,
	0x2f, 0x38, 0x95, 0xc7, 0x71, 0x6a, 0xeb, 0xf7, 0xfd, 0x1c, 0x4a, 0x8f,
	0x67, 0x30, 0x55, 0x76, 0x00, 0x01, 0x00, 0x01, 0x9c, 0xf6, 0xc1, 0x14,
	0x5c, 0x1b, 0x4e, 0x70,
};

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

/* Run @run on all of RAM in LMB, with nothing reserved, at 4 MiB into it. */
static int with_lmb(struct unit_test_state *uts,
		    int (*run)(struct unit_test_state *uts, ulong addr))
{
	struct lmb store;
	int ret;

	ut_assertok(lmb_push(&store));
	ret = lmb_add(gd->ram_base, gd->ram_size);
	if (!ret)
		ret = run(uts, gd->ram_base + SZ_4M);
	lmb_pop(&store);

	return ret;
}

static int lib_test_sink_mem(struct unit_test_state *uts)
{
	return with_lmb(uts, sink_mem_run);
}
LIB_TEST(lib_test_sink_mem, UTF_CONSOLE);

/* Check that @out holds the data of the vectors @times over. */
static int check_vec(struct unit_test_state *uts, const u8 *out, int times)
{
	u8 head[VEC_FILLED];

	fill(head, sizeof(head), 4);
	while (times--) {
		ut_asserteq_mem(head, out, VEC_FILLED);
		ut_assert(!memchr_inv(out + VEC_FILLED, 0, VEC_LEN - VEC_FILLED));
		out += VEC_LEN;
	}

	return 0;
}

/*
 * Decode @vec of @len bytes into memory at @addr: whole, in pieces of 1 and
 * 7 bytes, twice in a row as two members or frames, into too little room,
 * cut short, with a byte near its end or its last byte changed, and up to
 * reserved memory.
 */
static int sink_decode_run(struct unit_test_state *uts, ulong addr,
			   enum sink_format format, const u8 *vec, size_t len)
{
	static const size_t pieces[] = { 1, 7, 0 };
	u8 bad[512], *out;
	struct stream_sink *s;
	phys_addr_t noov;
	u64 outlen;
	int i;

	ut_assert(len <= sizeof(bad));
	out = map_sysmem(addr, 2 * VEC_LEN);

	for (i = 0; i < ARRAY_SIZE(pieces); i++) {
		memset(out, 0xff, 2 * VEC_LEN);
		s = sink_to_mem(addr, 2 * VEC_LEN);
		ut_assertnonnull(s);
		ut_assertok(sink_set_format(s, format));
		ut_assertok(feed(s, vec, len, pieces[i] ?: len));
		ut_assertok(feed(s, vec, len, pieces[i] ?: len));
		ut_assertok(sink_finish(s, &outlen));
		ut_asserteq(2 * VEC_LEN, outlen);
		ut_assertok(check_vec(uts, out, 2));
	}

	/* the output must fit */
	s = sink_to_mem(addr, VEC_LEN - 1);
	ut_assertnonnull(s);
	ut_assertok(sink_set_format(s, format));
	ut_asserteq(-ENOSPC, feed(s, vec, len, len));
	ut_asserteq(-ENOSPC, sink_finish(s, NULL));

	/* a stream cut short */
	s = sink_to_mem(addr, VEC_LEN);
	ut_assertnonnull(s);
	ut_assertok(sink_set_format(s, format));
	ut_assertok(feed(s, vec, len - 4, len - 4));
	ut_asserteq(-EINVAL, sink_finish(s, NULL));

	/*
	 * a changed byte near the end, and the last byte: the gzip length or
	 * the zstd checksum
	 */
	for (i = 1; i <= 5; i += 4) {
		memcpy(bad, vec, len);
		bad[len - i] ^= 1;
		s = sink_to_mem(addr, VEC_LEN);
		ut_assertnonnull(s);
		ut_assertok(sink_set_format(s, format));
		feed(s, bad, len, len);
		ut_asserteq(-EINVAL, sink_finish(s, NULL));
	}

	/* the format cannot change once the data flows */
	s = sink_to_mem(addr, VEC_LEN);
	ut_assertnonnull(s);
	ut_assertok(feed(s, vec, 1, 1));
	ut_asserteq(-EBUSY, sink_set_format(s, format));
	sink_abort(s);

	/* output that ends right where LMB_NOOVERWRITE memory begins */
	noov = addr + SZ_64K + VEC_LEN;
	ut_assertok(lmb_alloc_mem(LMB_MEM_ALLOC_ADDR, 0, &noov, SZ_4K,
				  LMB_NOOVERWRITE));
	s = sink_to_mem(addr + SZ_64K, SZ_1M);
	ut_assertnonnull(s);
	ut_assertok(sink_set_format(s, format));
	ut_assertok(feed(s, vec, len, len));
	ut_assertok(sink_finish(s, &outlen));
	ut_asserteq(VEC_LEN, outlen);

	/* ... and with one byte less room */
	s = sink_to_mem(addr + SZ_64K + 1, SZ_1M);
	ut_assertnonnull(s);
	ut_assertok(sink_set_format(s, format));
	ut_asserteq(-EFAULT, feed(s, vec, len, len));
	ut_asserteq(-EFAULT, sink_finish(s, NULL));
	ut_assertok(lmb_free(noov, SZ_4K, LMB_NOOVERWRITE));

	unmap_sysmem(out);

	return 0;
}

static int sink_gzip_run(struct unit_test_state *uts, ulong addr)
{
	struct blk_desc *desc;
	struct stream_sink *s;
	u8 back[ALIGN(VEC_LEN, 512)];
	u64 outlen;

	ut_asserteq(SINK_GZIP, sink_format_parse("gz"));
	ut_asserteq(SINK_RAW, sink_format_parse("none"));
	ut_asserteq(-EINVAL, sink_format_parse("gzip"));
	ut_assertok(sink_decode_run(uts, addr, SINK_GZIP, vec_gz,
				    sizeof(vec_gz)));

	/* through a 1 KiB write buffer onto "log" */
	ut_assertok(setup_partitions(uts, &desc));
	s = sink_to_blk(desc, 56, 16, 1024);
	ut_assertnonnull(s);
	ut_assertok(sink_set_format(s, SINK_GZIP));
	ut_assertok(feed(s, vec_gz, sizeof(vec_gz), 7));
	ut_assertok(sink_finish(s, &outlen));
	ut_asserteq(VEC_LEN, outlen);
	ut_asserteq(DIV_ROUND_UP(VEC_LEN, 512),
		    blk_dread(desc, 56, DIV_ROUND_UP(VEC_LEN, 512), back));
	ut_assertok(check_vec(uts, back, 1));

	return 0;
}

static int lib_test_sink_gzip(struct unit_test_state *uts)
{
	if (!CONFIG_IS_ENABLED(STREAM_SINK_GZIP))
		return -EAGAIN;

	return with_lmb(uts, sink_gzip_run);
}
LIB_TEST(lib_test_sink_gzip, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);

static int sink_zstd_run(struct unit_test_state *uts, ulong addr)
{
	struct blk_desc *desc;
	struct stream_sink *s;
	u8 back[ALIGN(VEC_LEN, 512)];
	u64 outlen;

	ut_asserteq(SINK_ZSTD, sink_format_parse("zstd"));
	ut_assertok(sink_decode_run(uts, addr, SINK_ZSTD, vec_zst,
				    sizeof(vec_zst)));

	/* a whole frame shorter than the largest frame header, in one piece */
	s = sink_to_mem(addr, VEC_LEN);
	ut_assertnonnull(s);
	ut_assertok(sink_set_format(s, SINK_ZSTD));
	ut_assertok(feed(s, empty_zst, sizeof(empty_zst), sizeof(empty_zst)));
	ut_assertok(sink_finish(s, &outlen));
	ut_asserteq(0, outlen);

	/* not zstd at all */
	s = sink_to_mem(addr, VEC_LEN);
	ut_assertnonnull(s);
	ut_assertok(sink_set_format(s, SINK_ZSTD));
	ut_asserteq(-EINVAL, feed(s, vec_gz, sizeof(vec_gz), sizeof(vec_gz)));
	ut_asserteq(-EINVAL, sink_finish(s, NULL));

	/* through a 1 KiB write buffer onto "log", the header byte by byte */
	ut_assertok(setup_partitions(uts, &desc));
	s = sink_to_blk(desc, 56, 16, 1024);
	ut_assertnonnull(s);
	ut_assertok(sink_set_format(s, SINK_ZSTD));
	ut_assertok(feed(s, vec_zst, sizeof(vec_zst), 1));
	ut_assertok(sink_finish(s, &outlen));
	ut_asserteq(VEC_LEN, outlen);
	ut_asserteq(DIV_ROUND_UP(VEC_LEN, 512),
		    blk_dread(desc, 56, DIV_ROUND_UP(VEC_LEN, 512), back));
	ut_assertok(check_vec(uts, back, 1));

	return 0;
}

static int lib_test_sink_zstd(struct unit_test_state *uts)
{
	if (!CONFIG_IS_ENABLED(STREAM_SINK_ZSTD))
		return -EAGAIN;

	return with_lmb(uts, sink_zstd_run);
}
LIB_TEST(lib_test_sink_zstd, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);
