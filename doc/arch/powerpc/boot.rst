.. SPDX-License-Identifier: GPL-2.0+
.. Copyright (C) 2026, Bradley Morgan <brads@mainlining.org>

Boot images on MPC85xx
======================

There are two boot models and the image layout tells you which one you
are dealing with.

NOR flash
---------

U-Boot is linked for CONFIG_TEXT_BASE and u-boot.bin goes straight to
flash. If the SoC has a boot page (CONFIG_MPC85XX_HAVE_RESET_VECTOR),
the reset vector sits in the top 4K boot page at CFG_RESET_VECTOR_ADDRESS.
That one is board specific, 0xeffffffc for P2041RDB NOR and 0xfffffffc
for its PBL images.

With CONFIG_OF_SEPARATE, binman glues u-boot-dtb.bin together using
arch/powerpc/dts/u-boot.dtsi. For a RAM image without a reset vector,
CONFIG_SYS_MPC85XX_NO_RESETVEC throws .resetvec away and moves .bootpg
up.

RAMBOOT
-------

RAMBOOT means the BootROM loads the image for you. Depending on the
board that is SD, SPI or NAND, and the defconfig name says which:

* P2041RDB_SDCARD_defconfig, P2041RDB_SPIFLASH_defconfig
* T1024RDB_SDCARD_defconfig, T1024RDB_SPIFLASH_defconfig,
  T1024RDB_NAND_defconfig
* T2080RDB_SDCARD_defconfig, T2080RDB_SPIFLASH_defconfig,
  T2080RDB_NAND_defconfig

These select CONFIG_RAMBOOT_PBL and add a PBL wrapper around u-boot.bin
to the build:

* u-boot.pbl, when U-Boot proper is the only stage
* u-boot-with-spl-pbl.bin, when CONFIG_SPL_FSL_PBL is set and an SPL runs
  first

Poking at those images has its own page, see :doc:`/arch/powerpc/pbl`.

NAND
----

Some P1010 and P1020 boards boot from NAND with a TPL in L2 SRAM that
sets up DDR, then an SPL that loads U-Boot proper. That is the
CONFIG_TPL and CONFIG_SPL_INIT_MINIMAL setup in the _NAND defconfigs.

SPL builds in general also produce u-boot-with-spl.bin, which is SPL
plus U-Boot proper padded to CONFIG_SPL_PAD_TO.

SD and SPI, the other way
-------------------------

The BootROM also handles raw SD and SPI images that carry their own boot
sector. Either let CONFIG_FSL_PREPBL_ESDHC_BOOT_SECTOR prepend one for
eSDHC, or use the external boot_format tool. See
doc/README.mpc85xx-sd-spi-boot and doc/README.ramboot-ppc85xx.
