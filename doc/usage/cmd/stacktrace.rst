.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: stacktrace (command)

stacktrace command
==================

Synopsis
--------

::

    stacktrace

Description
-----------

The ``stacktrace`` command prints the current U-Boot call trace, nearest
caller first. With AArch64 stack traces enabled, exception handlers also
print a trace starting at the faulting instruction. The subsequent
addresses are call sites.

The addresses are shown as linked, even after U-Boot has relocated.
Use the matching, unstripped ``u-boot`` ELF to decode them, for example::

    aarch64-linux-gnu-addr2line -f -i -e u-boot 0x0000000000012340

In U-Boot proper, only the relocated main stack is unwound. An exception
before the stack or console is ready, another stack, or a damaged or
missing frame record can limit or prevent the trace.

Configuration
-------------

The command is available on AArch64 with ``CONFIG_FRAMEPOINTER``
enabled. C code can use ``dump_stack()`` from ``<dump_stack.h>``.

``CONFIG_SPL_FRAMEPOINTER`` enables ``dump_stack()`` and exception
traces independently in AArch64 SPL, with no shell command. It requires
SPL serial support and ``CONFIG_ARMV8_SPL_EXCEPTION_VECTORS``. SPL can
unwind its initial stack and the stack used after optional relocation.
Decode these addresses with ``spl/u-boot-spl``, not the U-Boot proper ELF::

    aarch64-linux-gnu-addr2line -f -i -e spl/u-boot-spl 0x2049a000
