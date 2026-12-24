.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: zstdwrite (command)

zstdwrite command
=================

Synopsis
--------

::

    zstdwrite <interface> <dev>[.<hwpart>][:<part>|#<name>] <addr> <length>
              [wbuf [offs]]

Description
-----------

The zstdwrite command decompresses a zstd image in memory and writes it to a
block device, or a partition of it, as gzwrite does for gzip. Only the
compressed image has to be in memory: the output goes to the device through
the write buffer, so it may be larger than RAM.

The image may hold more than one zstd frame; they are decoded one after the
other. The decoder window is sized for the first frame, up to 1 GiB, so a
later frame that needs a larger one may fail; a window that malloc() cannot
hold comes from memory that is free in LMB. zstdwrite reserves the image in
LMB first, so that the window does not land on it, and refuses an image in
RAM that it cannot reserve; one outside RAM, such as in flash, is used as it
is. zstdwrite pads the last partial block with zeroes. It fails when the
image stops before the end of its last frame, when a checksum that the image
carries does not match, and when the output does not fit in the target; what
was written before the error stays. Ctrl-C stops it between two pieces of
64 KiB of input, which may decompress to much more.

interface, dev, hwpart, part, name
    the target, given as for wget -o (see :doc:`wget`): without a partition
    the whole device (or hardware partition), also when the device has a
    partition table; with a partition number (hex) or name, that partition.

addr
    address (hex) of the image in memory

length
    size (hex) of the image in bytes

wbuf
    size (hex) of the write buffer, a multiple of the block size; 100000
    (1 MiB) by default

offs
    byte offset (hex) into the target where the output starts, a multiple
    of the block size; 0 by default

Example
-------

::

    => wget ${loadaddr} http://192.168.1.65/disk.img.zst
    => zstdwrite mmc 0 ${loadaddr} ${filesize}
    => zstdwrite mmc 0#rootfs ${loadaddr} ${filesize} 400000
    => zstdwrite mmc 0 ${loadaddr} ${filesize} 100000 8000

The second form writes into the partition named "rootfs" with a 4 MiB write
buffer; the third writes 32 KiB into the device.

Configuration
-------------

The command is available if CONFIG_CMD_ZSTDWRITE=y.

Return value
------------

The return value $? is 0 (true) on success and 1 (false) on failure.
