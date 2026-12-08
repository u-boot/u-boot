/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (C) 2023-2025 Variscite Ltd. - https://www.variscite.com/
 */

#ifndef _AM62X_VAR_EEPROM_H_
#define _AM62X_VAR_EEPROM_H_

#include <asm/global_data.h>

#define VAR_EEPROM_MAGIC	0x414D /* == HEX("AM") */

#define VAR_EEPROM_I2C_BUS_NAME	"i2c@20030000"
#define VAR_EEPROM_I2C_ADDR	0x50

/* Use EEPROM on TI AM63X EVK */
#define VAR_EEPROM_HEADER_ADDR	0 /* Start address of header in EEPROM */

/* Optional SOM features */
#define VAR_EEPROM_F_WIFI		BIT(0)
#define VAR_EEPROM_F_ETH		BIT(1)
#define VAR_EEPROM_F_AUDIO		BIT(2)
#define VAR_EEPROM_F_ETH_HW_DLY		BIT(3)	/* PCBA RGMII TX_CLK Delay Filter
						 * 0 = Assembled, 1 = Not Assembled
						 */

/* Helpers to extract the major and minor versions from somrev */
#define SOMREV_MINOR(val) ((val) & GENMASK(4, 0))
#define SOMREV_MAJOR(val) (1 + (((val) >> 5) & GENMASK(2, 0)))

enum {
	DDR_OFF_CTL_DATA = 0,
	DDR_OFF_PI_DATA,
	DDR_OFF_PHY_DATA,
	DRAM_TABLE_NUM, /* Number of DRAM adjustment tables */
};

struct var_eeprom {
	u16 magic;                   /* 00-0x00 - magic number */
	u8 partnum[3];               /* 02-0x02 - part number */
	u8 assembly[10];             /* 05-0x05 - assembly number */
	u8 date[9];                  /* 15-0x0f - build date */
	u8 mac[6];                   /* 24-0x18 - MAC address */
	u8 somrev;                   /* 30-0x1e - SOM revision */
	u8 version;                  /* 31-0x1f - EEPROM version */
	u8 features;                 /* 32-0x20 - SOM features */
	u8 dramsize;                 /* 33-0x21 - DRAM size */
	u16 off[DRAM_TABLE_NUM + 1]; /* 34-0x22 - DRAM table offsets */
	u8 partnum2[5];              /* 42-0x2a - part number */
	u8 reserved[5];              /* 47-0x2f - reserved, align to 32bit */
	u32 ddr_fhs_cnt;             /* 52-0x34 - Number of times to communicate
				      * to DDR for freq handshake
				      */
	u32 ddr_freq[2];             /* 56-0x38 - Frequency set points */
	u16 ddr_partnum;             /* 64-0x40 - DDR VIC Part Number */
	u32 ddr_crc32;               /* 66-0x42 - DDR adjust table crc32 */
} __packed;

#ifdef CONFIG_CPU_V7R
/* Use HSM SRAM scratch pad for R5 SPL */
#define VAR_EEPROM_SCRATCH_START	0x43c30000
#else
/* Use OCRAM as scratch pad for A53 SPL/U-Boot */
#define VAR_SCRATCH_BOOT_DEVICE	0x70000000
#define VAR_EEPROM_SCRATCH_START	(VAR_SCRATCH_BOOT_DEVICE + sizeof(u32))
#endif

#define VAR_EEPROM_DATA ((struct var_eeprom *)(VAR_EEPROM_SCRATCH_START))

int var_eeprom_read_header(struct var_eeprom *e);
int read_eeprom_header(void);
int var_eeprom_get_dram_size(struct var_eeprom *e, uint64_t *size);
int var_eeprom_is_valid(struct var_eeprom *ep);
void var_eeprom_print_prod_info(struct var_eeprom *e);

#endif /* _AM62X_VAR_EEPROM_H_ */
