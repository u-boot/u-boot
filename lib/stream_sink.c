// SPDX-License-Identifier: GPL-2.0+
/*
 * Write a stream to a block device
 *
 * The input arrives in pieces of any size, and memory use does not depend
 * on the size of the data.
 */

#include <blk.h>
#include <limits.h>
#include <log.h>
#include <malloc.h>
#include <memalign.h>
#include <mmc.h>
#include <part.h>
#include <stream_sink.h>
#include <u-boot/schedule.h>
#include <vsprintf.h>
#include <linux/ctype.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/math64.h>
#include <linux/string.h>

struct stream_sink {
	u64 outlen;
	/* first error of sink_write(), returned by every later call */
	int err;

	struct blk_desc *dev;
	lbaint_t blk;
	/* first block past the target area */
	lbaint_t end;
	u8 *wbuf;
	size_t wbuf_size;
	size_t fill;
};

static int sink_blk_flush(struct stream_sink *s)
{
	lbaint_t blocks = DIV_ROUND_UP(s->fill, s->dev->blksz);

	if (!blocks)
		return 0;
	if (s->fill % s->dev->blksz)
		memset(s->wbuf + s->fill, 0,
		       blocks * s->dev->blksz - s->fill);
	if (blocks > s->end - s->blk) {
		log_err("sink: output does not fit in the target area\n");
		return -ENOSPC;
	}
	if (blk_dwrite(s->dev, s->blk, blocks, s->wbuf) != blocks) {
		log_err("sink: write error at block " LBAFU "\n", s->blk);
		return -EIO;
	}
	s->blk += blocks;
	s->fill = 0;
	schedule();

	return 0;
}

static int sink_blk_write(struct stream_sink *s, const u8 *buf, size_t len)
{
	size_t n;
	int ret;

	while (len) {
		if (s->fill == s->wbuf_size) {
			ret = sink_blk_flush(s);
			if (ret)
				return ret;
		}
		n = min(len, s->wbuf_size - s->fill);
		memcpy(s->wbuf + s->fill, buf, n);
		s->fill += n;
		s->outlen += n;
		buf += n;
		len -= n;
	}

	return 0;
}

static void sink_free(struct stream_sink *s)
{
	free(s->wbuf);
	free(s);
}

/* The stream may have replaced the partition table: read it again. */
static void sink_close(struct stream_sink *s)
{
	part_init(s->dev);
	sink_free(s);
}

/*
 * The device and partition lookups read "0x" without digits as 0 and keep
 * the low 32 bits of a number, as a signed int. Return the end of a number
 * that they read as written, and the number in @num, or NULL.
 */
static const char *sink_num(const char *str, int *num)
{
	const char *digits = str;
	char *end;
	ulong val;

	if (digits[0] == '0' && tolower(digits[1]) == 'x')
		digits += 2;
	val = hextoul(str, &end);
	if (end == digits || end - digits > 8 || val > INT_MAX)
		return NULL;
	*num = val;

	return end;
}

int sink_blk_area(const char *ifname, const char *dev_part, u64 offs,
		  struct blk_desc **dev, lbaint_t *start, lbaint_t *count)
{
	struct disk_partition info;
	int devnum, hwpart = 0, part;
	const char *p;
	u64 skip;
	u32 rem;

	/* the block layer takes "ubi" for the raw MTD device under the volumes */
	if (!strcmp(ifname, "ubi")) {
		log_err("sink: %s is not a block device\n", ifname);
		return -ENODEV;
	}
	/* a write must not land where U-Boot picks the device or partition */
	p = sink_num(dev_part, &devnum);
	if (p && *p == '.')
		p = sink_num(p + 1, &hwpart);
	if (!p || (*p && *p != ':' && *p != '#')) {
		log_err("sink: bad device number in %s '%s'\n", ifname,
			dev_part);
		return -EINVAL;
	}
	if (*p == ':') {
		p = sink_num(p + 1, &part);
		if (!p || *p) {
			log_err("sink: no partition number in %s %s\n", ifname,
				dev_part);
			return -EINVAL;
		}
	} else if (*p == '#' && !p[1]) {
		/* an empty name matches the first partition that has none */
		log_err("sink: no partition name in %s %s\n", ifname,
			dev_part);
		return -EINVAL;
	}
	/* mmc_switch_part() takes a hardware partition above 7 modulo 8 */
	if (hwpart > PART_ACCESS_MASK && !strcmp(ifname, "mmc")) {
		log_err("sink: no hardware partition %x on %s %x\n", hwpart,
			ifname, devnum);
		return -ENODEV;
	}
	if (strpbrk(dev_part, ":#")) {
		if (part_get_info_by_dev_and_name_or_num(ifname, dev_part, dev,
							 &info, 1) < 0)
			return -ENODEV;
		/* hostfs and 9p have partitions but no block device */
		if (!*dev) {
			log_err("sink: %s is not a block device\n", ifname);
			return -ENODEV;
		}
	} else {
		if (blk_get_device_by_str(ifname, dev_part, dev) < 0) {
			log_err("sink: no device %s %s\n", ifname, dev_part);
			return -ENODEV;
		}
		info.start = 0;
		info.size = (*dev)->lba;
	}
	/* a device without hardware partitions takes any number for one */
	if ((*dev)->hwpart != hwpart) {
		log_err("sink: no hardware partition %x on %s %x\n", hwpart,
			ifname, devnum);
		return -ENODEV;
	}

	/* a broken partition table must not wrap the block math below */
	if (info.start >= (*dev)->lba || info.size > (*dev)->lba - info.start) {
		log_err("sink: %s %s lies outside the device\n", ifname,
			dev_part);
		return -EINVAL;
	}
	skip = div_u64_rem(offs, (*dev)->blksz, &rem);
	if (rem) {
		log_err("sink: offset %#llx is not a multiple of the block size %#lx\n",
			offs, (*dev)->blksz);
		return -EINVAL;
	}
	if (skip >= info.size) {
		log_err("sink: offset %#llx is past the end of %s %s\n",
			offs, ifname, dev_part);
		return -EINVAL;
	}
	*start = info.start + skip;
	*count = info.size - skip;

	return 0;
}

struct stream_sink *sink_to_blk(struct blk_desc *dev, lbaint_t start,
				lbaint_t count, size_t wbuf)
{
	struct stream_sink *s;

	if (!wbuf || wbuf % dev->blksz) {
		log_err("sink: write buffer %#zx must be a nonzero multiple of the block size %#lx\n",
			wbuf, dev->blksz);
		return NULL;
	}
	if (!count || start + count < start || start + count > dev->lba) {
		log_err("sink: blocks " LBAFU "+" LBAFU " are outside the device\n",
			start, count);
		return NULL;
	}

	s = calloc(1, sizeof(*s));
	if (!s) {
		log_err("sink: out of memory\n");
		return NULL;
	}
	s->wbuf = malloc_cache_aligned(wbuf);
	if (!s->wbuf) {
		log_err("sink: no memory for a write buffer of %#zx bytes\n",
			wbuf);
		sink_free(s);
		return NULL;
	}
	s->dev = dev;
	s->blk = start;
	s->end = start + count;
	s->wbuf_size = wbuf;

	return s;
}

int sink_write(struct stream_sink *s, const void *buf, size_t len)
{
	if (!s->err)
		s->err = sink_blk_write(s, buf, len);

	return s->err;
}

int sink_finish(struct stream_sink *s, u64 *outlen)
{
	int ret = s->err;

	if (!ret)
		ret = sink_blk_flush(s);
	if (outlen)
		*outlen = s->outlen;
	sink_close(s);

	return ret;
}

void sink_abort(struct stream_sink *s)
{
	sink_close(s);
}
