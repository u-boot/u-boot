// SPDX-License-Identifier: GPL-2.0+
/*
 * SCPI messages to the G12A SCP firmware (BL30) over the MHU mailbox
 */

#include <errno.h>
#include <asm/io.h>
#include <asm/arch/g12a.h>
#include <asm/arch/scpi.h>
#include <linux/bitfield.h>
#include <linux/iopoll.h>

/* Low-priority MHU channel: AP to SCP on SET/STAT/CLR_4, replies on _1 */
#define G12A_MHU_SCP_STAT	(G12A_HIU_BASE + 0x414)
#define G12A_MHU_SCP_CLR	(G12A_HIU_BASE + 0x418)
#define G12A_MHU_AP_SET		(G12A_HIU_BASE + 0x434)
#define G12A_MHU_AP_STAT	(G12A_HIU_BASE + 0x438)
#define G12A_MHU_AP_CLR		(G12A_HIU_BASE + 0x43c)

/* AP to SCP low-priority payload in the shared SRAM */
#define G12A_MHU_AP_PAYLOAD	0xfffe7200

#define SCPI_CMD_ID		GENMASK(7, 0)
#define SCPI_CMD_CLIENT		GENMASK(15, 8)
#define SCPI_CMD_SIZE		GENMASK(28, 20)

#define SCPI_CMD_SET_USR_DATA	0x20

#define SCPI_TIMEOUT_US		100000

int meson_scpi_set_usr_data(u8 client, u32 val)
{
	u32 reg;
	int ret;

	/* Drop a reply that came late for a request that timed out */
	writel(~0, G12A_MHU_SCP_CLR);
	writel(~0, G12A_MHU_AP_CLR);
	writel(val, G12A_MHU_AP_PAYLOAD);
	writel(FIELD_PREP(SCPI_CMD_ID, SCPI_CMD_SET_USR_DATA) |
	       FIELD_PREP(SCPI_CMD_CLIENT, client) |
	       FIELD_PREP(SCPI_CMD_SIZE, sizeof(val)), G12A_MHU_AP_SET);

	ret = readl_poll_timeout(G12A_MHU_AP_STAT, reg, !reg, SCPI_TIMEOUT_US);
	if (ret) {
		/* Do not leave a stale request for the SCP to pick up later */
		writel(~0, G12A_MHU_AP_CLR);
		return ret;
	}

	ret = readl_poll_timeout(G12A_MHU_SCP_STAT, reg, reg, SCPI_TIMEOUT_US);
	writel(~0, G12A_MHU_SCP_CLR);

	return ret;
}
