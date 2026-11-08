// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2026 Tenstorrent
 */

#include <dm.h>
#include <regmap.h>
#include <syscon.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include <asm/smp.h>
#include <asm/syscon.h>
#include <asm/csr.h>
#include <dm/device-internal.h>

#define IMSIC_MMIO_PAGE_SHIFT 12

DECLARE_GLOBAL_DATA_PTR;

int riscv_init_ipi(void)
{
	struct udevice *dev;
	struct uclass *uc;
	const fdt32_t *prop;
	bool mimsic_found = false;
	int size;
	int ret;

	uclass_id_foreach_dev(UCLASS_SYSCON, dev, uc) {
		if (dev_get_driver_data(dev) == RISCV_SYSCON_MIMSIC) {
			/*
			 * Look at interrupts-extended property for each IMSIC node
			 * to check the 2nd entry
			 * M-Mode IMSICs would have IRQ_M_EXT (11), which we want
			 * S-Mode IMSICs would have IRQ_S_EXT (9), which we don't want
			 */
			prop = dev_read_prop(dev, "interrupts-extended", &size);
			if (!prop || size < 2 * sizeof(fdt32_t))
				continue;

			if (fdt32_to_cpu(prop[1]) == IRQ_M_EXT) {
				mimsic_found = true;
				break;
			}
		}
	}

	if (!mimsic_found)
		return -ENODEV;

	ret = device_probe(dev);
	if (ret)
		return ret;

	gd->arch.mimsic = regmap_get_range(syscon_get_regmap(dev), 0);
	if (!gd->arch.mimsic)
		return -ENOENT;

	gd->arch.mimsic_guest_index_bits =
		dev_read_u32_default(dev, "riscv,guest-index-bits", 0);

	return 0;
}

int riscv_send_ipi(int hart)
{
	__smp_store_release(&gd->arch.mimsic_ipi_pending[hart], 1);
	writel(IMSIC_IPI_ID,
	       (void __iomem *)(gd->arch.mimsic +
				(hart << (IMSIC_MMIO_PAGE_SHIFT +
					  gd->arch.mimsic_guest_index_bits))));

	return 0;
}

int riscv_clear_ipi(int hart)
{
	/*
	 * Read and write to mtopei in one instruction to claim the interrupt
	 * Value written to mtopei is ignored.
	 */
	csr_swap(CSR_MTOPEI, 0);
	__smp_store_release(&gd->arch.mimsic_ipi_pending[hart], 0);
	return 0;
}

int riscv_get_ipi(int hart, int *pending)
{
	*pending = __smp_load_acquire(&gd->arch.mimsic_ipi_pending[hart]);
	return 0;
}

static const struct udevice_id riscv_mimsic_ipi_ids[] = {
	{ .compatible = "riscv,imsics", .data = RISCV_SYSCON_MIMSIC },
	{}
};

U_BOOT_DRIVER(riscv_mimsic_ipi) = {
	.name = "riscv_mimsic_ipi",
	.id = UCLASS_SYSCON,
	.of_match = riscv_mimsic_ipi_ids,
	.flags = DM_FLAG_PRE_RELOC,
};
