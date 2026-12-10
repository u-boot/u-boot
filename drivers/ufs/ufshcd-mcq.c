// SPDX-License-Identifier: GPL-2.0-only
/*
 * ufshcd-mcq.c - UFSHCI 4.0 Multi-Circular Queue (MCQ) support
 *
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 *
 * Allocates a single SQ/CQ pair (queue index 0) and drives it with a
 * strict submit-then-poll sequence: at most one command is ever
 * outstanding, so there is no need to track multiple in-flight
 * requests or use interrupts - the hardware tail/head pointers are
 * polled directly, the same way the legacy SDB path does.
 */

#include <dm.h>
#include <log.h>
#include <malloc.h>
#include <memalign.h>
#include <phys2bus.h>
#include <time.h>
#include <dm/device_compat.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/iopoll.h>

#include "ufs.h"
#include "ufshcd-mcq.h"

/*
 * Submission/completion poll timeout, ms. Unlike the SDB path, this
 * applies in every power mode, including SLOWAUTO during early init:
 * a command that never completes must not hang the boot.
 */
#define MCQ_POLL_TIMEOUT_MS	1500

/* SQ stop poll timeout, us */
#define MCQ_SQ_STOP_TIMEOUT_US	100000

bool ufshcd_mcq_capable(struct ufs_hba *hba)
{
	return (hba->capabilities & MASK_MCQ_SUPPORT) &&
	       hba->ops && hba->ops->mcq_config_resource;
}

int ufshcd_mcq_alloc(struct ufs_hba *hba)
{
	hba->mcq_depth = UFSHCD_MCQ_DEPTH;

	hba->mcq_sqe_base = memalign(1024,
				     ALIGN(sizeof(struct utp_transfer_req_desc) * hba->mcq_depth,
					   ARCH_DMA_MINALIGN));
	if (!hba->mcq_sqe_base) {
		dev_err(hba->dev, "MCQ SQ ring allocation failed\n");
		return -ENOMEM;
	}

	hba->mcq_cqe_base = memalign(1024,
				     ALIGN(sizeof(struct cq_entry) * hba->mcq_depth,
					   ARCH_DMA_MINALIGN));
	if (!hba->mcq_cqe_base) {
		dev_err(hba->dev, "MCQ CQ ring allocation failed\n");
		free(hba->mcq_sqe_base);
		hba->mcq_sqe_base = NULL;
		return -ENOMEM;
	}

	memset(hba->mcq_sqe_base, 0,
	       sizeof(struct utp_transfer_req_desc) * hba->mcq_depth);
	memset(hba->mcq_cqe_base, 0,
	       sizeof(struct cq_entry) * hba->mcq_depth);
	ufshcd_cache_flush(hba->mcq_sqe_base,
			   sizeof(struct utp_transfer_req_desc) * hba->mcq_depth);
	ufshcd_cache_flush(hba->mcq_cqe_base,
			   sizeof(struct cq_entry) * hba->mcq_depth);

	return 0;
}

int ufshcd_mcq_make_operational(struct ufs_hba *hba)
{
	dma_addr_t sqe_dma_addr, cqe_dma_addr;
	u32 qsize;

	sqe_dma_addr = dev_phys_to_bus(hba->dev,
				       (phys_addr_t)(uintptr_t)hba->mcq_sqe_base);
	cqe_dma_addr = dev_phys_to_bus(hba->dev,
				       (phys_addr_t)(uintptr_t)hba->mcq_cqe_base);

	qsize = hba->mcq_depth * MCQ_ENTRY_SIZE_IN_DWORD - 1;

	/* Submission Queue base address + doorbell/interrupt-status offsets */
	writel(lower_32_bits(sqe_dma_addr), hba->mcq_cfg_base + REG_SQLBA);
	writel(upper_32_bits(sqe_dma_addr), hba->mcq_cfg_base + REG_SQUBA);
	writel((u32)((u8 *)hba->mcq_sqd_base - (u8 *)hba->mmio_base),
	       hba->mcq_cfg_base + REG_SQDAO);
	writel((u32)((u8 *)hba->mcq_sqis_base - (u8 *)hba->mmio_base),
	       hba->mcq_cfg_base + REG_SQISAO);

	/* Completion Queue base address + doorbell/interrupt-status offsets */
	writel(lower_32_bits(cqe_dma_addr), hba->mcq_cfg_base + REG_CQLBA);
	writel(upper_32_bits(cqe_dma_addr), hba->mcq_cfg_base + REG_CQUBA);
	writel((u32)((u8 *)hba->mcq_cqd_base - (u8 *)hba->mmio_base),
	       hba->mcq_cfg_base + REG_CQDAO);
	writel((u32)((u8 *)hba->mcq_cqis_base - (u8 *)hba->mmio_base),
	       hba->mcq_cfg_base + REG_CQISAO);

	hba->mcq_sq_tail_slot = 0;
	hba->mcq_cq_head_slot = 0;
	hba->mcq_failed = false;

	/* Enable Completion Queue, then Submission Queue (queue id 0) */
	writel(MCQ_QUEUE_ENABLE | qsize, hba->mcq_cfg_base + REG_CQATTR);
	writel(MCQ_QUEUE_ENABLE | qsize, hba->mcq_cfg_base + REG_SQATTR);

	/* Throttle max active commands to the depth we actually allocated */
	ufshcd_rmwl(hba, MCQ_CFG_MAC_MASK,
		    FIELD_PREP(MCQ_CFG_MAC_MASK, hba->mcq_depth - 1),
		    REG_UFS_MCQ_CFG);

	/* Switch the controller's data-command path over to MCQ */
	ufshcd_rmwl(hba, MCQ_MODE_SELECT, MCQ_MODE_SELECT, REG_UFS_MEM_CFG);

	dev_dbg(hba->dev, "MCQ operational, depth=%u\n", hba->mcq_depth);

	return 0;
}

/*
 * A command did not complete: its SQ entry has been consumed but its CQ
 * slot has not, so a late completion would be taken for the next
 * command's. Stop SQ fetching and refuse all further commands rather
 * than risk matching a command to the wrong completion.
 */
static void ufshcd_mcq_fail(struct ufs_hba *hba)
{
	u32 val;

	writel(SQ_STOP, hba->mcq_sqd_base + REG_SQRTC);
	if (readl_poll_timeout(hba->mcq_sqd_base + REG_SQRTS, val,
			       val & SQ_STS, MCQ_SQ_STOP_TIMEOUT_US))
		dev_err(hba->dev, "MCQ: SQ stop timed out\n");

	hba->mcq_failed = true;
	dev_err(hba->dev, "MCQ: queue disabled, further commands will fail\n");
}

int ufshcd_mcq_send_command(struct ufs_hba *hba)
{
	struct utp_transfer_req_desc *sqe;
	unsigned long start;
	u32 cq_tail_slot;
	u32 intr_status;

	if (hba->mcq_failed)
		return -EIO;

	/* Never report a previous command's status for this one */
	hba->mcq_last_ocs = OCS_INVALID_COMMAND_STATUS;

	sqe = &hba->mcq_sqe_base[hba->mcq_sq_tail_slot];
	memcpy(sqe, hba->utrdl, sizeof(*sqe));
	ufshcd_cache_flush(sqe, sizeof(*sqe));

	hba->mcq_sq_tail_slot++;
	if (hba->mcq_sq_tail_slot == hba->mcq_depth)
		hba->mcq_sq_tail_slot = 0;

	/* Make sure the SQE write lands before the controller is told to fetch it */
	wmb();
	writel(hba->mcq_sq_tail_slot * sizeof(struct utp_transfer_req_desc),
	       hba->mcq_sqd_base + REG_SQTP);

	start = get_timer(0);
	do {
		intr_status = ufshcd_readl(hba, REG_INTERRUPT_STATUS);
		ufshcd_writel(hba, intr_status, REG_INTERRUPT_STATUS);

		if (intr_status & hba->intr_mask & UFSHCD_ERROR_MASK) {
			dev_err(hba->dev, "MCQ: error in status:%08x\n",
				intr_status);
			ufshcd_mcq_fail(hba);
			return -EIO;
		}

		if (get_timer(start) > MCQ_POLL_TIMEOUT_MS) {
			dev_err(hba->dev, "MCQ: timed out waiting for completion\n");
			ufshcd_mcq_fail(hba);
			return -ETIMEDOUT;
		}

		cq_tail_slot = readl(hba->mcq_cqd_base + REG_CQTP) /
				sizeof(struct cq_entry);
	} while (cq_tail_slot == hba->mcq_cq_head_slot);

	ufshcd_cache_invalidate(&hba->mcq_cqe_base[hba->mcq_cq_head_slot],
				sizeof(struct cq_entry));
	hba->mcq_last_ocs = hba->mcq_cqe_base[hba->mcq_cq_head_slot].overall_status;

	hba->mcq_cq_head_slot++;
	if (hba->mcq_cq_head_slot == hba->mcq_depth)
		hba->mcq_cq_head_slot = 0;
	writel(hba->mcq_cq_head_slot * sizeof(struct cq_entry),
	       hba->mcq_cqd_base + REG_CQHP);

	return 0;
}

int ufshcd_mcq_get_tr_ocs(struct ufs_hba *hba)
{
	return hba->mcq_last_ocs & MASK_OCS;
}
