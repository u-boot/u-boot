// SPDX-License-Identifier: GPL-2.0-or-later OR BSD-3-Clause
/*
 * Copyright (C) 2026 Amarula Solutions, Dario Binacchi <dario.binacchi@amarulasolutions.com>
 * Copyright (C) 2026 Engicam srl
 */

#define LOG_CATEGORY LOGC_BOARD

#include <alist.h>
#include <config.h>
#include <dm.h>
#include <env.h>
#include <event.h>
#include <extension_board.h>
#include <fdt_simplefb.h>
#include <fdt_support.h>
#include <log.h>
#include <splash.h>
#include <asm/arch/stm32.h>
#include <asm/arch/sys_proto.h>
#include <dm/device-internal.h>
#include <dm/ofnode.h>
#include <dm/ofnode_graph.h>
#include <dm/uclass-internal.h>
#include <linux/string.h>

#define MICROGEA_RK050HR345 "rk050hr345-ct106a"
#define MICROGEA_AM1280800W8TZQW "am-1280800w8tzqw-t00h"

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

/* Disable a node and unbind its device, if any */
static int microgea_disable_node(ofnode node)
{
	struct udevice *dev;
	int ret;

	if (!ofnode_valid(node))
		return 0;

	if (!device_find_global_by_ofnode(node, &dev)) {
		ret = device_unbind(dev);
		if (ret)
			return ret;
	}

	return ofnode_set_enabled(node, false);
}

static int microgea_ltdc_connect(ofnode ltdc, ofnode ep)
{
	u32 ltdc_phandle, phandle;
	ofnode ltdc_ep;
	int ret;

	ltdc_ep = ofnode_graph_get_endpoint_by_regs(ltdc, -1, -1);
	if (!ofnode_valid(ltdc_ep) || !ofnode_valid(ep) ||
	    ofnode_read_u32(ltdc_ep, "phandle", &ltdc_phandle) ||
	    ofnode_read_u32(ep, "phandle", &phandle))
		return -EINVAL;

	ret = ofnode_write_u32(ltdc_ep, "remote-endpoint", phandle);
	if (ret)
		return ret;

	return ofnode_write_u32(ep, "remote-endpoint", ltdc_phandle);
}

static int microgea_disable_compatible(const char *compat)
{
	return microgea_disable_node(ofnode_by_compatible(ofnode_null(),
							  compat));
}

static const struct microgea_display {
	const char *name;	/* value of the "display" env variable */
	const char *compatible;	/* compatible of its panel */
	const char *bridge;	/* compatible of its bridge, if any */
} microgea_displays[] = {
	{
		.name = MICROGEA_RK050HR345,
		.compatible = "rocktech," MICROGEA_RK050HR345,
	},
	{
		.name = MICROGEA_AM1280800W8TZQW,
		.compatible = "ampire," MICROGEA_AM1280800W8TZQW,
		.bridge = "st,stm32mp25-lvds",
	},
};

static bool microgea_uses_bridge(const struct microgea_display *d,
				 const char *bridge)
{
	return d && d->bridge && !strcmp(d->bridge, bridge);
}

/*
 * The U-Boot devicetree includes the overlays of all the displays. Keep
 * only the one in use, or disable the LTDC if it is not supported.
 */
static int microgea_settings_r(void)
{
	const char *display = microgea_get_display();
	const struct microgea_display *sel = NULL, *d;
	struct udevice *video;
	ofnode ltdc, node, ep;
	int i, ret;

	if (uclass_find_first_device(UCLASS_VIDEO, &video) || !video)
		return 0;

	ltdc = dev_ofnode(video);

	for (i = 0; i < ARRAY_SIZE(microgea_displays); i++) {
		if (display && !strcmp(display, microgea_displays[i].name)) {
			sel = &microgea_displays[i];
			break;
		}
	}

	for (i = 0; i < ARRAY_SIZE(microgea_displays); i++) {
		d = &microgea_displays[i];
		if (d == sel)
			continue;

		ret = microgea_disable_compatible(d->compatible);
		if (ret)
			return ret;

		if (d->bridge && !microgea_uses_bridge(sel, d->bridge)) {
			ret = microgea_disable_compatible(d->bridge);
			if (ret)
				return ret;
		}
	}

	if (!sel)
		return microgea_disable_node(ltdc);

	node = ofnode_by_compatible(ofnode_null(), sel->compatible);
	if (!ofnode_valid(node))
		return microgea_disable_node(ltdc);

	/* Connect the RGB panel to the LTDC */
	if (!sel->bridge) {
		ep = ofnode_graph_get_endpoint_by_regs(node, -1, -1);
		return microgea_ltdc_connect(ltdc, ep);
	}

	/* The bridge does not use the LTDC pins */
	ret = ofnode_delete_prop(ltdc, "pinctrl-names");
	if (!ret)
		ret = ofnode_delete_prop(ltdc, "pinctrl-0");
	if (!ret)
		ret = ofnode_delete_prop(ltdc, "pinctrl-1");
	if (ret)
		return ret;

	node = ofnode_by_compatible(ofnode_null(), sel->bridge);
	if (!ofnode_valid(node))
		return -ENODEV;

	/* Connect the bridge to the LTDC */
	ep = ofnode_graph_get_endpoint_by_regs(node, 0, -1);
	return microgea_ltdc_connect(ltdc, ep);
}
EVENT_SPY_SIMPLE(EVT_SETTINGS_R, microgea_settings_r);

#if CONFIG_IS_ENABLED(SPLASH_SOURCE)
static struct splash_location microgea_splash_locations[] = {
	{
		.name = "mmc",
		.storage = SPLASH_STORAGE_MMC,
		.flags = SPLASH_STORAGE_FS,
	},
};

/* Load the customer splash image from its partition, else the built-in logo */
int splash_screen_prepare(void)
{
	static char devpart[8];
	u32 bootmode = get_bootmode();
	unsigned int instance = (bootmode & TAMP_BOOT_INSTANCE_MASK) - 1;

	switch (bootmode & TAMP_BOOT_DEVICE_MASK) {
	case BOOT_FLASH_SD:
	case BOOT_FLASH_EMMC:
		snprintf(devpart, sizeof(devpart), "%u:a", instance);
		microgea_splash_locations[0].devpart = devpart;
		if (!splash_source_load(microgea_splash_locations,
					ARRAY_SIZE(microgea_splash_locations)))
			return 0;
		break;
	}

	return splash_video_logo_load();
}
#endif

#if CONFIG_IS_ENABLED(OF_BOARD_SETUP)
int ft_board_setup(void *blob, struct bd_info *bd)
{
	int ret;

	if (IS_ENABLED(CONFIG_FDT_SIMPLEFB)) {
		ret = fdt_simplefb_enable_and_mem_rsv(blob);
		if (ret)
			log_warning("cannot hand over the framebuffer (%d)\n",
				    ret);
	}

	return 0;
}
#endif

#if CONFIG_IS_ENABLED(OF_BOARD_FIXUP)
/*
 * The FWU metadata are stored in the boot device, the SD card or the
 * eMMC, so point the "fwu-mdata-store" property to it. The phandle is
 * replaced in place, since the devicetree is already in use.
 */
int board_fix_fdt(void *blob)
{
	u32 bootmode = get_bootmode();
	unsigned int instance = (bootmode & TAMP_BOOT_INSTANCE_MASK) - 1;
	int node, store;
	char alias[8];
	u32 phandle;

	node = fdt_node_offset_by_compatible(blob, -1, "u-boot,fwu-mdata-gpt");
	if (node < 0)
		return 0;

	switch (bootmode & TAMP_BOOT_DEVICE_MASK) {
	case BOOT_FLASH_SD:
	case BOOT_FLASH_EMMC:
		break;
	default:
		return 0;
	}

	snprintf(alias, sizeof(alias), "mmc%u", instance);
	store = fdt_path_offset(blob, alias);
	if (store < 0)
		return store;

	phandle = fdt_get_phandle(blob, store);
	if (!phandle)
		return -ENOENT;

	return fdt_setprop_inplace_u32(blob, node, "fwu-mdata-store", phandle);
}
#endif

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
