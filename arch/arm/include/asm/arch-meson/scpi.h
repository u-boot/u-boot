/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __MESON_SCPI_H__
#define __MESON_SCPI_H__

#include <linux/types.h>

/**
 * meson_scpi_set_usr_data - send SCPI_CMD_SET_USR_DATA to the SCP firmware
 *
 * @client: SCPI client id; its meaning is defined by the BL30 firmware
 * @val: value for the client
 * Return: 0 once the SCP has replied, -ETIMEDOUT otherwise
 */
int meson_scpi_set_usr_data(u8 client, u32 val);

#endif /* __MESON_SCPI_H__ */
