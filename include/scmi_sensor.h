/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright 2026 NXP
 */
#ifndef _SCMI_SENSOR_H
#define _SCMI_SENSOR_H

#include <linux/types.h>
#include <scmi_protocols.h>

struct udevice;

/* Host-endian metadata. Axis metadata is retained, but axis reads are not
 * implemented. Extended scalar fields are valid only when extended is true
 * and has_axes is false. Names are always NUL terminated.
 */
struct scmi_sensor_info {
	u32 id;
	u32 attr_low;
	u32 attr_high;
	char name[SCMI_SENSOR_NAME_LEN + 1];
	u8 type;
	s8 exponent;
	bool has_axes;
	u8 num_axes;
	bool extended;
	u32 power;
	u32 resolution;
	s64 min_range;
	s64 max_range;
};

/* All interfaces take a probed sensor protocol device, not a thermal child.
 * Return zero or negative errno; output arguments remain untouched on error.
 */
int scmi_sensor_get_count(struct udevice *dev, u16 *count);
int scmi_sensor_get_info(struct udevice *dev, u32 index,
			 struct scmi_sensor_info *info);

/* Walk descriptor pages by index, not sensor ID. Callback metadata is valid
 * only during the call. Callback: 0 continues, positive stops successfully,
 * negative aborts with that errno. Pages are completely validated before any
 * callback. Reuses a 100-byte stack page until the returned remaining count
 * is zero; firmware must paginate within this payload limit. Larger pages
 * fail rather than being truncated. No sensor-count-proportional allocation.
 */
int scmi_sensor_discover(struct udevice *dev,
			 int (*visit)(const struct scmi_sensor_info *info, void *ctx),
			 void *ctx);

/* Synchronous signed scalar reading. Axis-bearing descriptors return
 * -EOPNOTSUPP; timestamps and axis-description/read commands are not exposed.
 */
int scmi_sensor_read(struct udevice *dev, const struct scmi_sensor_info *info,
		     s64 *value);
int scmi_sensor_config_get(struct udevice *dev, u32 id, u32 *config);
int scmi_sensor_config_set(struct udevice *dev, u32 id, u32 config);

/* v1.0 needs no configuration and succeeds without messages. Modern versions
 * propagate get/set errors. Preserve only timestamp enable, enable the sensor,
 * and leave the update interval unchanged (interval field zero).
 */
int scmi_sensor_enable(struct udevice *dev, u32 id);

#endif /* _SCMI_SENSOR_H */
