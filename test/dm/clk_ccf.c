// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2019
 * Lukasz Majewski, DENX Software Engineering, lukma@denx.de
 */

#include <clk.h>
#include <dm.h>
#include <asm/clk.h>
#include <dm/test.h>
#include <dm/uclass.h>
#include <linux/err.h>
#include <test/test.h>
#include <test/ut.h>
#include <sandbox-clk.h>

/* Tests for Common Clock Framework driver */
static int dm_test_clk_ccf(struct unit_test_state *uts)
{
	struct clk *clk, *pclk;
	struct udevice *dev, *test_dev;
	long long rate;
	int ret;
#if CONFIG_IS_ENABLED(CLK_CCF)
	struct clk clk_ccf;
	const char *clkname;
	int clkid, i;
#endif

	/* Get the device using the clk device */
	ut_assertok(uclass_get_device_by_name(UCLASS_CLK, "clk-ccf", &dev));
	ut_assertok(uclass_get_device_by_name(UCLASS_MISC, "clk-test", &test_dev));

	/* Test for clk_get_by_id() */
	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_ECSPI_ROOT), &clk);
	ut_assertok(ret);
	ut_asserteq_str("ecspi_root", clk->dev->name);
	ut_asserteq(CLK_SET_RATE_PARENT, clk->flags);

	/* Test for clk_get_parent_rate() */
	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_ECSPI1), &clk);
	ut_assertok(ret);
	ut_asserteq_str("ecspi1", clk->dev->name);
	ut_asserteq(CLK_SET_RATE_PARENT, clk->flags);

	rate = clk_get_parent_rate(clk);
	ut_asserteq_64(20000000, rate);

	/* test the gate of CCF */
	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_ECSPI0), &clk);
	ut_assertok(ret);
	ut_asserteq_str("ecspi0", clk->dev->name);
	ut_asserteq(CLK_SET_RATE_PARENT, clk->flags);

	rate = clk_get_parent_rate(clk);
	ut_asserteq_64(20000000, rate);

	/* Test the mux of CCF */
	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_USDHC1_SEL), &clk);
	ut_assertok(ret);
	ut_asserteq_str("usdhc1_sel", clk->dev->name);
	ut_asserteq(CLK_SET_RATE_NO_REPARENT, clk->flags);

	rate = clk_get_parent_rate(clk);
	ut_asserteq_64(60000000, rate);

	rate = clk_set_rate(clk, 60000000);
	ut_asserteq_64((u64)-ENOSYS, rate);

	rate = clk_get_rate(clk);
	ut_asserteq_64(60000000, rate);

	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PLL3_80M), &pclk);
	ut_assertok(ret);

	ret = clk_set_parent(clk, pclk);
	ut_assertok(ret);

	rate = clk_get_rate(clk);
	ut_asserteq_64(80000000, rate);

	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_USDHC2_SEL), &clk);
	ut_assertok(ret);
	ut_asserteq_str("usdhc2_sel", clk->dev->name);
	ut_asserteq(CLK_SET_RATE_NO_REPARENT, clk->flags);

	rate = clk_get_parent_rate(clk);
	ut_asserteq_64(80000000, rate);

	pclk = clk_get_parent(clk);
	ut_asserteq_str("pll3_80m", pclk->dev->name);
	ut_asserteq(CLK_SET_RATE_PARENT, pclk->flags);

	rate = clk_set_rate(clk, 80000000);
	ut_asserteq_64((u64)-ENOSYS, rate);

	rate = clk_get_rate(clk);
	ut_asserteq_64(80000000, rate);

	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PLL3_60M), &pclk);
	ut_assertok(ret);

	ret = clk_set_parent(clk, pclk);
	ut_assertok(ret);

	rate = clk_get_rate(clk);
	ut_asserteq_64(60000000, rate);

	/* Test the composite of CCF */
	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_I2C), &clk);
	ut_assertok(ret);
	ut_asserteq_str("i2c", clk->dev->name);
	ut_asserteq(CLK_SET_RATE_UNGATE, clk->flags);

	rate = clk_get_rate(clk);
	ut_asserteq_64(60000000, rate);

	rate = clk_set_rate(clk, 60000000);
	ut_asserteq_64(60000000, rate);

#if CONFIG_IS_ENABLED(CLK_CCF)
	/* Test clk tree enable/disable */

	ret = clk_get_by_index(test_dev, SANDBOX_CLK_TEST_ID_I2C_ROOT, &clk_ccf);
	ut_assertok(ret);
	ut_asserteq_str("clk-ccf", clk_ccf.dev->name);
	ut_asserteq(CLK_ID(clk_ccf.dev, SANDBOX_CLK_I2C_ROOT), clk_ccf.id);

	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_I2C_ROOT), &clk);
	ut_assertok(ret);
	ut_asserteq_str("i2c_root", clk->dev->name);
	ut_asserteq(SANDBOX_CLK_I2C_ROOT, clk_get_id(clk));

	ret = clk_enable(&clk_ccf);
	ut_assertok(ret);

	ret = sandbox_clk_enable_count(clk);
	ut_asserteq(1, ret);

	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_I2C), &pclk);
	ut_assertok(ret);

	ret = sandbox_clk_enable_count(pclk);
	ut_asserteq(1, ret);

	ret = clk_disable(clk);
	ut_assertok(ret);

	ret = sandbox_clk_enable_count(clk);
	ut_asserteq(0, ret);

	ret = sandbox_clk_enable_count(pclk);
	ut_asserteq(0, ret);

	/* Test clock re-parenting. */
	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_USDHC1_SEL), &clk);
	ut_assertok(ret);
	ut_asserteq_str("usdhc1_sel", clk->dev->name);

	pclk = clk_get_parent(clk);
	ut_assertok_ptr(pclk);
	if (!strcmp(pclk->dev->name, "pll3_60m")) {
		clkname = "pll3_80m";
		clkid = SANDBOX_CLK_PLL3_80M;
	} else {
		clkname = "pll3_60m";
		clkid = SANDBOX_CLK_PLL3_60M;
	}

	ret = clk_get_by_id(CLK_ID(dev, clkid), &pclk);
	ut_assertok(ret);
	ret = clk_set_parent(clk, pclk);
	ut_assertok(ret);
	pclk = clk_get_parent(clk);
	ut_assertok_ptr(pclk);
	ut_asserteq_str(clkname, pclk->dev->name);

	/* Test disabling critical clock. */
	ret = clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_I2C_ROOT), &clk);
	ut_assertok(ret);
	ut_asserteq_str("i2c_root", clk->dev->name);

	/* Disable it, if any. */
	ret = sandbox_clk_enable_count(clk);
	for (i = 0; i < ret; i++) {
		ret = clk_disable(clk);
		ut_assertok(ret);
	}

	ret = sandbox_clk_enable_count(clk);
	ut_asserteq(0, ret);

	clk->flags = CLK_IS_CRITICAL;
	ret = clk_enable(clk);
	ut_assertok(ret);

	ret = clk_disable(clk);
	ut_assertok(ret);
	ret = sandbox_clk_enable_count(clk);
	ut_asserteq(1, ret);
	clk->flags &= ~CLK_IS_CRITICAL;

	ret = clk_disable(clk);
	ut_assertok(ret);
	ret = sandbox_clk_enable_count(clk);
	ut_asserteq(0, ret);
#endif

	return 1;
}
DM_TEST(dm_test_clk_ccf, UTF_SCAN_FDT);

#if CONFIG_IS_ENABLED(CLK_CCF)
/* The parents of a critical clock are kept enabled */
static int dm_test_clk_ccf_critical(struct unit_test_state *uts)
{
	struct clk *clk, *pclk, *pll, *sibling;
	struct udevice *dev;

	ut_assertok(uclass_get_device_by_name(UCLASS_CLK, "clk-ccf", &dev));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_AXI), &clk));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PLL3_80M), &pclk));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PLL3), &pll));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_USDHC2_SEL),
				  &sibling));

	ut_asserteq_str("axi", clk->dev->name);
	ut_asserteq(1, sandbox_clk_enable_count(clk));
	ut_asserteq(1, sandbox_clk_enable_count(pclk));
	ut_asserteq(1, sandbox_clk_enable_count(pll));

	/* A sibling going away does not turn the shared parent off */
	ut_asserteq_ptr(pclk, clk_get_parent(sibling));
	ut_assertok(clk_enable(sibling));
	ut_asserteq(2, sandbox_clk_enable_count(pclk));
	ut_assertok(clk_disable(sibling));
	ut_asserteq(1, sandbox_clk_enable_count(pclk));
	ut_asserteq(1, sandbox_clk_enable_count(pll));

	ut_assertok(clk_disable(clk));
	ut_asserteq(1, sandbox_clk_enable_count(clk));
	ut_asserteq(1, sandbox_clk_enable_count(pclk));

	return 0;
}
DM_TEST(dm_test_clk_ccf_critical, UTF_SCAN_FDT);

/* A consumer handle is reparented through its registered clock */
static int dm_test_clk_ccf_set_parent_handle(struct unit_test_state *uts)
{
	struct clk *clk, *p60, *p80;
	struct clk clk_h, p60_h, p80_h;
	struct udevice *dev, *parent;

	ut_assertok(uclass_get_device_by_name(UCLASS_CLK, "clk-ccf", &dev));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_USDHC1_SEL), &clk));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PLL3_60M), &p60));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PLL3_80M), &p80));

	parent = dev_get_parent(dev);
	ut_asserteq_ptr(p60, clk_get_parent(clk));

	clk_h.dev = dev;
	clk_h.id = clk->id;
	p60_h.dev = dev;
	p60_h.id = p60->id;
	p80_h.dev = dev;
	p80_h.id = p80->id;

	ut_assertok(clk_set_parent(&clk_h, &p80_h));
	ut_asserteq_ptr(p80, clk_get_parent(clk));
	ut_asserteq_ptr(parent, dev_get_parent(dev));

	ut_assertok(clk_set_parent(&clk_h, &p60_h));
	ut_asserteq_ptr(p60, clk_get_parent(clk));
	ut_asserteq_ptr(parent, dev_get_parent(dev));

	return 0;
}
DM_TEST(dm_test_clk_ccf_set_parent_handle, UTF_SCAN_FDT);

/* A clock moves its reference from the old parent to the new one */
static int dm_test_clk_ccf_set_parent(struct unit_test_state *uts)
{
	struct clk *clk, *p60, *p80, *bad;
	struct clk clk_h, p60_h, p80_h;
	struct udevice *dev;
	int c60, c80;

	ut_assertok(uclass_get_device_by_name(UCLASS_CLK, "clk-ccf", &dev));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_USDHC1_SEL), &clk));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PLL3_60M), &p60));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PLL3_80M), &p80));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_ECSPI_ROOT), &bad));

	c60 = sandbox_clk_enable_count(p60);
	c80 = sandbox_clk_enable_count(p80);
	ut_asserteq_ptr(p60, clk_get_parent(clk));
	ut_asserteq(0, sandbox_clk_enable_count(clk));
	ut_asserteq(0, sandbox_clk_enable_count(bad));

	/* A disabled clock holds no reference on its parents */
	ut_assertok(clk_set_parent(clk, p80));
	ut_asserteq_ptr(p80, clk_get_parent(clk));
	ut_asserteq(c60, sandbox_clk_enable_count(p60));
	ut_asserteq(c80, sandbox_clk_enable_count(p80));

	ut_asserteq(-EINVAL, clk_set_parent(clk, bad));
	ut_asserteq_ptr(p80, clk_get_parent(clk));
	ut_asserteq(c80, sandbox_clk_enable_count(p80));
	ut_asserteq(0, sandbox_clk_enable_count(bad));

	ut_assertok(clk_set_parent(clk, p60));

	/* An enabled clock holds one */
	ut_assertok(clk_enable(clk));
	ut_asserteq(c60 + 1, sandbox_clk_enable_count(p60));

	ut_assertok(clk_set_parent(clk, p80));
	ut_asserteq_ptr(p80, clk_get_parent(clk));
	ut_asserteq(c60, sandbox_clk_enable_count(p60));
	ut_asserteq(c80 + 1, sandbox_clk_enable_count(p80));

	ut_asserteq(-EINVAL, clk_set_parent(clk, bad));
	ut_asserteq_ptr(p80, clk_get_parent(clk));
	ut_asserteq(c80 + 1, sandbox_clk_enable_count(p80));
	ut_asserteq(0, sandbox_clk_enable_count(bad));

	/* The same through consumer handles */
	clk_h.dev = dev;
	clk_h.id = clk->id;
	p60_h.dev = dev;
	p60_h.id = p60->id;
	p80_h.dev = dev;
	p80_h.id = p80->id;

	ut_assertok(clk_set_parent(&clk_h, &p60_h));
	ut_asserteq_ptr(p60, clk_get_parent(clk));
	ut_asserteq(c60 + 1, sandbox_clk_enable_count(p60));
	ut_asserteq(c80, sandbox_clk_enable_count(p80));

	ut_assertok(clk_set_parent(&clk_h, &p80_h));
	ut_asserteq_ptr(p80, clk_get_parent(clk));
	ut_asserteq(c60, sandbox_clk_enable_count(p60));
	ut_asserteq(c80 + 1, sandbox_clk_enable_count(p80));

	ut_assertok(clk_disable(clk));
	ut_asserteq(c80, sandbox_clk_enable_count(p80));

	return 0;
}
DM_TEST(dm_test_clk_ccf_set_parent, UTF_SCAN_FDT);

/* The parents of a CLK_OPS_PARENT_ENABLE clock run while it is changed */
static int dm_test_clk_ccf_parent_enable(struct unit_test_state *uts)
{
	struct clk *clk, *broken_clk, *g0, *g1, *broken, *p80;
	struct udevice *dev;
	int c80;

	ut_assertok(uclass_get_device_by_name(UCLASS_CLK, "clk-ccf", &dev));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PE_SEL), &clk));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PE_BROKEN_SEL),
				  &broken_clk));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PE_GATE0), &g0));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PE_GATE1), &g1));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PE_BROKEN),
				  &broken));
	ut_assertok(clk_get_by_id(CLK_ID(dev, SANDBOX_CLK_PLL3_80M), &p80));

	c80 = sandbox_clk_enable_count(p80);
	ut_asserteq_ptr(g0, clk_get_parent(clk));
	ut_asserteq_ptr(broken, clk_get_parent(broken_clk));
	ut_asserteq(0, sandbox_clk_enable_count(g0));
	ut_asserteq(0, sandbox_clk_enable_count(g1));

	/* Without the flag the clock can't be changed, its parents are off */
	clk->flags &= ~CLK_OPS_PARENT_ENABLE;
	ut_asserteq(-EIO, clk_set_parent(clk, g1));
	ut_asserteq(-EIO, clk_set_rate(clk, 1000));
	clk->flags |= CLK_OPS_PARENT_ENABLE;

	ut_assertok(clk_set_parent(clk, g1));
	ut_asserteq_ptr(g1, clk_get_parent(clk));
	ut_asserteq(1000, clk_set_rate(clk, 1000));
	ut_asserteq(1000, clk_get_rate(clk));
	ut_asserteq(0, sandbox_clk_enable_count(g0));
	ut_asserteq(0, sandbox_clk_enable_count(g1));

	/* A parent the clock can't select */
	ut_asserteq(-EINVAL, clk_set_parent(clk, p80));
	ut_asserteq_ptr(g1, clk_get_parent(clk));
	ut_asserteq(0, sandbox_clk_enable_count(g1));
	ut_asserteq(c80, sandbox_clk_enable_count(p80));

	/* A new parent which can't be enabled */
	ut_asserteq(-EBUSY, clk_set_parent(clk, broken));
	ut_asserteq_ptr(g1, clk_get_parent(clk));
	ut_asserteq(0, sandbox_clk_enable_count(g1));
	ut_asserteq(0, sandbox_clk_enable_count(broken));

	/* An old parent which can't be enabled */
	ut_asserteq(-EBUSY, clk_set_parent(broken_clk, g0));
	ut_asserteq_ptr(broken, clk_get_parent(broken_clk));
	ut_asserteq(-EBUSY, clk_set_rate(broken_clk, 1000));
	ut_asserteq(0, sandbox_clk_enable_count(g0));
	ut_asserteq(0, sandbox_clk_enable_count(broken));

	/* An enabled clock keeps only the reference on its parent */
	ut_assertok(clk_enable(clk));
	ut_asserteq(1, sandbox_clk_enable_count(g1));

	ut_assertok(clk_set_parent(clk, g0));
	ut_asserteq_ptr(g0, clk_get_parent(clk));
	ut_asserteq(2000, clk_set_rate(clk, 2000));
	ut_asserteq(1, sandbox_clk_enable_count(g0));
	ut_asserteq(0, sandbox_clk_enable_count(g1));

	ut_asserteq(-EINVAL, clk_set_parent(clk, p80));
	ut_asserteq_ptr(g0, clk_get_parent(clk));
	ut_asserteq(1, sandbox_clk_enable_count(g0));
	ut_asserteq(c80, sandbox_clk_enable_count(p80));

	ut_assertok(clk_disable(clk));
	ut_asserteq(0, sandbox_clk_enable_count(g0));

	return 0;
}
DM_TEST(dm_test_clk_ccf_parent_enable, UTF_SCAN_FDT);
#endif
