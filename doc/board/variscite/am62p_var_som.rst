.. SPDX-License-Identifier: GPL-2.0+

am62p_var_som
=============

U-Boot for the Variscite VAR-SOM-AM62P mounted on the Symphony carrier.

Quick Start
-----------

- Get and Build OP-TEE
- Get and Build the ARM Trusted firmware
- Build U-Boot
- Boot

Get and Build OP-TEE
--------------------

.. code-block:: console

   $ git clone https://github.com/OP-TEE/optee_os.git
   $ cd optee_os

Then build OPTEE:

.. code-block:: console

   $ export CROSS_COMPILE="$CROSS_COMPILE_32"
   $ export CROSS_COMPILE64="$CROSS_COMPILE_64"
   $ make PLATFORM=k3-am62x CFG_WITH_SOFTWARE_PRNG=y

Export the path to the TEE:

.. code-block:: console

   $ export OPTEE_TEE="$PWD/out/arm-plat-k3/core/tee-raw.bin"

Get and Build the ARM Trusted firmware
--------------------------------------

.. code-block:: console

    $ git clone https://git.trustedfirmware.org/TF-A/trusted-firmware-a.git
    $ cd trusted-firmware-a

Then build the TF-A:

.. code-block:: console

   $ export CROSS_COMPILE64="$CROSS_COMPILE_64"
   $ export ARCH=aarch64 PLAT=k3 SPD=opteed
   $ make TARGET_BOARD="lite"

Export the path to the BL31:

.. code-block:: console

   $ export TFA_BL31="$PWD/build/k3/$TFA_BOARD/release/bl31.bin"

Clone Texas Instruments Linux Firmware
--------------------------------------

.. code-block:: console

    $ git clone https://github.com/TexasInstruments/ti-linux-firmware

Export the path to this repository:

.. code-block:: console

    $ export LINUX_FW_DIR="$PWD/ti-linux-firmware"

Build U-Boot
------------

- Build for the R5:

  .. code-block:: console

     $ export CROSS_COMPILE="$CROSS_COMPILE_32"
     $ make am62px_var_som_symphony_r5_defconfig
     $ make BINMAN_INDIRS="$LINUX_FW_DIR"

- Build for the A53:

  .. code-block:: console

     $ export CROSS_COMPILE="$CROSS_COMPILE_64"
     $ make am62px_var_som_symphony_a53_defconfig
     $ make BINMAN_INDIRS="$LINUX_FW_DIR" BL31="$TFA_BL31" TEE="$OPTEE_TEE"

Mount the SDCard and copy the output files onto the first partition (which
should be a FAT partition):

.. code-block:: bash

   $ cp tiboot3.bin u-boot.img tispl.bin /path/to/first/partition

Boot
----

Set Boot switch to SD boot.
