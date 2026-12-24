/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Write a stream to a block device or to memory
 */

#ifndef __STREAM_SINK_H
#define __STREAM_SINK_H

#include <blk.h>
#include <linux/types.h>

struct stream_sink;

/**
 * enum sink_format - format of the input of a sink
 * @SINK_RAW:	the output is the input as is
 * @SINK_GZIP:	gzip, one or more members
 * @SINK_ZSTD:	zstd, one or more frames; the decoder window is sized for the
 *		first frame, from malloc() or else from LMB
 */
enum sink_format {
	SINK_RAW,
	SINK_GZIP,
	SINK_ZSTD,
};

/**
 * sink_format_parse() - get an input format from its name
 *
 * @name:	"none", "gz" or "zstd"
 * Return:	the format, or -EINVAL for an unknown name or one that this
 *		build cannot decode
 */
int sink_format_parse(const char *name);

/**
 * sink_to_blk() - start writing a stream to a block device
 *
 * @dev:	the device
 * @start:	first block to write
 * @count:	blocks available from @start; more output fails the stream
 * @wbuf:	size of the write buffer, a multiple of the block size
 * Return:	the sink, or NULL with the reason printed
 */
struct stream_sink *sink_to_blk(struct blk_desc *dev, lbaint_t start,
				lbaint_t count, size_t wbuf);

/**
 * sink_to_mem() - start writing a stream to memory
 *
 * The output goes where LMB lets a download go: it may take memory that a
 * previous download left reserved, but output that reaches any other
 * reservation, such as U-Boot itself, or the end of RAM fails the stream.
 * LMB keeps the output reserved, in steps of up to 1 MiB. Needs LMB.
 *
 * @addr:	where the output goes
 * @size:	room at @addr; more output fails the stream
 * Return:	the sink, or NULL with the reason printed
 */
struct stream_sink *sink_to_mem(ulong addr, ulong size);

/**
 * sink_set_format() - decode the input before writing it
 *
 * A new sink writes its input as is. Call this before the first
 * sink_write() to decompress it instead; sink_finish() then also fails
 * when the compressed stream stops short of its end.
 *
 * @s:		the sink
 * @format:	format of the input
 * Return:	0, or a negative error with the reason printed
 */
int sink_set_format(struct stream_sink *s, enum sink_format format);

/**
 * sink_blk_area() - find the blocks that a command line names
 *
 * Without ":<part>" or "#<name>" the area is the whole device (or hardware
 * partition), which a raw write wants even where the device has a partition
 * table; ":0" names it too. An empty <part> and "auto" are refused: they
 * leave the choice of partition to U-Boot. An empty <dev> or <name>, "0x"
 * without digits, and a number of more than 8 digits or above 0x7fffffff are
 * refused for the same reason, and so is a <hwpart> that the device does not
 * have: one above 7 on MMC, one other than 0 elsewhere.
 *
 * @ifname:	interface, e.g. "mmc"
 * @dev_part:	"<dev>[.<hwpart>][:<part>|#<name>]"
 * @offs:	byte offset into the area, a multiple of the block size
 * @dev:	returns the device
 * @start:	returns the first block to write
 * @count:	returns the blocks from @start to the end of the area
 * Return:	0, or a negative error with the reason printed
 */
int sink_blk_area(const char *ifname, const char *dev_part, u64 offs,
		  struct blk_desc **dev, lbaint_t *start, lbaint_t *count);

/**
 * sink_write() - feed the next piece of the stream
 *
 * After an error every later call returns that error.
 *
 * @s:		the sink
 * @buf:	input data
 * @len:	length of @buf
 * Return:	0, or a negative error with the reason printed
 */
int sink_write(struct stream_sink *s, const void *buf, size_t len);

/**
 * sink_finish() - complete the stream and release the sink
 *
 * This writes out what is still buffered, the last partial block padded with
 * zeroes, and frees @s. After a failed sink_write() it only frees @s and
 * returns that error.
 * Either way, for a block device it reads the partition table again: the
 * stream may have replaced it.
 *
 * @s:		the sink
 * @outlen:	if not NULL, receives the number of output bytes, before any
 *		padding, also when the stream failed
 * Return:	0, or a negative error with the reason printed
 */
int sink_finish(struct stream_sink *s, u64 *outlen);

/**
 * sink_abort() - release the sink of a stream that did not complete
 *
 * Output already written stays where it is; this drops the buffered tail
 * and, for a block device, reads the partition table again.
 *
 * @s:		the sink
 */
void sink_abort(struct stream_sink *s);

#endif /* __STREAM_SINK_H */
