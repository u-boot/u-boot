// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2026 NXP
 */

#include <dm.h>
#include <limits.h>
#include <dm/device-internal.h>
#include <dm/device_compat.h>
#include <dm/read.h>
#include <thermal.h>
#include <scmi_sensor.h>
#include <linux/errno.h>
#include <linux/math64.h>

struct scmi_thermal_plat {
	u32 id;
};

struct scmi_thermal_priv {
	struct scmi_sensor_info sensor;
	bool found;
};

static int scmi_thermal_sensor_id(ofnode zone, ofnode provider, u32 *id)
{
	struct ofnode_phandle_args args;
	int len, ret;

	/* Exactly one phandle and one ID; reject partial trailing cells too. */
	if (!ofnode_get_property(zone, "thermal-sensors", &len))
		return -ENOENT;
	if (len != 2 * sizeof(u32))
		return -EINVAL;

	ret = ofnode_parse_phandle_with_args(zone, "thermal-sensors",
					     "#thermal-sensor-cells", 0, 0, &args);
	if (ret)
		return ret;
	if (!ofnode_equal(args.node, provider) || args.args_count != 1)
		return -EINVAL;
	*id = args.args[0];

	return 0;
}

static int scmi_thermal_of_to_plat(struct udevice *dev)
{
	struct scmi_thermal_plat *plat = dev_get_plat(dev);

	return scmi_thermal_sensor_id(dev_ofnode(dev), dev_ofnode(dev->parent),
				      &plat->id);
}

/* Convert using unsigned magnitude, including S64_MIN. This avoids signed
 * overflow and gives truncation toward zero for negative division.
 */
static int scmi_thermal_convert(s64 value, int exponent, int *temp)
{
	bool negative = value < 0;
	u64 magnitude = negative ? 0ULL - (u64)value : (u64)value;
	u64 limit = negative ? (u64)INT_MAX + 1 : INT_MAX;
	u64 divisor = 1;
	int scale;

	if (!temp || exponent < -16 || exponent > 15)
		return -EINVAL;
	scale = exponent + 3;
	if (scale >= 0) {
		while (scale--) {
			if (magnitude > div64_u64(limit, 10))
				return -ERANGE;
			magnitude *= 10;
		}
	} else {
		while (scale++)
			divisor *= 10;
		magnitude = div64_u64(magnitude, divisor);
	}
	if (magnitude > limit)
		return -ERANGE;
	if (negative && magnitude == (u64)INT_MAX + 1)
		*temp = INT_MIN;
	else
		*temp = negative ? -(int)magnitude : (int)magnitude;

	return 0;
}

static int scmi_thermal_get_temp(struct udevice *dev, int *temp)
{
	struct scmi_thermal_priv *priv = dev_get_priv(dev);
	s64 value;
	int ret;

	if (!temp)
		return -EINVAL;
	ret = scmi_sensor_read(dev->parent, &priv->sensor, &value);
	if (ret)
		return ret;

	return scmi_thermal_convert(value, priv->sensor.exponent, temp);
}

static int scmi_thermal_find(const struct scmi_sensor_info *info, void *ctx)
{
	struct scmi_thermal_priv *priv = ctx;

	if (info->id != priv->sensor.id)
		return 0;
	if (info->has_axes || info->type != SCMI_SENSOR_TYPE_CELSIUS)
		return -ENODEV;
	priv->sensor = *info;
	priv->found = true;

	return 1;
}

static int scmi_thermal_probe(struct udevice *dev)
{
	struct scmi_thermal_plat *plat = dev_get_plat(dev);
	struct scmi_thermal_priv *priv = dev_get_priv(dev);
	int ret;

	priv->sensor.id = plat->id;
	priv->found = false;
	ret = scmi_sensor_discover(dev->parent, scmi_thermal_find, priv);
	if (ret)
		return ret;
	if (!priv->found)
		return -ENODEV;

	return scmi_sensor_enable(dev->parent, priv->sensor.id);
}

static const struct dm_thermal_ops scmi_thermal_ops = {
	.get_temp = scmi_thermal_get_temp,
};

U_BOOT_DRIVER(scmi_thermal) = {
	.name = "scmi_thermal",
	.id = UCLASS_THERMAL,
	.ops = &scmi_thermal_ops,
	.probe = scmi_thermal_probe,
	.of_to_plat = scmi_thermal_of_to_plat,
	.flags = DM_FLAG_PRE_RELOC,
	.plat_auto = sizeof(struct scmi_thermal_plat),
	.priv_auto = sizeof(struct scmi_thermal_priv),
};

static int scmi_thermal_zones_bind(struct udevice *dev)
{
	ofnode provider = dev_ofnode(dev->parent);
	ofnode zones = ofnode_path("/thermal-zones");
	ofnode zone;
	int ret;

	if (!ofnode_valid(zones) || !ofnode_is_enabled(zones))
		return 0;
	ofnode_for_each_subnode(zone, zones) {
		if (!ofnode_is_enabled(zone))
			continue;
		/* Ignore zones belonging to another thermal provider. */
		if (!ofnode_equal(ofnode_parse_phandle(zone, "thermal-sensors", 0),
				  provider))
			continue;
		ret = device_bind_with_driver_data(dev->parent,
						   DM_DRIVER_GET(scmi_thermal),
						   ofnode_get_name(zone), 0, zone,
						   NULL);
		/* Keep the protocol and other zones usable if one bind fails. */
		if (ret)
			dev_err(dev, "Error binding thermal zone %s: %d\n",
				ofnode_get_name(zone), ret);
	}

	return 0;
}

U_BOOT_DRIVER(scmi_thermal_zones) = {
	.name = "scmi_thermal_zones",
	.id = UCLASS_NOP,
	.bind = scmi_thermal_zones_bind,
	.flags = DM_FLAG_PRE_RELOC,
};
