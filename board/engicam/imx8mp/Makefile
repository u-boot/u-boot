#
# Copyright (C) 2020 Amarula Solutions(India)
#
# SPDX-License-Identifier:      GPL-2.0+
#

obj-y += icore_mx8mp.o

ifdef CONFIG_XPL_BUILD
obj-y += spl.o
obj-$(CONFIG_IMX8MP_ICORE_MX8MP_1GB_LPDDR4) += lpddr4_1gb_timing.o
obj-$(CONFIG_IMX8MP_ICORE_MX8MP_2GB_LPDDR4) += lpddr4_timing.o
endif
