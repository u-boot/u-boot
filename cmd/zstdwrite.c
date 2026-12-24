// SPDX-License-Identifier: GPL-2.0+
/*
 * Decompress a zstd image from memory onto a block device
 */

#include <command.h>
#include <console.h>
#include <limits.h>
#include <lmb.h>
#include <mapmem.h>
#include <stream_sink.h>
#include <vsprintf.h>
#include <asm/global_data.h>
#include <linux/ctype.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/sizes.h>

/* input fed to the decoder between two checks for Ctrl-C */
#define PIECE	SZ_64K

DECLARE_GLOBAL_DATA_PTR;

/*
 * Parse a hex number of 1 to 16 digits, with or without 0x; 0 on success.
 * simple_strtoull() alone takes "0x" for 0 and wraps a longer number.
 */
static int zstdwrite_hex(const char *str, u64 *val)
{
	const char *digits = str;
	char *end;

	if (digits[0] == '0' && tolower(digits[1]) == 'x')
		digits += 2;
	*val = simple_strtoull(str, &end, 16);
	if (end == digits || end - digits > 16 || *end)
		return -EINVAL;

	return 0;
}

static int do_zstdwrite(struct cmd_tbl *cmdtp, int flag, int argc,
			char *const argv[])
{
	u64 addr, len, wbuf = SZ_1M, offs = 0, done, n, outlen;
	struct stream_sink *s;
	lbaint_t start, count;
	struct blk_desc *dev;
	const u8 *src;
	int ret = 0;

	if (argc < 5 || zstdwrite_hex(argv[3], &addr) ||
	    zstdwrite_hex(argv[4], &len) ||
	    (argc > 5 && zstdwrite_hex(argv[5], &wbuf)) ||
	    (argc > 6 && zstdwrite_hex(argv[6], &offs)) ||
	    addr > ULONG_MAX || len > ULONG_MAX - addr || wbuf > ULONG_MAX)
		return CMD_RET_USAGE;
	if (sink_blk_area(argv[1], argv[2], offs, &dev, &start, &count))
		return CMD_RET_FAILURE;

	/*
	 * Keep the zstd window, which may come from LMB, off the input. LMB
	 * reserves all of it or nothing, and gives out no memory outside
	 * ram_base..ram_top: an input it refuses is used only if none of it
	 * lies there, such as one in flash.
	 */
	if (lmb_read_check(addr, len) && addr < gd->ram_top &&
	    addr + len > gd->ram_base) {
		printf("zstdwrite: cannot reserve the input at %#llx in LMB\n",
		       addr);
		return CMD_RET_FAILURE;
	}

	s = sink_to_blk(dev, start, count, wbuf);
	if (!s)
		return CMD_RET_FAILURE;
	if (sink_set_format(s, SINK_ZSTD)) {
		sink_abort(s);
		return CMD_RET_FAILURE;
	}

	src = map_sysmem(addr, len);
	for (done = 0; done < len && !ret; done += n) {
		n = min(len - done, (u64)PIECE);
		ret = sink_write(s, src + done, n);
		/* after the last piece only the finish is left: no stop there */
		if (!ret && done + n < len && ctrlc()) {
			puts("abort\n");
			ret = -EINTR;
		}
	}
	unmap_sysmem(src);

	if (ret) {
		sink_abort(s);
		return CMD_RET_FAILURE;
	}
	if (sink_finish(s, &outlen))
		return CMD_RET_FAILURE;
	printf("%llu bytes written\n", outlen);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(
	zstdwrite, 7, 0, do_zstdwrite,
	"decompress zstd from memory and write it to a block device",
	"<interface> <dev>[.<hwpart>][:<part>|#<name>] <addr> <length>\n"
	"    [wbuf=100000 [offs=0]]\n"
	"\twithout a partition, zstdwrite writes to the whole device\n"
	"\twbuf is the size in bytes (hex) of the write buffer,\n"
	"\t\ta multiple of the block size\n"
	"\toffs is the output start offset in bytes (hex) into the\n"
	"\t\tdevice or partition, a multiple of the block size"
);
