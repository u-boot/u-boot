.. SPDX-License-Identifier: GPL-2.0-or-later

Google Tensor G5
================

Overview
--------

This document describes how to build and run U-Boot on boards based on the
Google Tensor G5 SoC, referred to in code as LGA, including Pixel 10
(Frankel), Pixel 10 Pro (Blazer), and Pixel 10 Pro XL (Mustang).

U-Boot runs as the BL33 payload loaded at ``0xbe000000``. The initial port
configures the MMU mapping and DRAM bounds, disables the APC watchdog left
running by earlier boot stages, and enables the serial console.

Supported Features
------------------

- Serial console via NS16550 UART
- PSCI system reset

Building
--------

Set up an AArch64 cross-compiler and build ``google_lga_defconfig``:

.. code-block:: bash

   export CROSS_COMPILE=aarch64-linux-gnu-
   make google_lga_defconfig
   make

The resulting ``u-boot.bin`` uses ``google/lga-frankel`` from
``dts/upstream/src/arm64/google/`` as the default device tree. To build for
another board, set ``CONFIG_DEFAULT_DEVICE_TREE`` to ``google/lga-blazer`` or
``google/lga-mustang``.
