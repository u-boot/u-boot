// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2026 NXP
 */

#include <dm.h>
#include <scmi_agent.h>
#include <scmi_agent-uclass.h>
#include <scmi_sensor.h>
#include <asm/unaligned.h>
#include <dm/lists.h>
#include <linux/errno.h>

/*
 * Use one response page, not a buffer for the complete sensor list. A
 * 100-byte payload fits a 128-byte SMT channel including its 28-byte header.
 * Firmware must paginate within this payload limit; it is not a limit on
 * the total number of sensors or a requested descriptor count.
 */
#define SCMI_SENSOR_PAGE_SIZE	100
#define SCMI_SENSOR_DESC_SIZE	28

struct scmi_sensor_priv {
	u32 version;
};

/* Decode status even for a status-only error response. Never inspect fields
 * outside the actual payload, even when the transport buffer is larger.
 */
static int sensor_xfer(struct udevice *dev, u32 command, const void *in,
		       size_t in_size, void *out, size_t capacity,
		       size_t minimum, size_t *actual)
{
	struct scmi_msg msg = {
		.protocol_id = SCMI_PROTOCOL_ID_SENSOR,
		.message_id = command,
		.in_msg = (u8 *)in,
		.in_msg_sz = in_size,
		.out_msg = out,
		.out_msg_sz = capacity,
	};
	int ret;

	ret = devm_scmi_process_msg(dev, &msg);
	if (ret)
		return ret;
	if (msg.out_msg_sz < sizeof(u32) || msg.out_msg_sz > capacity)
		return -EPROTO;
	ret = scmi_to_linux_errno((s32)get_unaligned_le32(out));
	if (ret)
		return ret;
	if (msg.out_msg_sz < minimum)
		return -EPROTO;
	if (actual)
		*actual = msg.out_msg_sz;

	return 0;
}

static bool sensor_is_legacy(struct udevice *dev)
{
	struct scmi_sensor_priv *priv = dev_get_priv(dev);

	return priv->version == 0x10000;
}

int scmi_sensor_get_count(struct udevice *dev, u16 *count)
{
	u8 out[sizeof(struct scmi_sensor_protocol_attrs_out)] = { 0 };
	int ret;

	if (!count)
		return -EINVAL;
	ret = sensor_xfer(dev, SCMI_PROTOCOL_ATTRIBUTES, NULL, 0, out,
			  sizeof(out), sizeof(out), NULL);
	if (!ret)
		*count = get_unaligned_le16(out + 4);

	return ret;
}

static int sensor_decode(struct udevice *dev, const u8 *buf, size_t size,
			 struct scmi_sensor_info *info, size_t *used)
{
	struct scmi_sensor_info desc = { 0 };
	size_t length = SCMI_SENSOR_DESC_SIZE;
	int exponent;

	if (size < length)
		return -EPROTO;
	desc.id = get_unaligned_le32(buf);
	desc.attr_low = get_unaligned_le32(buf + 4);
	desc.attr_high = get_unaligned_le32(buf + 8);
	memcpy(desc.name, buf + 12, SCMI_SENSOR_NAME_LEN);
	desc.type = desc.attr_high & 0xff;
	exponent = (desc.attr_high >> 11) & 0x1f;
	desc.exponent = exponent >= 16 ? exponent - 32 : exponent;
	if (!sensor_is_legacy(dev)) {
		desc.has_axes = !!(desc.attr_high & SCMI_SENSOR_HAS_AXES);
		if (desc.has_axes) {
			desc.num_axes = (desc.attr_high >> 16) & 0x3f;
			if (!desc.num_axes)
				return -EPROTO;
		}
		desc.extended = !!(desc.attr_low & SCMI_SENSOR_EXT_ATTRS);
		if (desc.extended) {
			length += 4;
			if (!desc.has_axes)
				length += 20;
			if (size < length)
				return -EPROTO;
			desc.power = get_unaligned_le32(buf + 28);
			if (!desc.has_axes) {
				desc.resolution = get_unaligned_le32(buf + 32);
				desc.min_range = (s64)get_unaligned_le64(buf + 36);
				desc.max_range = (s64)get_unaligned_le64(buf + 44);
			}
		}
	}
	*info = desc;
	*used = length;

	return 0;
}

/* Validate the whole page before returning metadata to consumers. */
static int sensor_page(struct udevice *dev, u32 index, u16 total, u8 *buf,
		       size_t capacity, u16 *returned, u16 *left,
		       size_t *length)
{
	struct scmi_sensor_description_in in;
	struct scmi_sensor_info info;
	u32 flags, count, remaining;
	size_t offset = 8, used, size;
	int ret;
	u32 i;

	put_unaligned_le32(index, &in.index);
	memset(buf, 0, capacity);
	ret = sensor_xfer(dev, SCMI_SENSOR_DESCRIPTION_GET, &in, sizeof(in),
			  buf, capacity, 8, &size);
	if (ret)
		return ret;
	flags = get_unaligned_le32(buf + 4);
	count = flags & 0xfff;
	remaining = flags >> 16;
	if (!count || index >= total || count > total - index ||
	    remaining != total - index - count)
		return -EPROTO;
	for (i = 0; i < count; i++) {
		ret = sensor_decode(dev, buf + offset, size - offset, &info,
				    &used);
		if (ret)
			return ret;
		offset += used;
	}
	if (offset != size)
		return -EPROTO;
	*returned = count;
	*left = remaining;
	*length = size;

	return 0;
}

int scmi_sensor_get_info(struct udevice *dev, u32 index,
			 struct scmi_sensor_info *info)
{
	struct scmi_sensor_info desc;
	u8 buf[SCMI_SENSOR_PAGE_SIZE];
	u16 total, returned, remaining;
	size_t size, used;
	int ret;

	if (!info)
		return -EINVAL;
	ret = scmi_sensor_get_count(dev, &total);
	if (ret)
		return ret;
	if (index >= total)
		return -ERANGE;
	ret = sensor_page(dev, index, total, buf, sizeof(buf), &returned,
			  &remaining, &size);
	if (!ret)
		ret = sensor_decode(dev, buf + 8, size - 8, &desc, &used);
	if (!ret)
		*info = desc;

	return ret;
}

int scmi_sensor_discover(struct udevice *dev,
			 int (*visit)(const struct scmi_sensor_info *info, void *ctx),
			 void *ctx)
{
	struct scmi_sensor_info info;
	u8 buf[SCMI_SENSOR_PAGE_SIZE];
	u16 total, returned, remaining;
	u32 index = 0;
	size_t size, offset, used;
	int ret, i;

	if (!visit)
		return -EINVAL;
	ret = scmi_sensor_get_count(dev, &total);
	if (ret || !total)
		return ret;
	do {
		ret = sensor_page(dev, index, total, buf, sizeof(buf), &returned,
				  &remaining, &size);
		if (ret)
			return ret;
		offset = 8;
		for (i = 0; i < returned; i++) {
			ret = sensor_decode(dev, buf + offset, size - offset,
					    &info, &used);
			if (ret)
				return ret;
			offset += used;
			ret = visit(&info, ctx);
			if (ret)
				return ret > 0 ? 0 : ret;
		}
		index += returned;
	} while (remaining);

	return 0;
}

int scmi_sensor_read(struct udevice *dev, const struct scmi_sensor_info *info,
		     s64 *value)
{
	struct scmi_sensor_reading_in in = { 0 };
	u8 out[sizeof(struct scmi_sensor_reading_out)] = { 0 };
	size_t size = sensor_is_legacy(dev) ? 12 : sizeof(out);
	int ret;

	if (!info || !value)
		return -EINVAL;
	if (info->has_axes)
		return -EOPNOTSUPP;
	put_unaligned_le32(info->id, &in.id);
	ret = sensor_xfer(dev, SCMI_SENSOR_READING_GET, &in, sizeof(in),
			  out, size, size, NULL);
	if (!ret)
		*value = (s64)get_unaligned_le64(out + 4);

	return ret;
}

int scmi_sensor_config_get(struct udevice *dev, u32 id, u32 *config)
{
	u32 in;
	u8 out[sizeof(struct scmi_sensor_config_out)] = { 0 };
	int ret;

	if (!config)
		return -EINVAL;
	if (sensor_is_legacy(dev))
		return -EOPNOTSUPP;
	put_unaligned_le32(id, &in);
	ret = sensor_xfer(dev, SCMI_SENSOR_CONFIG_GET, &in, sizeof(in),
			  out, sizeof(out), sizeof(out), NULL);
	if (!ret)
		*config = get_unaligned_le32(out + 4);

	return ret;
}

int scmi_sensor_config_set(struct udevice *dev, u32 id, u32 config)
{
	struct scmi_sensor_config_in in;
	u32 out = 0;

	if (sensor_is_legacy(dev))
		return -EOPNOTSUPP;
	put_unaligned_le32(id, &in.id);
	put_unaligned_le32(config, &in.config);
	return sensor_xfer(dev, SCMI_SENSOR_CONFIG_SET, &in, sizeof(in),
			   &out, sizeof(out), sizeof(out), NULL);
}

int scmi_sensor_enable(struct udevice *dev, u32 id)
{
	u32 config;
	int ret;

	if (sensor_is_legacy(dev))
		return 0;
	ret = scmi_sensor_config_get(dev, id, &config);
	if (ret)
		return ret;
	if (config & SCMI_SENSOR_CFG_ENABLE)
		return 0;
	config = (config & SCMI_SENSOR_CFG_TIMESTAMP) | SCMI_SENSOR_CFG_ENABLE;

	return scmi_sensor_config_set(dev, id, config);
}

static int scmi_sensor_bind(struct udevice *dev)
{
	if (IS_ENABLED(CONFIG_SCMI_THERMAL))
		device_bind_driver(dev, "scmi_thermal_zones",
				   "scmi_thermal_zones", NULL);

	return 0;
}

static int scmi_sensor_probe(struct udevice *dev)
{
	struct scmi_sensor_priv *priv = dev_get_priv(dev);
	u8 out[sizeof(struct scmi_protocol_version_out)] = { 0 };
	u32 version;
	int ret;

	ret = devm_scmi_of_get_channel(dev);
	if (ret)
		return ret;
	ret = sensor_xfer(dev, SCMI_PROTOCOL_VERSION, NULL, 0, out,
			  sizeof(out), sizeof(out), NULL);
	if (ret)
		return ret;
	version = get_unaligned_le32(out + 4);
	if (version != 0x10000 && (version >> 16) != 2 &&
	    (version >> 16) != 3)
		return -EPROTONOSUPPORT;
	priv->version = version;

	return 0;
}

U_BOOT_DRIVER(scmi_sensor) = {
	.name = "scmi_sensor",
	.id = UCLASS_NOP,
	.bind = scmi_sensor_bind,
	.probe = scmi_sensor_probe,
	.flags = DM_FLAG_PRE_RELOC,
	.priv_auto = sizeof(struct scmi_sensor_priv),
};

static const struct scmi_proto_match scmi_sensor_match[] = {
	{ .proto_id = SCMI_PROTOCOL_ID_SENSOR },
	{ }
};

U_BOOT_SCMI_PROTO_DRIVER(scmi_sensor, scmi_sensor_match);
