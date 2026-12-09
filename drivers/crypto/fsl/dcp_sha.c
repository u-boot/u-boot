// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * SHA1/SHA256 hardware acceleration using the DCP on i.MX
 *
 * Copyright (C) 2026 Tomas Paukrt
 *
 * Based on drivers/crypto/mxs-dcp.c from Linux
 * Copyright (C) 2013 Marek Vasut <marex@denx.de>
 *
 * Hardware restrictions handled by this driver:
 * - all packets except the last one must be a multiple of 64 bytes long
 * - the hash of a zero length message cannot be computed
 * - a channel error is only cleared by a soft reset
 *
 * The hash state is kept in the DCP, so only one progressive hashing
 * operation can be in progress at a time.
 */

#include <cpu_func.h>
#include <hw_sha.h>
#include <log.h>
#include <malloc.h>
#include <memalign.h>
#include <asm/io.h>
#include <asm/arch/imx-regs.h>
#include <asm/arch/sys_proto.h>
#include <linux/bitops.h>
#include <linux/errno.h>
#include <linux/iopoll.h>
#include <linux/kernel.h>
#include <linux/sizes.h>
#include <linux/string.h>
#include <u-boot/schedule.h>
#include <u-boot/sha1.h>
#include <u-boot/sha256.h>

#define DCP_CTRL				0x000
#define DCP_CTRL_GATHER_RESIDUAL_WRITES		BIT(23)
#define DCP_CTRL_ENABLE_CONTEXT_CACHING		BIT(22)

#define DCP_STAT				0x010
#define DCP_STAT_CLR				0x018
#define DCP_STAT_IRQ_CH0			BIT(0)

#define DCP_CHANNELCTRL				0x020
#define DCP_CHANNELCTRL_ENABLE_CH0		BIT(0)

#define DCP_CH0CMDPTR				0x100
#define DCP_CH0SEMA				0x110
#define DCP_CH0STAT				0x120
#define DCP_CH0STAT_CLR				0x128
#define DCP_CH0STAT_ERROR_MASK			0xff

#define DCP_CONTROL0_INTERRUPT			BIT(0)
#define DCP_CONTROL0_DECR_SEMAPHORE		BIT(1)
#define DCP_CONTROL0_ENABLE_HASH		BIT(6)
#define DCP_CONTROL0_HASH_INIT			BIT(12)
#define DCP_CONTROL0_HASH_TERM			BIT(13)

#define DCP_CONTROL1_HASH_SELECT_SHA1		(0 << 16)
#define DCP_CONTROL1_HASH_SELECT_SHA256		(2 << 16)

#define DCP_SHA_BLOCK_SIZE			64
#define DCP_SHA_PAYLOAD_SIZE			64
#define DCP_MAX_PACKET_SIZE			SZ_1M
#define DCP_TIMEOUT_US				1000000

#define DCP_REG(reg)				(DCP_BASE_ADDR + (reg))

static const u8 sha1_null_hash[SHA1_SUM_LEN] = {
	0xda, 0x39, 0xa3, 0xee, 0x5e, 0x6b, 0x4b, 0x0d, 0x32, 0x55,
	0xbf, 0xef, 0x95, 0x60, 0x18, 0x90, 0xaf, 0xd8, 0x07, 0x09,
};

static const u8 sha256_null_hash[SHA256_SUM_LEN] = {
	0xe3, 0xb0, 0xc4, 0x42, 0x98, 0xfc, 0x1c, 0x14,
	0x9a, 0xfb, 0xf4, 0xc8, 0x99, 0x6f, 0xb9, 0x24,
	0x27, 0xae, 0x41, 0xe4, 0x64, 0x9b, 0x93, 0x4c,
	0xa4, 0x95, 0x99, 0x1b, 0x78, 0x52, 0xb8, 0x55,
};

struct dcp_dma_desc {
	u32 next_cmd_addr;
	u32 control0;
	u32 control1;
	u32 source;
	u32 destination;
	u32 size;
	u32 payload;
	u32 status;
};

struct dcp_sha_ctx {
	/* written by the DCP, must not share cache lines with other data */
	u8 digest[DCP_SHA_PAYLOAD_SIZE] __aligned(ARCH_DMA_MINALIGN);
	/* read by the DCP */
	struct dcp_dma_desc desc __aligned(ARCH_DMA_MINALIGN);
	u8 buf[DCP_SHA_BLOCK_SIZE] __aligned(ARCH_DMA_MINALIGN);
	/* used by the CPU only */
	u32 algo;
	unsigned int fill;
	bool init;
	bool term;
} __aligned(ARCH_DMA_MINALIGN);

static int dcp_hw_reset(void)
{
	if (mxs_reset_block((struct mxs_register_32 *)DCP_REG(DCP_CTRL))) {
		log_err("DCP reset failed\n");
		return -ETIMEDOUT;
	}

	writel(DCP_CTRL_GATHER_RESIDUAL_WRITES |
	       DCP_CTRL_ENABLE_CONTEXT_CACHING, DCP_REG(DCP_CTRL));
	writel(DCP_CHANNELCTRL_ENABLE_CH0, DCP_REG(DCP_CHANNELCTRL));

	return 0;
}

static int dcp_sha_run(struct dcp_sha_ctx *ctx, const void *src, u32 size)
{
	struct dcp_dma_desc *desc = &ctx->desc;
	u32 stat;
	int ret;

	schedule();

	desc->next_cmd_addr = 0;
	desc->control0 = DCP_CONTROL0_INTERRUPT | DCP_CONTROL0_DECR_SEMAPHORE |
			 DCP_CONTROL0_ENABLE_HASH;
	desc->control1 = ctx->algo;
	desc->source = (u32)virt_to_phys((void *)src);
	desc->destination = 0;
	desc->size = size;
	desc->payload = 0;
	desc->status = 0;

	if (ctx->init)
		desc->control0 |= DCP_CONTROL0_HASH_INIT;

	if (ctx->term) {
		desc->control0 |= DCP_CONTROL0_HASH_TERM;
		desc->payload = (u32)virt_to_phys(ctx->digest);
	}

	/* dirty cache lines must not overwrite the digest written by the DCP */
	flush_dcache_range((ulong)ctx, (ulong)ctx + sizeof(*ctx));
	flush_dcache_range(ALIGN_DOWN((ulong)src, ARCH_DMA_MINALIGN),
			   ALIGN((ulong)src + size, ARCH_DMA_MINALIGN));

	writel(DCP_STAT_IRQ_CH0, DCP_REG(DCP_STAT_CLR));
	writel(DCP_CH0STAT_ERROR_MASK, DCP_REG(DCP_CH0STAT_CLR));
	writel((u32)virt_to_phys(desc), DCP_REG(DCP_CH0CMDPTR));
	writel(1, DCP_REG(DCP_CH0SEMA));

	ret = readl_poll_timeout(DCP_REG(DCP_STAT), stat,
				 stat & DCP_STAT_IRQ_CH0, DCP_TIMEOUT_US);
	if (!ret && (readl(DCP_REG(DCP_CH0STAT)) & DCP_CH0STAT_ERROR_MASK))
		ret = -EIO;
	if (ret) {
		log_err("DCP failed (%d)\n", ret);
		dcp_hw_reset();
		return ret;
	}

	/* the digest could be speculatively cached during the transfer */
	if (ctx->term)
		invalidate_dcache_range((ulong)ctx->digest,
					(ulong)ctx->digest + sizeof(ctx->digest));

	ctx->init = false;

	return 0;
}

int hw_sha_init(struct hash_algo *algo, void **ctxp)
{
	struct dcp_sha_ctx *ctx;
	u32 sel;
	int ret;

	if (algo->digest_size == SHA1_SUM_LEN)
		sel = DCP_CONTROL1_HASH_SELECT_SHA1;
	else if (algo->digest_size == SHA256_SUM_LEN)
		sel = DCP_CONTROL1_HASH_SELECT_SHA256;
	else
		return -EINVAL;

	ret = dcp_hw_reset();
	if (ret)
		return ret;

	ctx = malloc_cache_aligned(sizeof(*ctx));
	if (!ctx)
		return -ENOMEM;

	ctx->algo = sel;
	ctx->fill = 0;
	ctx->init = true;
	ctx->term = false;

	*ctxp = ctx;

	return 0;
}

static int dcp_sha_update(struct hash_algo *algo, struct dcp_sha_ctx *ctx,
			  const u8 *src, unsigned int size, int is_last)
{
	unsigned int len;
	int i, ret;

	if (ctx->term)
		return -EINVAL;

	while (size) {
		/* hash whole blocks directly and buffer the rest */
		if (!ctx->fill && size >= DCP_SHA_BLOCK_SIZE) {
			len = min_t(unsigned int, DCP_MAX_PACKET_SIZE,
				    ALIGN_DOWN(size, DCP_SHA_BLOCK_SIZE));
			ret = dcp_sha_run(ctx, src, len);
		} else {
			len = min(size, DCP_SHA_BLOCK_SIZE - ctx->fill);
			memcpy(ctx->buf + ctx->fill, src, len);
			ctx->fill += len;
			ret = 0;
			if (ctx->fill == DCP_SHA_BLOCK_SIZE) {
				ret = dcp_sha_run(ctx, ctx->buf, ctx->fill);
				ctx->fill = 0;
			}
		}
		if (ret)
			return ret;
		src += len;
		size -= len;
	}

	if (!is_last)
		return 0;

	ctx->term = true;

	/* the DCP cannot hash a zero length message */
	if (ctx->init && !ctx->fill) {
		memcpy(ctx->digest, ctx->algo == DCP_CONTROL1_HASH_SELECT_SHA1 ?
		       sha1_null_hash : sha256_null_hash, algo->digest_size);
		return 0;
	}

	ret = dcp_sha_run(ctx, ctx->buf, ctx->fill);
	if (ret)
		return ret;

	/* the DCP stores the digest in reversed byte order */
	for (i = 0; i < algo->digest_size / 2; i++)
		swap(ctx->digest[i], ctx->digest[algo->digest_size - 1 - i]);

	return 0;
}

int hw_sha_update(struct hash_algo *algo, void *ctx, const void *buf,
		  unsigned int size, int is_last)
{
	int ret;

	ret = dcp_sha_update(algo, ctx, buf, size, is_last);
	if (ret)
		free(ctx);

	return ret;
}

int hw_sha_finish(struct hash_algo *algo, void *ctxv, void *dest_buf,
		  int size)
{
	struct dcp_sha_ctx *ctx = ctxv;
	int ret = 0;

	if (size < algo->digest_size)
		ret = -EINVAL;
	else if (!ctx->term)
		ret = dcp_sha_update(algo, ctx, NULL, 0, 1);

	if (!ret)
		memcpy(dest_buf, ctx->digest, algo->digest_size);

	free(ctx);

	return ret;
}

static void dcp_sha(int digest_size, const unsigned char *in,
		    unsigned int size, unsigned char *out)
{
	struct hash_algo algo = { .digest_size = digest_size };
	void *ctx;
	int ret;

	ret = hw_sha_init(&algo, &ctx);
	if (!ret)
		ret = hw_sha_update(&algo, ctx, in, size, 1);
	if (!ret)
		ret = hw_sha_finish(&algo, ctx, out, digest_size);

	/* return an invalid hash on failure */
	if (ret)
		memset(out, 0, digest_size);
}

void hw_sha1(const unsigned char *in, unsigned int size, unsigned char *out,
	     unsigned int chunk_size)
{
	dcp_sha(SHA1_SUM_LEN, in, size, out);
}

void hw_sha256(const unsigned char *in, unsigned int size, unsigned char *out,
	       unsigned int chunk_size)
{
	dcp_sha(SHA256_SUM_LEN, in, size, out);
}
