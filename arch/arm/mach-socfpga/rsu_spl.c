// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2022-2023 Intel Corporation <www.intel.com>
 * Copyright (C) 2026 Altera Corporation <www.altera.com>
 */

#include <env_internal.h>
#include <log.h>
#include <spi.h>
#include <spi_flash.h>
#include <stdio.h>
#include <asm/arch/mailbox_s10.h>
#include <asm/arch/rsu.h>
#include <asm/arch/rsu_flash_if.h>
#include <asm/arch/rsu_s10.h>
#include <asm/arch/rsu_spl.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/sizes.h>
#include <linux/string.h>

#define SSBL_PART_PREFIX	"SSBL."
#define RSU_ADDR_MASK		0xFFFFFFFF
#define RSU_ADDR_SHIFT		32
#define UBOOT_ENV_EXT		".env"
#define UBOOT_IMG_EXT		".img"
#define UBOOT_ITB_EXT		".itb"
#define UBOOT_ENV_PREFIX	"u-boot_"
#define UBOOT_ENV_REDUND_PREFIX	"u-boot-redund_"
#define UBOOT_PREFIX		"u-boot_"
#define FACTORY_IMG_NAME	"FACTORY_IM"

#define RSU_SPL_SPT_SLOT_MAX	127

/* Bytes; pairs with CONFIG_SYS_SPI_U_BOOT_OFFS so env-offset math cannot underflow. */
#define RSU_SPL_SSBL_FALLBACK_BYTES \
	(CONFIG_SPL_SOCFPGA_RSU_SSBL_FALLBACK * SZ_1M)

static unsigned int rsu_spl_spt_nentries(const struct socfpga_rsu_s10_spt *spt)
{
	if (spt->magic_number != RSU_S10_SPT_MAGIC_NUMBER)
		return 0;
	if (spt->entries > RSU_SPL_SPT_SLOT_MAX)
		return RSU_SPL_SPT_SLOT_MAX;
	return spt->entries;
}

static int get_spl_slot(struct socfpga_rsu_s10_spt *rsu_spt,
			size_t rsu_spt_size, int *crt_spt_index)
{
	u32 rsu_spt0_offset = 0, rsu_spt1_offset = 0;
	u32 spt_offset[4] = {0};
	struct rsu_status_info rsu_status = {0};
	struct rsu_flash flash = {0};
	unsigned int nentries;
	int i;
	int pret;
	int ret = -EINVAL;

	/* get rsu status */
	if (mbox_rsu_status((u32 *)&rsu_status, sizeof(rsu_status) / 4)) {
		puts("RSU: Error - mbox_rsu_status failed!\n");
		return -EOPNOTSUPP;
	}

	/* get spt offsets */
	if (mbox_rsu_get_spt_offset(spt_offset, 4)) {
		puts("RSU: Error - mbox_rsu_get_spt_offset failed!\n");
		return -EINVAL;
	}

	rsu_spt0_offset = spt_offset[SPT0_INDEX];
	rsu_spt1_offset = spt_offset[SPT1_INDEX];

	pret = rsu_flash_probe(&flash, CONFIG_SF_DEFAULT_BUS,
			       CONFIG_SOCFPGA_RSU_SF_CS);
	if (pret) {
		printf("RSU: Error - rsu_mtd_probe failed (%d)!\n", pret);
		return pret;
	}

	/* read spt0 */
	pret = rsu_flash_read(&flash, rsu_spt0_offset, rsu_spt_size, rsu_spt);
	if (pret) {
		printf("RSU: Error - rsu_mtd_read spt0 failed (%d)!\n", pret);
		ret = pret;
		goto out;
	}

	/* if spt0 does not have the correct magic number */
	if (rsu_spt->magic_number != RSU_S10_SPT_MAGIC_NUMBER) {
		/* read spt1 */
		pret = rsu_flash_read(&flash, rsu_spt1_offset, rsu_spt_size,
				      rsu_spt);
		if (pret) {
			printf("RSU: Error - rsu_mtd_read spt1 failed (%d)!\n",
			       pret);
			ret = pret;
			goto out;
		}

		/* bail out if spt1 does not have the correct magic number */
		if (rsu_spt->magic_number != RSU_S10_SPT_MAGIC_NUMBER) {
			printf("RSU: Error: spt table magic number not match 0x%08x!\n",
			       rsu_spt->magic_number);
			goto out;
		}
	}

	nentries = rsu_spl_spt_nentries(rsu_spt);
	if (!nentries)
		goto out;

	/* Flash may omit NUL in 16-byte names; cap strings for strstr/printf safety */
	for (i = 0; i < (int)nentries; i++)
		rsu_spt->spt_slot[i].name[MAX_PART_NAME_LENGTH - 1] = '\0';

	/* display status */
	debug("RSU current image:  0x%08x\n", (u32)rsu_status.current_image);
	debug("RSU state:          0x%08x\n", rsu_status.state);
	debug("RSU error location: 0x%08x\n", rsu_status.error_location);
	debug("RSU error details:  0x%08x\n", rsu_status.error_details);

	/* display partitions */
	for (i = 0; i < (int)nentries; i++) {
		debug("RSU: Partition '%s' start=0x%08x length=0x%08x\n",
		      rsu_spt->spt_slot[i].name, rsu_spt->spt_slot[i].offset[0],
		      rsu_spt->spt_slot[i].length);
	}

	/* locate the SPT entry for currently loaded image */
	for (i = 0; i < (int)nentries; i++) {
		if (((rsu_status.current_image & RSU_ADDR_MASK) ==
			rsu_spt->spt_slot[i].offset[0]) &&
		   ((rsu_status.current_image >> RSU_ADDR_SHIFT) ==
			rsu_spt->spt_slot[i].offset[1])) {
			*crt_spt_index = i;
			ret = 0;
			goto out;
		}
	}

	puts("RSU: Error - could not locate SPL partition in the SPT table!\n");
out:
	rsu_flash_unclaim(&flash);
	return ret;
}

static int get_ssbl_slot(struct socfpga_rsu_s10_spt_slot *rsu_ssbl_slot)
{
	struct socfpga_rsu_s10_spt rsu_spt = {0};
	int crt_spt_index = -EINVAL;
	char *result;
	unsigned int nentries;
	int i, ret;

	rsu_ssbl_slot->offset[0] = -EINVAL;

	ret = get_spl_slot(&rsu_spt, sizeof(rsu_spt), &crt_spt_index);
	if (ret) {
		puts("RSU: Error - could not locate partition in the SPT table!\n");
		return ret;
	}

	nentries = rsu_spl_spt_nentries(&rsu_spt);

	/* locate the u-boot proper(SSBL) partition and return its address */
	for (i = 0; i < (int)nentries; i++) {
		/* get the substring ptr to the first occurrence of SSBL. prefix */
		result = strstr(rsu_spt.spt_slot[i].name, SSBL_PART_PREFIX);

		/* skip if not found the SSBL prefix */
		if (!result)
			continue;

		/* check if the prefix is located at the first */
		if (result == rsu_spt.spt_slot[i].name) {
			/* move to the substring after SSBL. prefix */
			result += strlen(SSBL_PART_PREFIX);

			/* compare SPL's spt name after the prefix */
			if (!strncmp(result, rsu_spt.spt_slot[crt_spt_index].name,
				     MAX_PART_NAME_LENGTH - strlen(SSBL_PART_PREFIX)) ||
			    !strncmp(result, rsu_spt.spt_slot[crt_spt_index].name,
				     strlen(FACTORY_IMG_NAME))) {
				printf("RSU: found SSBL partition %s at address 0x%08x.\n",
				       result, (int)rsu_spt.spt_slot[i].offset[0]);
				memcpy(rsu_ssbl_slot, &rsu_spt.spt_slot[i],
				       sizeof(struct socfpga_rsu_s10_spt_slot));

				return 0;
			}
		}
	}

	/* fail to find u-boot proper(SSBL) */
	if (crt_spt_index >= 0 && crt_spt_index < (int)nentries)
		printf("RSU: Error - could not find u-boot proper partition SSBL.%s!\n",
		       rsu_spt.spt_slot[crt_spt_index].name);
	else
		puts("RSU: Error - could not find u-boot proper (SSBL) partition!\n");

	return -EINVAL;
}

int rsu_spl_mmc_filename(char *filename, int max_size)
{
	struct socfpga_rsu_s10_spt rsu_spt = {0};
	int crt_spt_index = -EINVAL;
	int ret;

	if (!filename) {
		printf("RSU: filename is NULL!\n");
		return -ENOENT;
	}

	/*
	 * max_size is `int` for ABI reasons but used as size_t below;
	 * reject non-positive up front so it cannot sign-extend.
	 */
	if (max_size <= 0)
		return -EINVAL;

	if ((strlen(UBOOT_PREFIX) + MAX_PART_NAME_LENGTH + strlen(UBOOT_ITB_EXT))
	     > (size_t)max_size)
		return -ENAMETOOLONG;

	ret = get_spl_slot(&rsu_spt, sizeof(rsu_spt), &crt_spt_index);
	if (ret) {
		if (ret == -EOPNOTSUPP) {
			puts("RSU: Error - mbox_rsu_status failed! Check for RSU image.\n");
			return -EOPNOTSUPP;
		}

		/*
		 * Return the error so the generic MMC loader can fall back to
		 * CONFIG_SPL_FS_LOAD_PAYLOAD_NAME instead of hard-stopping SPL.
		 */
		puts("RSU: Error - could not find u-boot proper (SSBL) for MMC load\n");
		return ret;
	}

	if (IS_ENABLED(CONFIG_SPL_LOAD_FIT))
		ret = snprintf(filename, (size_t)max_size, "%s%s%s", UBOOT_PREFIX,
			       rsu_spt.spt_slot[crt_spt_index].name, UBOOT_ITB_EXT);
	else
		ret = snprintf(filename, (size_t)max_size, "%s%s%s", UBOOT_PREFIX,
			       rsu_spt.spt_slot[crt_spt_index].name, UBOOT_IMG_EXT);

	if (ret < 0 || ret >= max_size)
		return -ENAMETOOLONG;

	printf("%s, filename: %s\n", __func__, filename);
	return 0;
}

int rsu_spl_mmc_env_name(char *filename, int max_size, bool redund)
{
	struct socfpga_rsu_s10_spt rsu_spt = {0};
	int crt_spt_index = -EINVAL;
	int ret;

	if (!filename) {
		printf("RSU: filename is NULL!\n");
		return -ENOENT;
	}

	/* Same signed/unsigned guard as rsu_spl_mmc_filename(). */
	if (max_size <= 0)
		return -EINVAL;

	/*
	 * Only one of UBOOT_ENV_REDUND_PREFIX / UBOOT_ENV_PREFIX is used
	 * per call; size against the chosen one so a buffer that actually
	 * fits is not falsely rejected.
	 */
	if ((strlen(redund ? UBOOT_ENV_REDUND_PREFIX : UBOOT_ENV_PREFIX) +
	     MAX_PART_NAME_LENGTH + strlen(UBOOT_ENV_EXT)) > (size_t)max_size)
		return -ENAMETOOLONG;

	ret = get_spl_slot(&rsu_spt, sizeof(rsu_spt), &crt_spt_index);
	if (ret) {
		if (ret == -EOPNOTSUPP) {
			puts("RSU: Error - mbox_rsu_status failed! Check for RSU image.\n");
			return -EOPNOTSUPP;
		}

		/* should throw error if cannot find u-boot proper(SSBL) in MMC */
		printf("ERROR: could not find u-boot.env!");
		return ret;
	}

	if (redund)
		ret = snprintf(filename, (size_t)max_size, "%s%s%s",
			       UBOOT_ENV_REDUND_PREFIX,
			       rsu_spt.spt_slot[crt_spt_index].name,
			       UBOOT_ENV_EXT);
	else
		ret = snprintf(filename, (size_t)max_size, "%s%s%s",
			       UBOOT_ENV_PREFIX,
			       rsu_spt.spt_slot[crt_spt_index].name,
			       UBOOT_ENV_EXT);

	if (ret < 0 || ret >= max_size)
		return -ENAMETOOLONG;

	printf("%s, filename: %s\n", __func__, filename);
	return 0;
}

/*
 * Resolve the SSBL SPT slot. On any failure, fill *slot with the
 * compile-time/fallback bounds used by SPI load and env offset math so
 * callers never need to panic — SPL can keep booting from a known offset.
 * Results are cached for the life of this binary so address/size/env
 * helpers share one SPT walk instead of re-probing flash repeatedly.
 * Failure logs are caller-neutral so the first cache miss does not bias
 * the message toward QSPI vs env.
 */
static int rsu_spl_lookup_ssbl(struct socfpga_rsu_s10_spt_slot *slot)
{
	static struct socfpga_rsu_s10_spt_slot cached;
	static int cached_ret;
	static bool valid;
	int ret;

	if (valid) {
		*slot = cached;
		return cached_ret;
	}

	memset(slot, 0, sizeof(*slot));
	ret = get_ssbl_slot(slot);
	if (ret) {
		if (ret == -EOPNOTSUPP)
			puts("RSU: Error - mbox_rsu_status failed! Check for RSU image.\n");
		else
			puts("RSU: Error - SSBL SPT lookup failed; using fallback offset/size\n");
		slot->offset[0] = CONFIG_SYS_SPI_U_BOOT_OFFS;
		slot->length = RSU_SPL_SSBL_FALLBACK_BYTES;
		goto cache;
	}

	if (!slot->length) {
		puts("RSU: Error - SSBL slot length is zero; using fallback size\n");
		slot->offset[0] = CONFIG_SYS_SPI_U_BOOT_OFFS;
		slot->length = RSU_SPL_SSBL_FALLBACK_BYTES;
		ret = -EINVAL;
		goto cache;
	}

	ret = 0;
cache:
	cached = *slot;
	cached_ret = ret;
	valid = true;
	return ret;
}

u32 rsu_spl_ssbl_address(void)
{
	struct socfpga_rsu_s10_spt_slot slot;
	int ret;

	ret = rsu_spl_lookup_ssbl(&slot);
	if (!ret)
		printf("RSU: Success found SSBL at offset: %08x.\n",
		       slot.offset[0]);
	return slot.offset[0];
}

u32 rsu_spl_ssbl_size(void)
{
	struct socfpga_rsu_s10_spt_slot slot;
	int ret;

	ret = rsu_spl_lookup_ssbl(&slot);
	if (!ret)
		printf("RSU: Success found SSBL with length: %08x.\n",
		       slot.length);
	return slot.length;
}

unsigned int spl_spi_get_uboot_offs(struct spi_flash *flash)
{
	return rsu_spl_ssbl_address();
}

/*
 * One SPT lookup for both primary and (optional) redundant env offsets so
 * save/load do not re-probe flash / re-walk the SPT four times.
 */
static int rsu_spl_env_ssbl_bounds(u32 *base, u32 *len)
{
	struct socfpga_rsu_s10_spt_slot slot;
	int ret;

	ret = rsu_spl_lookup_ssbl(&slot);
	*base = slot.offset[0];
	*len = slot.length;
	return ret;
}

u32 env_sf_get_env_offset(void)
{
	u32 base, len, need;

	rsu_spl_env_ssbl_bounds(&base, &len);
	/*
	 * When redundant env is enabled, reserve a 2x CONFIG_ENV_SIZE tail
	 * inside the SSBL slot: [primary][redund] ending at ssbl_end. A
	 * single-env build keeps a 1x tail. Never place either copy past the
	 * slot boundary.
	 */
#ifdef CONFIG_ENV_OFFSET_REDUND
	need = 2 * CONFIG_ENV_SIZE;
#else
	need = CONFIG_ENV_SIZE;
#endif

	if (len < need) {
		printf("RSU: SSBL length 0x%x too small for env (need 0x%x); using CONFIG_ENV_OFFSET\n",
		       len, need);
		return CONFIG_ENV_OFFSET;
	}

	return base + len - need;
}

#ifdef CONFIG_ENV_OFFSET_REDUND
u32 env_sf_get_env_offset_redund(void)
{
	u32 base, len;

	rsu_spl_env_ssbl_bounds(&base, &len);

	if (len < 2 * CONFIG_ENV_SIZE) {
		printf("RSU: SSBL length 0x%x too small for redundant env; using CONFIG_ENV_OFFSET_REDUND\n",
		       len);
		return CONFIG_ENV_OFFSET_REDUND;
	}

	/*
	 * Immediately after primary, still inside the SSBL slot:
	 *   primary = ssbl_end - 2*ENV_SIZE
	 *   redund  = ssbl_end - ENV_SIZE  (== primary + ENV_SIZE)
	 */
	return base + len - CONFIG_ENV_SIZE;
}
#endif
