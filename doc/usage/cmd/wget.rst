.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: wget (command)

wget command
============

Synopsis
--------

::

    wget [address] [host:]path
    wget [address] url                  # lwIP only
    wget cacert none|optional|required  # lwIP only
    wget cacert <address> <size>        # lwIP only
    wget -o <interface> <dev>[.<hwpart>][:<part>|#<name>]
         [-s offs] [-b wbuf] [-d format] url  # lwIP only
    wget -d format [address] url        # lwIP only


Description
-----------

The wget command is used to download a file from an HTTP(S) server.
In order to use HTTPS you will need to compile wget with lwIP support.

Legacy syntax
~~~~~~~~~~~~~

The legacy syntax is supported by the legacy network stack (CONFIG_NET_LEGACY=y)
as well as by the lwIP base network stack (CONFIG_NET_LWIP=y). It supports HTTP
only.

By default the destination port is 80 and the source port is pseudo-random.
The environment variable *httpdstp* can be used to set the destination port
with either network stack.

address
    memory address for the data downloaded

host
    IP address (or host name if `CONFIG_DNS` is enabled) of the HTTP
    server, defaults to the value of environment variable *serverip*.

path
    path of the file to be downloaded.

New syntax (lwIP only)
~~~~~~~~~~~~~~~~~~~~~~

In addition to the syntax described above, wget accepts URLs if the network
stack is lwIP.

address
    memory address for the data downloaded

url
    HTTP or HTTPS URL, that is: http[s]://<host>[:<port>]/<path>.

The cacert (stands for 'Certification Authority certificates') subcommand is
used to provide root certificates for the purpose of HTTPS authentication. It
also allows to enable or disable authentication.

wget cacert <address> <size>

address
    memory address of the root certificates in X509 DER format

size
    the size of the root certificates

wget cacert none|optional|required

none
    certificate verification is disabled. HTTPS is used without any server
    authentication (unsafe)
optional
    certificate verification is enabled provided root certificates have been
    provided via wget cacert <addr> <size> or wget cacert builtin. Otherwise
    HTTPS is used without any server authentication (unsafe).
required
    certificate verification is mandatory. If no root certificates have been
    configured, HTTPS transfers will fail.

Writing to a block device (lwIP only)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

With -o, wget writes the file to a block device while it arrives instead of
loading it into memory, so a disk image larger than RAM can be written. wget
pads the last partial block with zeroes. A file whose Content-Length exceeds
the target area is refused before anything is written; one sent without a
length fails only when it reaches the end of the area, if it does not fit.
Without a length, a connection that closes early looks like the end of the
file: wget keeps what arrived and succeeds. A transfer that ends before its
Content-Length fails, and so does one that goes past it, before the data past
it is written. When the server answers with a status other than 200, or with
a Transfer-Encoding such as chunked, which wget does not decode, wget writes
nothing. A transfer that fails halfway leaves on the device what arrived,
except the last write buffer; a failed write may leave part of the buffer it
was writing. On success wget sets the filesize variable to the number of
bytes written and deletes fileaddr. Each option may be given once.

\-o <interface> <dev>[.<hwpart>][:<part>|#<name>]
    the target. Without a partition the target is the whole device (or the
    hardware partition), also when the device has a partition table; :0
    names it too. With a partition number (hex, as in other commands) or
    name the target is that partition. A ':' without a number and ':auto'
    are refused, and so are an empty device number and an empty name, so
    that U-Boot does not pick the device or the partition to write. A
    hardware partition that the device does not have is refused: one
    above 7 on MMC, one other than 0 elsewhere.

\-s offs
    byte offset (hex) into the target, a multiple of the block size; 0 by
    default.

\-b wbuf
    size (hex) of the write buffer, a multiple of the block size; 100000
    (1 MiB) by default. A larger buffer gives fewer, longer writes.

-s and -b need -o; a download into memory goes to the address given.

Decompressing while downloading (lwIP only)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

With -d, wget decompresses the file as it arrives and writes out only the
result, to the block device that -o names or else into memory. The
compressed file is never kept: with -o neither it nor the output has to fit
in RAM, and in memory only the output has to.

\-d format
    format of the file: none, gz or zstd. gz takes one or more gzip members
    and zstd one or more zstd frames, one after the other. none writes the
    file as it is. A format that the build cannot decode is refused.

Output stops with an error where it would not fit: at the end of the target
area of -o, or in memory where it reaches memory that LMB does not let a
download take, such as U-Boot itself, or the end of RAM. It may take memory
that a previous download used. A file that stops before the end of its last
member or frame
fails, and so does one whose checksum does not match, where the file carries
one; what was written before the error stays.
With -o, the length of a compressed file does not bound its output, so such
a file is not refused before the download begins.

On success wget sets filesize to the number of bytes written; in memory it
sets fileaddr to the address, and with -o it deletes fileaddr. A file
decompressed into memory is not an EFI boot source: boot it with
"bootefi <address>:<size>". zstd needs a window as large as the first frame
asks for, up to 1 GiB; one that malloc() cannot hold comes from memory that
is free in LMB. A later frame that needs a larger window may fail.

Writing a compressed disk image to an eMMC, and a gzip file into memory:

::

   => wget -d zstd -o mmc 0 http://192.168.1.65/disk.img.zst
   => wget -d gz ${loadaddr} http://192.168.1.65/Image.gz


Examples
--------

Example with the legacy network stack
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

In the example the following steps are executed:

* setup client network address
* download a file from the HTTP server

::

    => env set autoload no
    => dhcp
    BOOTP broadcast 1
    *** Unhandled DHCP Option in OFFER/ACK: 23
    *** Unhandled DHCP Option in OFFER/ACK: 23
    DHCP client bound to address 192.168.1.105 (210 ms)
    => wget ${loadaddr} 192.168.1.254:/index.html
    HTTP/1.0 302 Found
    Packets received 4, Transfer Successful

Example with lwIP
~~~~~~~~~~~~~~~~~

In the example the following steps are executed:

* setup client network address
* download a file from the HTTPS server

::

   => dhcp
   DHCP client bound to address 10.0.2.15 (3 ms)
   => wget https://download.rockylinux.org/pub/rocky/9/isos/aarch64/Rocky-9.4-aarch64-minimal.iso
   ##########################################################################
   ##########################################################################
   ##########################################################################
   [...]
   1694892032 bytes transferred in 492181 ms (3.3 MiB/s)
   Bytes transferred = 1694892032 (65060000 hex)

Here is an example showing how to configure built-in root certificates as
well as providing some at run time. In this example it is assumed that
CONFIG_WGET_BUILTIN_CACERT_PATH=DigiCertTLSRSA4096RootG5.crt downloaded from
https://cacerts.digicert.com/DigiCertTLSRSA4096RootG5.crt.

::

   # Make sure IP is configured
   => dhcp
   # When built-in certificates are configured, authentication is mandatory
   # (i.e., "wget cacert required"). Use a test server...
   => wget https://digicert-tls-rsa4096-root-g5.chain-demos.digicert.com/
   1864 bytes transferred in 1 ms (1.8 MiB/s)
   Bytes transferred = 1864 (748 hex)
   # Another server not signed against Digicert will fail
   => wget https://www.google.com/

   HTTP client error 4
   Certificate verification failed
   # Disable authentication to allow the command to proceed anyways
   => wget cacert none
   => wget https://www.google.com/
   WARNING: no CA certificates, HTTPS connections not authenticated
   16683 bytes transferred in 15 ms (1.1 MiB/s)
   Bytes transferred = 16683 (412b hex)
   # Force verification but unregister the CA certificates
   => wget cacert required
   => wget cacert 0 0
   # Unsurprisingly, download fails
   => wget https://digicert-tls-rsa4096-root-g5.chain-demos.digicert.com/
   Error: cacert authentication mode is 'required' but no CA certificates given
   # Get the same certificates as above from the network
   => wget cacert none
   => wget https://cacerts.digicert.com/DigiCertTLSRSA4096RootG5.crt
   WARNING: no CA certificates, HTTPS connections not authenticated
   1386 bytes transferred in 1 ms (1.3 MiB/s)
   Bytes transferred = 1386 (56a hex)
   # Register them and force authentication
   => wget cacert $fileaddr $filesize
   => wget cacert required
   # Authentication is operational again
   => wget https://digicert-tls-rsa4096-root-g5.chain-demos.digicert.com/
   1864 bytes transferred in 1 ms (1.8 MiB/s)
   Bytes transferred = 1864 (748 hex)
   # The builtin certificates can be restored at any time
   => wget cacert builtin

Each form of the target, on an eMMC with a GPT that holds the partitions
"boot" and "rootfs":

::

   => wget ${loadaddr} http://192.168.1.65/disk.img     # into memory: no -o
   => wget -o mmc 0 http://192.168.1.65/disk.img        # the whole device
   => wget -o mmc 0:0 http://192.168.1.65/disk.img      # the same
   => wget -o mmc 0 -s 8000 http://192.168.1.65/idbloader.img
                                         # 32 KiB in, where a Rockchip SoC
                                         # looks for its boot loader
   => wget -o mmc 0:1 http://192.168.1.65/boot.img      # partition 1
   => wget -o mmc 0#rootfs http://192.168.1.65/root.img # partition "rootfs"
   => wget -o mmc 0#rootfs -s 400000 http://192.168.1.65/part.img
                                         # 4 MiB into "rootfs"
   => wget -o mmc 0.1 http://192.168.1.65/u-boot.bin    # boot0
   => wget -o mmc 0.2 -s 40000 http://192.168.1.65/env.bin
                                         # 256 KiB into boot1
   => wget -o mmc 0.0:1 http://192.168.1.65/boot.img    # partition 1 of the
                                         # user area, the same as 0:1
   => wget -o mmc 0 -b 400000 http://192.168.1.65/disk.img
                                         # with a 4 MiB write buffer
   => wget cacert none
   => wget -o mmc 0 https://example.com/disk.img        # HTTPS, the server
                                         # not authenticated

Writing into a partition, and two targets that wget refuses:

::

   => wget -o mmc 0#rootfs -s 400000 http://10.0.2.2:8099/small.bin
   ##################################################
   3000000 bytes transferred in 5282 ms (553.7 KiB/s)
   Bytes transferred = 3000000 (2dc6c0 hex)
   3000000 bytes written
   => wget -o mmc 0: http://10.0.2.2:8099/boot.bin
   sink: no partition number in mmc 0:
   => wget -o mmc 0#boot http://10.0.2.2:8099/big.bin
   wget: 12582912 bytes do not fit in 8388608 bytes

Writing a disk image to the SD card of a ROCK Pi 4A with a 4 MiB write
buffer:

::

   => dhcp
   => wget -o mmc 1 -b 400000 http://192.168.1.65/ub-test/armbian.img
   ##################################################
   1862270976 bytes transferred in 197525 ms (9 MiB/s)
   Bytes transferred = 1862270976 (6f000000 hex)
   1862270976 bytes written

Configuration
-------------

The command is only available if CONFIG_CMD_WGET=y.
To enable lwIP support set CONFIG_NET_LWIP=y. In this case, root certificates
support can be enabled via CONFIG_WGET_BUILTIN_CACERT=y
CONFIG_WGET_BUILTIN_CACERT_PATH=<some path> (for built-in certificates) and/or
CONFIG_WGET_CACERT=y (for the wget cacert command). CONFIG_WGET_STREAM=y adds
the -o, -s, -b and -d options; CONFIG_STREAM_SINK_GZIP=y and
CONFIG_STREAM_SINK_ZSTD=y let -d decode gz and zstd, and -d into memory needs
CONFIG_LMB=y.

TCP Selective Acknowledgments in the legacy network stack can be enabled via
CONFIG_PROT_TCP_SACK=y. This will improve the download speed. Selective
Acknowledgments are enabled by default with lwIP.
