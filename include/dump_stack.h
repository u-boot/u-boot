/* SPDX-License-Identifier: GPL-2.0+ */
#ifndef __DUMP_STACK_H
#define __DUMP_STACK_H

#include <linux/kconfig.h>

#if defined(CONFIG_ARM64) && !defined(CONFIG_XPL_BUILD) && CONFIG_IS_ENABLED(FRAMEPOINTER)
/**
 * dump_stack() - Print the current U-Boot call trace
 */
void dump_stack(void);
#else
static inline void dump_stack(void)
{
}
#endif

#endif
