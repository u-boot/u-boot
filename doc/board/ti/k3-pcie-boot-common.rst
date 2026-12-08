.. SPDX-License-Identifier: GPL-2.0-only OR MIT
.. sectionauthor:: Aksh Garg <a-garg7@ti.com>

PCIe Boot Procedure
^^^^^^^^^^^^^^^^^^^

The following steps describe the process of booting the EVM over PCIe:

1. Compile the sample host program (provided after this section):

   .. prompt:: bash

      gcc -o pcie_boot_util pcie_boot_util.c

2. Power on the EVM (endpoint) after configuring boot mode switches for PCIe Boot.

3. Copy the compiled sample host program (pcie_boot_util) and the bootloader
   images to the Root Complex. Check PCIe enumeration on Root Complex to ensure
   that the EVM shows up as the PCIe Endpoint:

   .. prompt:: bash

      lspci

   The endpoint will appear as a RAM device or with multiple functions.

4. Copy ``tiboot3.bin`` to BAR1 of Physical Function Zero of the endpoint:

   .. prompt:: bash

      tiboot3_bar_address="0x$(lspci -D -nnvv | awk '/^[0-9a-fA-F]{4}:/ {bdf=$1; ram=($0 ~ /RAM memory/ || $0 ~ /Memory controller/)} ram && /Region [1]+:/ {print bdf, $0}' | cut -d ' ' -f 6)"
      sudo ./pcie_boot_util <platform> ${tiboot3_bar_address} tiboot3.bin

   .. note::

      After step 4, if the following message appears on the UART terminal of
      the endpoint EVM, perform step 4 again to resend ``tiboot3.bin``:

      .. prompt:: text

         Please resend tiboot3.bin in case of UART/DFU boot
         resetting ...

5. After ``tiboot3.bin`` is processed, the PCIe link will go down briefly.
   Remove the PCIe device and rescan the bus:

   .. prompt:: bash

      echo 1 > /sys/bus/pci/devices/0000\:01\:00.0/remove
      echo 1 > /sys/bus/pci/devices/0000\:00\:00.0/rescan
      lspci

   .. note::

      When the Root-Complex enumerates the PCIe Endpoint after a 'remove-rescan'
      sequence, it is possible that the 'BAR' appears 'disabled'. If so, writing
      to the BAR via the 'pcie_boot_util' to transfer the bootloader image will
      have no effect. In such cases, run 'setpci -s 0000:01:00.0 COMMAND=0x02'
      on the Root-Complex after enumeration (with appropriate
      DOMAIN:BUS:DEVICE.FUNCTION corresponding to the Endpoint) to enable the BAR.

6. Copy ``tispl.bin`` to BAR0 of Physical Function Zero of the endpoint:

   .. prompt:: bash

      tispl_bar_address="0x$(lspci -D -nnvv | awk '/^[0-9a-fA-F]{4}:/ {bdf=$1; ram=($0 ~ /RAM memory/ || $0 ~ /Memory controller/)} ram && /Region [0]+:/ {print bdf, $0}' | head -n1 | cut -d ' ' -f 6)"
      sudo ./pcie_boot_util <platform> ${tispl_bar_address} tispl.bin

7. After ``tispl.bin`` is processed, the PCIe link will go down again. Remove
   and rescan the PCIe device:

   .. prompt:: bash

      echo 1 > /sys/bus/pci/devices/0000\:01\:00.0/remove
      echo 1 > /sys/bus/pci/devices/0000\:00\:00.0/rescan

8. Copy ``u-boot.img`` to BAR0 of Physical Function Zero of the endpoint:

   .. prompt:: bash

      uboot_bar_address="0x$(lspci -D -nnvv | awk '/^[0-9a-fA-F]{4}:/ {bdf=$1; ram=($0 ~ /RAM memory/ || $0 ~ /Memory controller/)} ram && /Region [0]+:/ {print bdf, $0}' | head -n1 | cut -d ' ' -f 6)"
      sudo ./pcie_boot_util <platform> ${uboot_bar_address} u-boot.img

9. After ``u-boot.img`` is successfully loaded, the boot process is complete
   and endpoint should boot till U-Boot prompt.

.. note::

   During the boot process, "PCIe LINK DOWN" messages might appear in kernel
   logs. This is expected as the endpoint resets and re-initializes the PCIe
   link after processing each boot stage.

Sample Host Program
^^^^^^^^^^^^^^^^^^^

The following C program can be used on the Root Complex to copy bootloader
images to the endpoint:

.. code-block:: c

   #include <stdio.h>
   #include <stdlib.h>
   #include <fcntl.h>
   #include <sys/mman.h>
   #include <unistd.h>
   #include <string.h>

   #define MAP_SIZE 0x400000

   /*
    * platform: Target platform
    * bootloader_file: Path to the bootloader image (tiboot3.bin, tispl.bin and u-boot.img)
    * bootloader_mem: Memory allocated in RAM for reading the bootloader image file
    * bar_address: Address of BAR to which bootloader image will be written
    * bar_map_base: Mapping of the BAR Base Address for the program
    * load_address: Address in SRAM/DDR where bootloader is being transferred
    * transfer_completion_offset: Offset in BAR region to write to notify completion of transfer
    * magic_word: Magic word to notify completion of tiboot3.bin transfer to Boot ROM
    * use_magic_word: Flag to indicate if Magic Word has to be written
    * fd_mem: File descriptor for opening /dev/mem
    * fptr: File pointer for bootloader image in filesystem
    * file_size: Size of bootloader image
    * i: Iterator used during bootloader image transfer
    */
   int main(int argc, char *argv[])
   {
      off_t bar_address, load_address, transfer_completion_offset;
      const char *platform, *bootloader_file;
      unsigned char *bootloader_mem;
      int fd_mem, i, use_magic_word;
      unsigned int magic_word;
      void *bar_map_base;
      long file_size;
      FILE *fptr;

      if (argc != 4) {
          printf("Usage: %s <platform> <bar_address> <bootloader_file>\n", argv[0]);
          printf("platform: am64x or j784s4\n");
          return 0;
      }

      platform = argv[1];
      bar_address = strtoul(argv[2], NULL, 16);
      bootloader_file = argv[3];

      printf("Platform: %s\n", platform);
      printf("Bootloader File: %s\n", bootloader_file);
      printf("BAR Address: 0x%lx\n", bar_address);

      if (!strcmp(bootloader_file, "tiboot3.bin")) {
          if (!strcmp(platform, "j784s4")) {
              transfer_completion_offset = 0xF3FE0;
              load_address = 0x41C00000;
              magic_word = 0xB17CEAD9;
              use_magic_word = 1;
          } else if (!strcmp(platform, "am64x")) {
              transfer_completion_offset = 0x1BCFE0;
              load_address = 0x70000000;
              use_magic_word = 0;
          } else {
              printf("Unsupported platform: %s\n", platform);
              return 0;
          }
      } else {
          transfer_completion_offset = MAP_SIZE - 0x4;
          load_address = 0xDEADBEEF;
          use_magic_word = 0;
      }

      fd_mem = open("/dev/mem", O_RDWR | O_SYNC);
      if (fd_mem == -1) {
          printf("failed to open /dev/mem\n");
          return -1;
      }

      bar_map_base = mmap(0, MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd_mem, bar_address);
      if (bar_map_base == (void *)-1) {
          printf("failed to map BAR\n");
          return -1;
      }

      fptr = fopen(bootloader_file, "rb");
      if (!fptr) {
          printf("failed to read bootloader file\n");
          return -1;
      }

      fseek(fptr, 0, SEEK_END);
      file_size = ftell(fptr);
      rewind(fptr);

      bootloader_mem = (unsigned char *)malloc(sizeof(char) * file_size);
      if (!bootloader_mem) {
          printf("failed to allocate local memory for bootloader file\n");
          return -1;
      }

      if (fread(bootloader_mem, 1, file_size, fptr) != file_size) {
          printf("failed to read bootloader file into local memory\n");
          return -1;
      }

      for (i = 0; i < file_size; i++) {
          *((char *)(bar_map_base) + i) = bootloader_mem[i];
      }

      *(unsigned int *)(bar_map_base + transfer_completion_offset) = (unsigned int)(load_address);

      if (use_magic_word) {
          *(unsigned int *)(bar_map_base + transfer_completion_offset + 4) = magic_word;
          printf("Magic word written for Boot ROM\n");
      }

      printf("Transferred %s to Endpoint\n", bootloader_file);
      return 0;
   }

This program copies the boot image to the PCIe endpoint's memory region and
writes the necessary control word to signal image transfer completion.
