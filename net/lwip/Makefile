ccflags-y += -I$(srctree)/lib/lwip/lwip/src/include -I$(srctree)/lib/lwip/u-boot

obj-$(CONFIG_$(PHASE_)DM_ETH) += net-lwip.o
ifdef CONFIG_XPL_BUILD
obj-$(CONFIG_$(PHASE_)NET_LWIP) += dhcp.o tftp.o
else
ifneq ($(filter y,$(CONFIG_CMD_BOOTP) $(CONFIG_CMD_DHCP)),)
obj-y += dhcp.o
endif

obj-$(CONFIG_DNS) += dns.o
obj-$(CONFIG_$(PHASE_)CMD_CDP) += cdp.o
obj-$(CONFIG_CMD_DHCP6) += dhcp6.o
obj-$(CONFIG_PROT_ICMP_LWIP) += icmp_unreach.o
obj-$(CONFIG_CMD_NFS) += nfs.o
obj-$(CONFIG_$(PHASE_)CMD_RARP) += rarp.o
obj-$(CONFIG_CMD_TFTPBOOT) += tftp.o
obj-$(CONFIG_WGET) += wget.o
obj-$(CONFIG_CMD_WOL) += wol.o
obj-$(CONFIG_$(PHASE_)UDP_FUNCTION_FASTBOOT) += fastboot_udp.o
obj-$(CONFIG_$(PHASE_)TCP_FUNCTION_FASTBOOT) += fastboot_tcp.o

ifeq (y,$(CONFIG_WGET_BUILTIN_CACERT))
$(obj)/builtin_cacert.c: $(CONFIG_WGET_BUILTIN_CACERT_PATH:"%"=%) FORCE
	$(call if_changed,bin2c,builtin_cacert)
obj-y += builtin_cacert.o
endif
endif # !CONFIG_XPL_BUILD
