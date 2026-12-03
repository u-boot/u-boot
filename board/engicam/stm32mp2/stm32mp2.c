// SPDX-License-Identifier: GPL-2.0-or-later OR BSD-3-Clause
/*
 * Copyright (C) 2026 Amarula Solutions, Dario Binacchi <dario.binacchi@amarulasolutions.com>
 * Copyright (C) 2026 Engicam srl
 */

#define LOG_CATEGORY LOGC_BOARD

#include <alist.h>
#include <config.h>
#include <env.h>
#include <extension_board.h>
#include <log.h>
#include <dm/ofnode.h>
#include <linux/string.h>

int checkboard(void)
{
	const char *fdt_compat;
	int fdt_compat_len;

	fdt_compat = ofnode_get_property(ofnode_root(), "compatible",
					 &fdt_compat_len);

	log_info("Board: stm32mp2 (%s)\n",
		 fdt_compat && fdt_compat_len ? fdt_compat : "");

	return 0;
}

static const char *microgea_get_display(void)
{
	const char *display = env_get("display");

	if (!display || !*display)
		display = env_get_default("display");

	return display;
}

int board_late_init(void)
{
	const char *fdt_compat;
	int fdt_compat_len;

	if (IS_ENABLED(CONFIG_ENV_VARS_UBOOT_RUNTIME_CONFIG)) {
		fdt_compat = ofnode_get_property(ofnode_root(), "compatible",
						 &fdt_compat_len);
		if (fdt_compat && fdt_compat_len)
			env_set("board_name", fdt_compat);
	}

	if (!env_get("fdtfile"))
		env_set("fdtfile", CONFIG_DEFAULT_DEVICE_TREE ".dtb");

	return 0;
}

/*
 * The display is described by the Linux devicetree overlay
 * <fdtfile without .dtb>-overlay-<display>.dtbo
 */
static int microgea_extension_board_scan(struct udevice *dev,
					 struct alist *extension_list)
{
	struct extension display = {0};
	const char *fdtfile, *name;
	int len, ret;

	name = microgea_get_display();
	if (!name || !*name)
		return 0;

	fdtfile = env_get("fdtfile");
	if (!fdtfile) {
		log_err("fdtfile not set, cannot select the display overlay\n");
		return -ENOENT;
	}

	len = strlen(fdtfile);
	if (len > 4 && !strcmp(fdtfile + len - 4, ".dtb"))
		len -= 4;

	ret = snprintf(display.overlay, sizeof(display.overlay),
		       "%.*s-overlay-%s.dtbo", len, fdtfile, name);
	if (ret >= sizeof(display.overlay)) {
		log_err("display overlay name too long\n");
		return -ENAMETOOLONG;
	}

	strlcpy(display.name, name, sizeof(display.name));
	strlcpy(display.owner, "Engicam", sizeof(display.owner));
	strlcpy(display.other, "Display", sizeof(display.other));
	if (!alist_add(extension_list, display))
		return -ENOMEM;

	return 1;
}

U_BOOT_EXTENSION(microgea_extension, microgea_extension_board_scan);

U_BOOT_DRVINFO(microgea_extension) = {
	.name = "microgea_extension",
};
