.. SPDX-License-Identifier: GPL-2.0-only

OSM iMX93 Module
================

- SoM: https://www.toradex.com/computer-on-modules/osm-arm-family/nxp-imx93
- Carrier board: https://www.toradex.com/products/carrier-board/osm-development-board

Quick Start
-----------

- Get and Build the ARM Trusted firmware
- Get the DDR firmware
- Get ahab-container.img
- Build U-Boot
- Flash to eMMC

Get and Build the ARM Trusted firmware
--------------------------------------

Note: srctree is U-Boot source directory
Get ATF from: https://github.com/nxp-imx/imx-atf/
branch: lf_v2.14

.. code-block:: console

   $ export CROSS_COMPILE="aarch64-linux-gnu-"
   $ unset LDFLAGS
   $ make PLAT=imx93 bl31
   $ cp build/imx93/release/bl31.bin $(srctree)

Get the DDR firmware
--------------------

.. code-block:: console

   $ wget https://www.nxp.com/lgfiles/NMG/MAD/YOCTO/firmware-imx-8.32-1991416.bin
   $ chmod +x firmware-imx-8.32-1991416.bin
   $ ./firmware-imx-8.32-1991416.bin
   $ cp firmware-imx-8.32-1991416/firmware/ddr/synopsys/lpddr4*.bin $(srctree)

Get ahab-container.img
----------------------

.. code-block:: console

   $ wget https://www.nxp.com/lgfiles/NMG/MAD/YOCTO/firmware-ele-imx-2.0.6-c0b284c.bin
   $ chmod +x firmware-ele-imx-2.0.6-c0b284c.bin
   $ ./firmware-ele-imx-2.0.6-c0b284c.bin
   $ cp firmware-ele-imx-2.0.6-c0b284c/mx93a1-ahab-container.img $(srctree)

Build U-Boot
------------

.. code-block:: console

   $ export CROSS_COMPILE="aarch64-linux-gnu-"
   $ make toradex-osm-imx93_defconfig
   $ make

Flash to eMMC
-------------

.. code-block:: console

    > tftpboot ${loadaddr} flash.bin
    > run update_uboot
