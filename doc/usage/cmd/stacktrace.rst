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

Only U-Boot proper's relocated main stack is unwound. An early exception,
another stack, or a damaged or missing frame record can limit the trace
to its first address or leave it empty.

Configuration
-------------

The command is available on AArch64 with ``CONFIG_FRAMEPOINTER``
enabled. C code can use ``dump_stack()`` from ``<dump_stack.h>``.
