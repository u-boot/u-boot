// SPDX-License-Identifier: GPL-2.0+

#include <asm/global_data.h>
#include <asm/ptrace.h>
#include <asm/sections.h>
#include <dump_stack.h>
#include <linux/compiler.h>
#include <linux/kernel.h>
#include <stdio.h>

DECLARE_GLOBAL_DATA_PTR;

struct frame_record {
	ulong fp;
	ulong lr;
};

static bool print_stack_pc(ulong pc)
{
	ulong start = (ulong)__image_copy_start;

	if (!IS_ALIGNED(pc, 4) || pc < start || pc >= (ulong)__text_end)
		return false;

	printf("  %016lx\n", pc - start + (ulong)CONFIG_VAL(TEXT_BASE));
	return true;
}

static ulong stack_top(void)
{
	if (!gd)
		return 0;

	/* AArch64 SPL sets SP and GD to the same address on both stacks. */
	if (IS_ENABLED(CONFIG_SPL_BUILD))
		return (ulong)gd;

	return gd->flags & GD_FLG_RELOC ? gd->start_addr_sp : 0;
}

static void unwind_stack(ulong sp, ulong fp)
{
	ulong top = stack_top();
	int depth;

	if (!top || sp > top || top - sp > CONFIG_STACK_SIZE)
		return;

	for (depth = 0; fp && depth < 32; depth++) {
		const struct frame_record *frame = (const void *)fp;
		ulong lr;

		if (!IS_ALIGNED(fp, sizeof(ulong)) || fp < sp ||
		    fp > top || top - fp < sizeof(*frame))
			break;

		lr = READ_ONCE(frame->lr);
		/* AArch64 LR points to the instruction after the call. */
		if (lr < 4 || !print_stack_pc(lr - 4))
			break;

		sp = fp + sizeof(*frame);
		fp = READ_ONCE(frame->fp);
	}
}

noinline void dump_stack(void)
{
	const struct frame_record *frame = __builtin_frame_address(0);
	ulong lr = (ulong)__builtin_return_address(0);

	puts("Call trace:\n");
	if (lr >= 4 && print_stack_pc(lr - 4))
		unwind_stack((ulong)(frame + 1), READ_ONCE(frame->fp));
}

void dump_exception_stack(const struct pt_regs *regs)
{
	ulong mode = regs->spsr & (PSR_MODE32_BIT | PSR_MODE_MASK);

	puts("Call trace:\n");
	if (!print_stack_pc(regs->elr))
		return;

	/* Only the SP_ELx vectors save state on the interrupted stack. */
	if (mode == PSR_MODE_EL1h || mode == PSR_MODE_EL2h ||
	    mode == PSR_MODE_EL3h)
		unwind_stack((ulong)(regs + 1), regs->regs[29]);
}
