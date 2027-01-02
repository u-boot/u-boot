// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <dump_stack.h>

static int do_stacktrace(struct cmd_tbl *cmdtp, int flag, int argc,
			 char *const argv[])
{
	dump_stack();

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD(stacktrace, 1, 1, do_stacktrace, "print the current call trace", "");
