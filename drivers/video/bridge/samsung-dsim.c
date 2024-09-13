// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2024 Amarula Solutions
 * Copyright 2019 NXP
 *
 */

#include <clk.h>
#include <dm.h>
#include <dm/device_compat.h>
#include <dsi_host.h>
#include <mipi_dsi.h>
#include <panel.h>
#include <video.h>
#include <video_bridge.h>
#include <video_link.h>
#include <asm/io.h>
#include <asm/arch/gpio.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <linux/iopoll.h>
#include <linux/err.h>
#include <power/regulator.h>
#include "samsung-dsim.h"

struct samsung_dsim_priv {
	struct mipi_dsi_device device;
	void __iomem *base;
	struct udevice *panel;
	struct udevice *dsi_host;
};

static int samsung_dsim_attach(struct udevice *dev)
{
	struct samsung_dsim_priv *priv = dev_get_priv(dev);
	struct mipi_dsi_device *device = &priv->device;
	struct mipi_dsi_panel_plat *mplat;
	struct display_timing timings;
	int ret;

	priv->panel = video_link_get_next_device(dev);
	if (!priv->panel || device_get_uclass_id(priv->panel) != UCLASS_PANEL) {
		dev_err(dev, "get panel device error\n");
		return -ENODEV;
	}

	mplat = dev_get_plat(priv->panel);
	mplat->device = &priv->device;

	ret = video_link_get_display_timings(&timings);
	if (ret) {
		dev_err(dev, "decode display timing error %d\n", ret);
		return ret;
	}

	ret = uclass_get_device(UCLASS_DSI_HOST, 0, &priv->dsi_host);
	if (ret) {
		dev_err(dev, "No video dsi host detected %d\n", ret);
		return ret;
	}

	/* allow to use the compatible */
	device->dev = dev;
	ret = dsi_host_init(priv->dsi_host, device, &timings, 4,
			    NULL);
	if (ret) {
		dev_err(dev, "failed to initialize mipi dsi host\n");
		return ret;
	}

	return 0;
}

static int samsung_dsim_set_backlight(struct udevice *dev, int percent)
{
	struct samsung_dsim_priv *priv = dev_get_priv(dev);
	int ret;

	ret = panel_enable_backlight(priv->panel);
	if (ret) {
		dev_err(dev, "panel %s enable backlight error %d\n",
			priv->panel->name, ret);
		return ret;
	}

	ret = dsi_host_enable(priv->dsi_host);
	if (ret) {
		dev_err(dev, "failed to enable mipi dsi host\n");
		return ret;
	}

	return 0;
}

static int samsung_dsim_bind(struct udevice *dev)
{
	int ret;

	/* The DSI host shares the DSIM node with the bridge */
	ret = device_bind_driver_to_node(dev, "samsung_dsi", "dsihost",
					 dev_ofnode(dev), NULL);
	if (ret)
		return ret;

	return dm_scan_fdt_dev(dev);
}

static int samsung_dsim_probe(struct udevice *dev)
{
	struct samsung_dsim_priv *priv = dev_get_priv(dev);
	struct mipi_dsi_device *device = &priv->device;

	device->dev = dev;

	return 0;
}

static int samsung_dsim_remove(struct udevice *dev)
{
	struct samsung_dsim_priv *priv = dev_get_priv(dev);
	int ret;

	if (priv->panel)
		device_remove(priv->panel, DM_REMOVE_NORMAL);

	ret = dsi_host_disable(priv->dsi_host);
	if (ret) {
		dev_err(dev, "failed to enable mipi dsi host\n");
		return ret;
	}

	return 0;
}

static int samsung_dsim_check_timing(struct udevice *dev, struct display_timing *timings)
{
	timings->flags &= ~DISPLAY_FLAGS_DE_HIGH;
	return 0;
}

struct video_bridge_ops samsung_dsim_ops = {
	.attach = samsung_dsim_attach,
	.set_backlight = samsung_dsim_set_backlight,
	.check_timing = samsung_dsim_check_timing,
};

static const struct udevice_id samsung_dsim_ids[] = {
	{ .compatible = "fsl,imx8mm-mipi-dsim", .data = DSIM_TYPE_IMX8MM },
	{ .compatible = "fsl,imx8mn-mipi-dsim", .data = DSIM_TYPE_IMX8MM },
	{ }
};

U_BOOT_DRIVER(samsung_dsim) = {
	.name				= "samsung_dsim",
	.id				= UCLASS_VIDEO_BRIDGE,
	.of_match			= samsung_dsim_ids,
	.bind				= samsung_dsim_bind,
	.remove				= samsung_dsim_remove,
	.probe				= samsung_dsim_probe,
	.ops				= &samsung_dsim_ops,
#if IS_ENABLED(CONFIG_VIDEO_DT_SIMPLEFB)
	.flags				= DM_FLAG_LEAVE_PD_ON,
#endif
	.priv_auto		= sizeof(struct samsung_dsim_priv),
};
