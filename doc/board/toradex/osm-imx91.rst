.. SPDX-License-Identifier: GPL-2.0-only

OSM iMX91 Module
================

- SoM: https://www.toradex.com/computer-on-modules/osm-arm-family/nxp-imx91
- Carrier board: https://www.toradex.com/products/carrier-board/osm-development-board

Quick Start
-----------

- Get and Build the ARM Trusted firmware
- Get the DDR firmware
- Get ahab-container.img
- Build U-Boot
- Flash to eMMC
- Boot

Get and Build the ARM Trusted firmware
--------------------------------------

Note: srctree is U-Boot source directory
Get ATF from: https://github.com/nxp-imx/imx-atf/
branch: lf_v2.14

.. code-block:: console

   $ export CROSS_COMPILE="aarch64-linux-gnu-"
   $ unset LDFLAGS
   $ make PLAT=imx91 bl31
   $ cp build/imx91/release/bl31.bin $(srctree)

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
   $ cp firmware-ele-imx-2.0.6-c0b284c/mx91a0-ahab-container.img $(srctree)

Build U-Boot
------------

.. code-block:: console

   $ export CROSS_COMPILE="aarch64-linux-gnu-"
   $ make toradex-osm-imx91_defconfig
   $ make

Flash to eMMC
-------------

.. code-block:: console

    > tftpboot ${loadaddr} flash.bin
    > run update_uboot

Boot
----

Boot sequence is:

* SPL ---> ATF (TF-A) ---> U-Boot proper

Output:

.. code-block:: console

    U-Boot SPL 2027.01-rc3-00354-g9f9109a83957 (Dec 21 2026 - 10:55:07 -0300)
    DDR: 2400MTS
    WDT:   Started watchdog@42490000 with servicing every 1000ms (40s timeout)
    Trying to boot from BOOTROM
    Boot Stage: Primary boot
    Find img info 0x?, size -2013265920
    Download 972800, Total size 973824
    NOTICE:  TRDC init done
    NOTICE:  BL31: v2.14.1(release):android-17.0.0_1.2.0
    NOTICE:  BL31: Built : 10:48:42, Dec 21 2026


    U-Boot 2027.01-rc3-00354-g9f9109a83957 (Dec 21 2026 - 10:55:07 -0300)

    Reset Status: POR

    CPU:   NXP i.MX91(31) Rev1.1 A55 at 1400 MHz
    CPU:   Industrial temperature grade (-40C to 105C) - invalid sensor data
    DRAM:  2 GiB
    Core:  233 devices, 26 uclasses, devicetree: separate
    WDT:   Started watchdog@42490000 with servicing every 1000ms (40s timeout)
    MMC:   FSL_SDHC: 0, FSL_SDHC: 1, FSL_SDHC: 2
    Reading from MMC(0)... Loading Environment from MMC... OK
    In:    serial@44380000
    Out:   serial@44380000
    Err:   serial@44380000
    Model: Toradex OSM iMX91 on OSM Development Board
    Toradex SoM: 0220 V1.0A (02201000)
    Serial#: 08994758

    BuildInfo:
      - ELE firmware version 2.0.6-2449fe9d

    Net:   Get shared mii bus on ethernet@42890000
    eth1: ethernet@42890000, eth0: ethernet@428a0000 [PRIME]
    Hit any key to stop autoboot: 0
    OSM iMX91 #
