// SPDX-License-Identifier: GPL-2.0+
/*
 * Write a stream to a block device or to memory
 *
 * The input arrives in pieces of any size, and memory use does not depend
 * on the size of the data.
 */

#include <blk.h>
#include <limits.h>
#include <lmb.h>
#include <log.h>
#include <malloc.h>
#include <mapmem.h>
#include <memalign.h>
#include <mmc.h>
#include <part.h>
#include <stream_sink.h>
#include <u-boot/schedule.h>
#include <u-boot/zlib.h>
#include <vsprintf.h>
#include <linux/ctype.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/math64.h>
#include <linux/sizes.h>
#include <linux/string.h>

/* largest piece of memory output reserved and mapped at a time */
#define MEM_STEP	SZ_1M

struct stream_sink {
	u64 outlen;
	/* first error of sink_write(), returned by every later call */
	int err;

	/* block device output; NULL for memory output */
	struct blk_desc *dev;
	lbaint_t blk;
	/* first block past the target area */
	lbaint_t end;
	u8 *wbuf;
	size_t wbuf_size;
	size_t fill;

	/* memory output */
	ulong addr;
	ulong size;
	/* output from @addr up to this offset is reserved in LMB */
	u64 reserved;
	/* output that has no room lands here and fails the stream */
	u8 spill[64];
	/* while the spill buffer is handed out: the error that output gets */
	int spill_err;

	enum sink_format format;
	/* sink_write() has been called */
	bool fed;

	/* gzip */
	z_stream zs;
	bool zs_ready;
	bool member_done;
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

/*
 * Find up to @want bytes at the output that LMB lets a download take,
 * fewer where another reservation or the end of RAM begins.
 */
static int sink_mem_reserve(struct stream_sink *s, size_t want, void **p,
			    size_t *avail)
{
	ulong at = s->addr + s->outlen;

	if (s->outlen < s->reserved) {
		/* room that an earlier step reserved */
		want = min_t(u64, want, s->reserved - s->outlen);
	} else {
		if (!CONFIG_IS_ENABLED(LMB))
			return -ENOSYS;
		while (lmb_read_check(at, want)) {
			if (want == 1)
				return -EFAULT;
			want /= 2;
		}
		s->reserved = s->outlen + want;
	}
	*p = map_sysmem(at, want);
	*avail = want;

	return 0;
}

/* Hand out the spill buffer; any output put there fails with @err. */
static int sink_spill(struct stream_sink *s, int err, size_t want, void **p,
		      size_t *avail)
{
	s->spill_err = err;
	*p = s->spill;
	*avail = min(want, sizeof(s->spill));

	return 0;
}

/*
 * Find room for at most @want bytes of the next output; sink_commit() takes
 * what was put there. Where there is no room the room is a spill buffer, so
 * a decoder can tell whether it has more output.
 */
static int sink_reserve(struct stream_sink *s, size_t want, void **p,
			size_t *avail)
{
	int ret;

	if (s->dev) {
		if (s->fill == s->wbuf_size) {
			ret = sink_blk_flush(s);
			if (ret)
				return ret;
		}
		*p = s->wbuf + s->fill;
		*avail = min(want, s->wbuf_size - s->fill);
		return 0;
	}

	if (s->outlen >= s->size)
		return sink_spill(s, -ENOSPC, want, p, avail);
	if (sink_mem_reserve(s, min_t(u64, want,
				      min_t(u64, s->size - s->outlen, MEM_STEP)),
			     p, avail))
		return sink_spill(s, -EFAULT, want, p, avail);

	return 0;
}

static int sink_commit(struct stream_sink *s, void *p, size_t n)
{
	int err = s->spill_err;

	if (err) {
		s->spill_err = 0;
		if (!n)
			return 0;
		if (err == -ENOSPC)
			log_err("sink: output exceeds %#lx bytes\n", s->size);
		else
			log_err("sink: no free memory for output at %#llx\n",
				s->addr + s->outlen);
		return err;
	}

	if (s->dev)
		s->fill += n;
	else
		unmap_sysmem(p);
	s->outlen += n;

	return 0;
}

static int sink_raw_write(struct stream_sink *s, const u8 *buf, size_t len)
{
	size_t avail, n;
	void *p;
	int ret;

	while (len) {
		ret = sink_reserve(s, len, &p, &avail);
		if (ret)
			return ret;
		n = min(len, avail);
		memcpy(p, buf, n);
		ret = sink_commit(s, p, n);
		if (ret)
			return ret;
		buf += n;
		len -= n;
	}

	return 0;
}

static int sink_gzip_start(struct stream_sink *s)
{
	int r;

	s->zs.zalloc = gzalloc;
	s->zs.zfree = gzfree;
	/* 16 + window bits: zlib parses the gzip header and checks the trailer */
	r = inflateInit2(&s->zs, 16 + MAX_WBITS);
	if (r != Z_OK) {
		log_err("sink: inflateInit2() returned %d\n", r);
		return -EINVAL;
	}
	s->zs_ready = true;

	return 0;
}

static int sink_gzip_write(struct stream_sink *s, const u8 *buf, size_t len)
{
	size_t avail, made;
	void *p;
	int r, ret;

	s->zs.next_in = (u8 *)buf;
	s->zs.avail_in = len;
	do {
		/* more input after the end of a member starts the next one */
		if (s->member_done) {
			inflateReset(&s->zs);
			s->member_done = false;
		}
		ret = sink_reserve(s, UINT_MAX, &p, &avail);
		if (ret)
			return ret;
		s->zs.next_out = p;
		s->zs.avail_out = avail;
		r = inflate(&s->zs, Z_NO_FLUSH);
		made = avail - s->zs.avail_out;
		ret = sink_commit(s, p, made);
		if (ret)
			return ret;
		if (r == Z_STREAM_END) {
			s->member_done = true;
		} else if (r != Z_OK && r != Z_BUF_ERROR) {
			log_err("sink: gzip: %s\n",
				s->zs.msg ? s->zs.msg : "inflate() failed");
			return -EINVAL;
		}
		schedule();
		/* a full output buffer may hide more output */
	} while (s->zs.avail_in || (!s->zs.avail_out && !s->member_done));

	return 0;
}

static void sink_free(struct stream_sink *s)
{
	if (CONFIG_IS_ENABLED(STREAM_SINK_GZIP) && s->zs_ready)
		inflateEnd(&s->zs);
	free(s->wbuf);
	free(s);
}

/* The stream may have replaced the partition table: read it again. */
static void sink_close(struct stream_sink *s)
{
	if (s->dev)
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

struct stream_sink *sink_to_mem(ulong addr, ulong size)
{
	struct stream_sink *s;

	if (!CONFIG_IS_ENABLED(LMB)) {
		log_err("sink: memory output needs LMB\n");
		return NULL;
	}
	if (addr + size < addr) {
		log_err("sink: %#lx bytes at %#lx wrap around\n", size, addr);
		return NULL;
	}

	s = calloc(1, sizeof(*s));
	if (!s) {
		log_err("sink: out of memory\n");
		return NULL;
	}
	s->addr = addr;
	s->size = size;

	return s;
}

int sink_format_parse(const char *name)
{
	if (!strcmp(name, "none"))
		return SINK_RAW;
	if (CONFIG_IS_ENABLED(STREAM_SINK_GZIP) && !strcmp(name, "gz"))
		return SINK_GZIP;

	return -EINVAL;
}

int sink_set_format(struct stream_sink *s, enum sink_format format)
{
	if (s->fed || s->format != SINK_RAW) {
		log_err("sink: the format can only be set before the first write\n");
		return -EBUSY;
	}

	switch (format) {
	case SINK_RAW:
		return 0;
	case SINK_GZIP:
		if (!CONFIG_IS_ENABLED(STREAM_SINK_GZIP))
			break;
		s->format = format;
		return sink_gzip_start(s);
	}
	log_err("sink: format %d is not supported\n", format);

	return -EINVAL;
}

static int sink_decode(struct stream_sink *s, const u8 *buf, size_t len)
{
	switch (s->format) {
	case SINK_RAW:
		return sink_raw_write(s, buf, len);
	case SINK_GZIP:
		if (CONFIG_IS_ENABLED(STREAM_SINK_GZIP))
			return sink_gzip_write(s, buf, len);
		break;
	}

	return -EINVAL;
}

int sink_write(struct stream_sink *s, const void *buf, size_t len)
{
	const u8 *p = buf;
	size_t n;

	s->fed = true;
	/* zlib counts its input in 32 bits */
	while (!s->err && len) {
		n = min_t(size_t, len, SZ_1G);
		s->err = sink_decode(s, p, n);
		p += n;
		len -= n;
	}

	return s->err;
}

/* A compressed stream must not stop inside a member or frame. */
static int sink_check_end(struct stream_sink *s)
{
	if (s->format == SINK_GZIP && !s->member_done) {
		log_err("sink: gzip stream is truncated\n");
		return -EINVAL;
	}

	return 0;
}

int sink_finish(struct stream_sink *s, u64 *outlen)
{
	int ret = s->err;

	if (!ret)
		ret = sink_check_end(s);
	if (!ret && s->dev)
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
