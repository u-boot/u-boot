// SPDX-License-Identifier: GPL-2.0+
// SPDX-FileCopyrightText: 2026 Flipper FZCO
/*
 * Tests for the GPT layout helpers in disk/part_efi.c
 */

#include <blk.h>
#include <blkmap.h>
#include <dm.h>
#include <malloc.h>
#include <memalign.h>
#include <part.h>
#include <part_efi.h>
#include <asm/byteorder.h>
#include <u-boot/crc.h>
#include <test/lib.h>
#include <test/test.h>
#include <test/ut.h>

/*
 * Check that the GPT layout adapts to the block size of the device. Neither
 * gpt_fill_header() nor gpt_fill_pte() does any block I/O, so a synthetic
 * descriptor is enough here, and no block device is needed. The only outside
 * dependency is partition_entries_offset(), which reads the device tree
 * '/config' node, and that is available without scanning for devices.
 */
static int lib_test_gpt_blksz(struct unit_test_state *uts)
{
	static const struct {
		unsigned long blksz;
		lbaint_t lba;
	} cases[] = {
		{   512, 0x2000 },	/* 4MB, the traditional 34-block layout */
		{  1024, 0x1000 },
		{  2048,  0x800 },
		{  4096,  0x400 },	/* 4K native media, e.g. UFS */
		{  8192,  0x200 },
		{ 16384,  0x100 },	/* the array fits in a single block... */
		{ 32768,   0x40 },	/* ...on a device smaller than 34 blocks */
	};

	char str_disk_guid[UUID_STR_LEN + 1] =
		"8d60b397-1bb6-4d33-80ee-b1587d24c2f8";
	struct disk_partition part;
	struct blk_desc desc;
	gpt_header gpt_h;
	gpt_entry *gpt_e;
	int i;

	gpt_e = calloc(GPT_ENTRY_NUMBERS, sizeof(gpt_entry));
	ut_assertnonnull(gpt_e);

	for (i = 0; i < ARRAY_SIZE(cases); i++) {
		u64 entry_lba, first_lba, last_lba;
		u32 pte_blks;

		memset(&desc, '\0', sizeof(desc));
		memset(&gpt_h, '\0', sizeof(gpt_h));
		desc.blksz = cases[i].blksz;
		desc.log2blksz = LOG2(desc.blksz);
		desc.lba = cases[i].lba;

		ut_assertok(gpt_fill_header(&desc, &gpt_h, str_disk_guid, 1));

		/*
		 * Size the array with BLOCK_CNT() rather than the
		 * DIV_ROUND_UP() that gpt_pte_blocks() uses, so that this
		 * checks the layout instead of restating the implementation.
		 */
		pte_blks = BLOCK_CNT(le32_to_cpu(gpt_h.num_partition_entries) *
				     le32_to_cpu(gpt_h.sizeof_partition_entry),
				     (&desc));
		entry_lba = le64_to_cpu(gpt_h.partition_entry_lba);
		first_lba = le64_to_cpu(gpt_h.first_usable_lba);
		last_lba = le64_to_cpu(gpt_h.last_usable_lba);

		ut_asserteq_64(1, le64_to_cpu(gpt_h.my_lba));
		ut_asserteq_64(desc.lba - 1, le64_to_cpu(gpt_h.alternate_lba));

		/* the primary array ends where the usable area begins */
		ut_assert(entry_lba >= 2);
		ut_asserteq_64(entry_lba + pte_blks, first_lba);
		ut_assert(first_lba < last_lba);

		/*
		 * write_gpt_table() puts the backup array at
		 * last_usable_lba + 1, so it has to end exactly where the
		 * backup header begins
		 */
		ut_asserteq_64(le64_to_cpu(gpt_h.alternate_lba),
			       last_lba + 1 + pte_blks);

		/* a partition with no start and no size fills the disk */
		memset(&part, '\0', sizeof(part));
		disk_partition_set_uuid(&part, str_disk_guid);
		ut_assertok(gpt_fill_pte(&desc, &gpt_h, gpt_e, &part, 1));
		ut_asserteq_64(first_lba, le64_to_cpu(gpt_e[0].starting_lba));
		ut_asserteq_64(last_lba, le64_to_cpu(gpt_e[0].ending_lba));

		/* a partition overlapping the entry array is rejected */
		part.start = entry_lba;
		part.size = 1;
		ut_asserteq(-ENOSPC,
			    gpt_fill_pte(&desc, &gpt_h, gpt_e, &part, 1));

		/* so is one running past the end of the usable area */
		part.start = first_lba;
		part.size = last_lba - first_lba + 2;
		ut_asserteq(-E2BIG,
			    gpt_fill_pte(&desc, &gpt_h, gpt_e, &part, 1));
	}

	free(gpt_e);

	return 0;
}
LIB_TEST(lib_test_gpt_blksz, 0);

#if CONFIG_IS_ENABLED(BLKMAP)

#define GPT_TEST_LABEL	"gpttest"

/**
 * gpt_blkmap_check() - write a GPT to a blkmap device and read it back
 *
 * @uts:	test state
 * @dev:	blkmap device with nothing mapped yet
 * @blksz:	block size the device has to report
 * @lba:	size of the device in blocks
 * @buf:	memory to back the device with, @lba blocks of @blksz
 * @gpt_head:	buffer for one GPT header, padded to @blksz
 * Return: 0 if OK, other value on error
 */
static int gpt_blkmap_check(struct unit_test_state *uts, struct udevice *dev,
			    unsigned long blksz, lbaint_t lba, void *buf,
			    gpt_header *gpt_head)
{
	char str_disk_guid[UUID_STR_LEN + 1] =
		"8d60b397-1bb6-4d33-80ee-b1587d24c2f8";
	struct disk_partition parts[2], info;
	struct blk_desc *desc;
	struct udevice *blk;
	gpt_entry *gpt_pte;
	u64 first_lba;

	ut_assertok(blkmap_map_mem(dev, 0, lba, buf));
	ut_assertok(blk_get_from_parent(dev, &blk));
	desc = dev_get_uclass_plat(blk);

	ut_asserteq(blksz, desc->blksz);
	ut_asserteq_64(lba, desc->lba);

	/* two partitions of a fixed size, neither with a start */
	memset(parts, '\0', sizeof(parts));
	strcpy((char *)parts[0].name, "first");
	strcpy((char *)parts[1].name, "second");
	parts[0].size = 0x100;
	parts[1].size = 0x100;
	disk_partition_set_uuid(&parts[0],
				"a2a0d0eb-e5b9-3344-87c0-68b6b72699c7");
	disk_partition_set_uuid(&parts[1],
				"a2a0d0eb-e5b9-3344-87c0-68b6b72699c8");

	ut_assertok(gpt_restore(desc, str_disk_guid, parts, 2));

	/*
	 * Read the table back and compare it against the layout it was asked
	 * for. This walks gpt_verify_headers() and is_gpt_valid() on the way,
	 * so it covers the header fields those two convert.
	 */
	gpt_pte = NULL;
	ut_assertok(gpt_verify_partitions(desc, parts, 2, gpt_head, &gpt_pte));
	free(gpt_pte);

	/*
	 * And parse it the way every other user of a disk does. Clear the
	 * existing partition type to force part_init() to guess it anew,
	 * otherwise whatever stale state remains sticks across the part_init()
	 * call
	 */
	desc->part_type = PART_TYPE_UNKNOWN;
	part_init(desc);
	ut_asserteq(PART_TYPE_EFI, desc->part_type);

	/*
	 * gpt_verify_partitions() skips the start of a partition that was not
	 * given one, and reads names through a different helper than
	 * part_get_info() does, so check both here
	 */
	first_lba = le64_to_cpu(gpt_head->first_usable_lba);
	ut_assertok(part_get_info(desc, 1, &info));
	ut_asserteq_str((char *)parts[0].name, (char *)info.name);
	ut_asserteq_64(first_lba, info.start);
	ut_asserteq_64(parts[0].size, info.size);
	ut_assertok(part_get_info(desc, 2, &info));
	ut_asserteq_str((char *)parts[1].name, (char *)info.name);
	ut_asserteq_64(first_lba + parts[0].size, info.start);
	ut_asserteq_64(parts[1].size, info.size);

	/* the backup header has to be in the very last block */
	ut_asserteq(1, blk_dread(desc, lba - 1, 1, gpt_head));
	ut_asserteq_64(GPT_HEADER_SIGNATURE_UBOOT,
		       le64_to_cpu(gpt_head->signature));
	ut_asserteq_64(lba - 1, le64_to_cpu(gpt_head->my_lba));
	ut_asserteq_64(1, le64_to_cpu(gpt_head->alternate_lba));

	return 0;
}

/*
 * Write a GPT to a real block device, then read it back the way the rest of
 * U-Boot does. gpt_verify_partitions() and part_get_info() both start by
 * reading blocks, so neither is reachable from lib_test_gpt_blksz(), which has
 * only a synthetic descriptor. Backing the device with memory through blkmap
 * keeps this runnable anywhere rather than on sandbox alone.
 */
static int lib_test_gpt_blkmap(struct unit_test_state *uts)
{
	static const struct {
		unsigned long blksz;
		lbaint_t lba;
	} cases[] = {
		/*
		 * Keep the disk small: the backing memory comes out of the
		 * malloc pool, which is only a few MB on boards like malta.
		 * Add a 4096-byte case here once blkmap can be created with a
		 * block size.
		 */
		{ 512, 0x400 },
	};

	int i;

	for (i = 0; i < ARRAY_SIZE(cases); i++) {
		unsigned long blksz = cases[i].blksz;
		lbaint_t lba = cases[i].lba;
		gpt_header *gpt_head;
		struct udevice *dev;
		int ret, err;
		void *buf;

		/*
		 * blkmap devices are fixed at DEFAULT_BLKSZ, so this is the
		 * only size that can be asked for today
		 */
		ut_asserteq(DEFAULT_BLKSZ, blksz);

		/*
		 * Start from a dirty disk rather than a blank one, since
		 * gpt_restore() has to write everything that is read back
		 */
		buf = memalign(ARCH_DMA_MINALIGN, lba * blksz);
		ut_assertnonnull(buf);
		memset(buf, 0xa5, lba * blksz);

		gpt_head = malloc_cache_aligned(roundup(sizeof(gpt_header),
							blksz));
		ret = gpt_head ? blkmap_create(GPT_TEST_LABEL, &dev) : -ENOMEM;
		if (ret) {
			free(gpt_head);
			free(buf);
			ut_assertok(ret);
		}

		/*
		 * A failed check returns early, so clean up here rather than
		 * in the helper. The device lives under the real dm_root, and
		 * one left bound would fail every later run in blkmap_create()
		 * with -EBUSY, hiding whatever went wrong first.
		 */
		ret = gpt_blkmap_check(uts, dev, blksz, lba, buf, gpt_head);
		err = blkmap_destroy(dev);
		free(gpt_head);
		free(buf);
		if (ret)
			return ret;
		ut_assertok(err);
	}

	return 0;
}
LIB_TEST(lib_test_gpt_blkmap, 0);

/* the disk the image is flashed to, and the one it was generated for */
#define GPT_FIT_DISK_LBA	0x400
#define GPT_FIT_IMG_LBA		0x200
/* room for the MBR and the primary GPT */
#define GPT_FIT_IMG_BLKS	64
/* number of entries compared after a write */
#define GPT_FIT_PARTS		3

/**
 * gpt_fit_make_image() - generate a GPT image for a disk of another size
 *
 * @uts:	test state
 * @desc:	disk to generate the image on
 * @disk:	memory backing @desc
 * @parts:	partitions to put in the image
 * @count:	number of entries in @parts
 * @img:	buffer of GPT_FIT_IMG_BLKS blocks to put the image in
 *
 * Produce what a host tool would for a disk of GPT_FIT_IMG_LBA blocks: the
 * MBR and the primary GPT, with the backup header at the end of that smaller
 * disk. @desc is wiped again afterwards.
 *
 * Return: 0 if OK, other value on error
 */
static int gpt_fit_make_image(struct unit_test_state *uts,
			      struct blk_desc *desc, void *disk,
			      struct disk_partition *parts, int count,
			      void *img)
{
	char str_disk_guid[UUID_STR_LEN + 1] =
		"8d60b397-1bb6-4d33-80ee-b1587d24c2f8";
	struct blk_desc img_desc = *desc;
	gpt_header *gpt_h;
	u64 blks;

	img_desc.lba = GPT_FIT_IMG_LBA;
	ut_assertok(gpt_restore(&img_desc, str_disk_guid, parts, count));

	gpt_h = disk + desc->blksz;
	blks = le64_to_cpu(gpt_h->first_usable_lba);
	ut_assert(blks <= GPT_FIT_IMG_BLKS);
	memcpy(img, disk, blks * desc->blksz);
	memset(disk, 0xa5, desc->lba * desc->blksz);

	return 0;
}

/**
 * gpt_fit_edit_image() - change a GPT image and fix up its checksums
 *
 * @img:	image from gpt_fit_make_image()
 * @blksz:	block size of the image
 * @part:	index of the entry to change, or -1 for none
 * @end:	new ending_lba for entry @part
 * @alternate:	new alternate_lba, or 0 to keep it
 * @last_usable: new last_usable_lba, or 0 to keep it
 */
static void gpt_fit_edit_image(void *img, unsigned long blksz, int part,
			       u64 end, u64 alternate, u64 last_usable)
{
	gpt_header *gpt_h = img + blksz;
	gpt_entry *gpt_e = img + le64_to_cpu(gpt_h->partition_entry_lba) *
			   blksz;
	u32 crc;

	if (part >= 0)
		gpt_e[part].ending_lba = cpu_to_le64(end);
	if (alternate)
		gpt_h->alternate_lba = cpu_to_le64(alternate);
	if (last_usable)
		gpt_h->last_usable_lba = cpu_to_le64(last_usable);

	crc = crc32(0, (void *)gpt_e,
		    le32_to_cpu(gpt_h->num_partition_entries) *
		    le32_to_cpu(gpt_h->sizeof_partition_entry));
	gpt_h->partition_entry_array_crc32 = cpu_to_le32(crc);
	gpt_h->header_crc32 = 0;
	crc = crc32(0, (void *)gpt_h, le32_to_cpu(gpt_h->header_size));
	gpt_h->header_crc32 = cpu_to_le32(crc);
}

/**
 * gpt_fit_write() - flash a GPT image and check the table that results
 *
 * @uts:	test state
 * @desc:	disk to write to
 * @img:	image from gpt_fit_make_image()
 * @gpt_head:	buffer for one GPT header, padded to the block size
 * @grow:	index of the entry expected to grow to the end of the disk, or
 *		-1 if all entries should be written as they are in @img
 * Return: 0 if OK, other value on error
 */
static int gpt_fit_write(struct unit_test_state *uts, struct blk_desc *desc,
			 void *img, gpt_header *gpt_head, int grow)
{
	gpt_header *img_h = img + desc->blksz;
	gpt_entry *img_e = img + le64_to_cpu(img_h->partition_entry_lba) *
			   desc->blksz;
	u64 start[GPT_FIT_PARTS], end[GPT_FIT_PARTS], last_usable;
	struct disk_partition info;
	gpt_entry *gpt_pte;
	int i;

	/* the write updates the image in place, so take a copy first */
	for (i = 0; i < GPT_FIT_PARTS; i++) {
		start[i] = le64_to_cpu(img_e[i].starting_lba);
		end[i] = le64_to_cpu(img_e[i].ending_lba);
	}

	ut_assertok(write_mbr_and_gpt_partitions(desc, img));

	/*
	 * Both copies have to be valid with the backup in the last block.
	 * On success gpt_head holds the backup header, and gpt_pte the
	 * backup entries.
	 */
	gpt_pte = NULL;
	ut_assertok(gpt_verify_headers(desc, gpt_head, &gpt_pte));
	ut_asserteq_64(desc->lba - 1, le64_to_cpu(gpt_head->my_lba));

	/*
	 * 128 entries take 32 blocks of 512 bytes, so this is the layout
	 * gpt_restore() would have used for the disk
	 */
	last_usable = desc->lba - 34;
	ut_asserteq_64(last_usable, le64_to_cpu(gpt_head->last_usable_lba));

	for (i = 0; i < GPT_FIT_PARTS; i++) {
		ut_asserteq_64(start[i], le64_to_cpu(gpt_pte[i].starting_lba));
		ut_asserteq_64(i == grow ? last_usable : end[i],
			       le64_to_cpu(gpt_pte[i].ending_lba));
	}
	free(gpt_pte);

	/* and the primary copy is what part_get_info() sees */
	desc->part_type = PART_TYPE_UNKNOWN;
	part_init(desc);
	ut_asserteq(PART_TYPE_EFI, desc->part_type);
	ut_assertok(part_get_info(desc, 1, &info));
	ut_asserteq_64(start[0], info.start);
	ut_asserteq_64(end[0] - start[0] + 1, info.size);

	return 0;
}

/**
 * gpt_fit_check() - flash GPT images made for a disk of another size
 *
 * @uts:	test state
 * @dev:	blkmap device with nothing mapped yet
 * @disk:	memory to back the device with, GPT_FIT_DISK_LBA blocks
 * @img:	buffer of GPT_FIT_IMG_BLKS blocks for the image
 * @gpt_head:	buffer for one GPT header, padded to the block size
 * Return: 0 if OK, other value on error
 */
static int gpt_fit_check(struct unit_test_state *uts, struct udevice *dev,
			 void *disk, void *img, gpt_header *gpt_head)
{
	struct disk_partition parts[GPT_FIT_PARTS];
	struct blk_desc *desc;
	struct udevice *blk;
	gpt_header *img_h;
	gpt_entry *img_e;
	u64 bigger;
	int i;

	ut_assertok(blkmap_map_mem(dev, 0, GPT_FIT_DISK_LBA, disk));
	ut_assertok(blk_get_from_parent(dev, &blk));
	desc = dev_get_uclass_plat(blk);
	ut_asserteq(DEFAULT_BLKSZ, desc->blksz);

	img_h = img + desc->blksz;

	memset(parts, '\0', sizeof(parts));
	for (i = 0; i < GPT_FIT_PARTS; i++) {
		snprintf((char *)parts[i].name, sizeof(parts[i].name),
			 "part%d", i + 1);
		parts[i].size = 0x40;
	}
	disk_partition_set_uuid(&parts[0],
				"a2a0d0eb-e5b9-3344-87c0-68b6b72699c7");
	disk_partition_set_uuid(&parts[1],
				"a2a0d0eb-e5b9-3344-87c0-68b6b72699c8");
	disk_partition_set_uuid(&parts[2],
				"a2a0d0eb-e5b9-3344-87c0-68b6b72699c9");

	/* the backup GPT moves to the end, the partitions stay as they are */
	ut_assertok(gpt_fit_make_image(uts, desc, disk, parts, 2, img));
	ut_assertok(gpt_fit_write(uts, desc, img, gpt_head, -1));

	/* an empty last partition grows to fill the disk */
	ut_assertok(gpt_fit_make_image(uts, desc, disk, parts, 2, img));
	img_e = img + le64_to_cpu(img_h->partition_entry_lba) * desc->blksz;
	gpt_fit_edit_image(img, desc->blksz, 1,
			   le64_to_cpu(img_e[1].starting_lba) - 1, 0, 0);
	ut_assertok(gpt_fit_write(uts, desc, img, gpt_head, 1));

	/*
	 * An empty partition followed by another, as "gpt write" creates for
	 * a size of 0 anywhere but last, is not grown
	 */
	parts[1].size = 0;
	ut_assertok(gpt_fit_make_image(uts, desc, disk, parts, 3, img));
	img_e = img + le64_to_cpu(img_h->partition_entry_lba) * desc->blksz;
	ut_asserteq_64(le64_to_cpu(img_e[1].starting_lba) - 1,
		       le64_to_cpu(img_e[1].ending_lba));
	ut_assertok(gpt_fit_write(uts, desc, img, gpt_head, -1));
	parts[1].size = 0x40;

	/*
	 * An image made for a slightly bigger disk, with a last partition
	 * that does not fit on this one, is refused and nothing is written
	 */
	ut_assertok(gpt_fit_make_image(uts, desc, disk, parts, 2, img));
	bigger = GPT_FIT_DISK_LBA + 0x10;
	gpt_fit_edit_image(img, desc->blksz, 1, bigger - 34, bigger - 1,
			   bigger - 34);
	ut_assert(write_mbr_and_gpt_partitions(desc, img));
	for (i = 0; i < GPT_FIT_DISK_LBA * desc->blksz; i++)
		ut_asserteq(0xa5, ((u8 *)disk)[i]);

	return 0;
}

/*
 * Flash GPT images the way "fastboot flash gpt" does, with images generated
 * for a disk of a different size than the one they are written to
 */
static int lib_test_gpt_fit(struct unit_test_state *uts)
{
	gpt_header *gpt_head;
	struct udevice *dev;
	void *disk, *img;
	int ret, err;

	disk = memalign(ARCH_DMA_MINALIGN, GPT_FIT_DISK_LBA * DEFAULT_BLKSZ);
	img = malloc_cache_aligned(GPT_FIT_IMG_BLKS * DEFAULT_BLKSZ);
	gpt_head = malloc_cache_aligned(roundup(sizeof(gpt_header),
						DEFAULT_BLKSZ));
	ret = disk && img && gpt_head ? 0 : -ENOMEM;
	if (!ret) {
		memset(disk, 0xa5, GPT_FIT_DISK_LBA * DEFAULT_BLKSZ);
		ret = blkmap_create(GPT_TEST_LABEL, &dev);
	}
	if (ret) {
		free(gpt_head);
		free(img);
		free(disk);
		ut_assertok(ret);
	}

	/* clean up here for the same reason as lib_test_gpt_blkmap() */
	ret = gpt_fit_check(uts, dev, disk, img, gpt_head);
	err = blkmap_destroy(dev);
	free(gpt_head);
	free(img);
	free(disk);
	if (ret)
		return ret;
	ut_assertok(err);

	return 0;
}
LIB_TEST(lib_test_gpt_fit, 0);

#endif /* BLKMAP */
