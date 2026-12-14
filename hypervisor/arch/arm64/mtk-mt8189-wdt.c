/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * Copyright (c) 2026 MediaTek
 *
 * MT8189 watchdog: the TOPRGU block and its subsystem resets.
 *
 * Linux drives the block with the driver and the registers of the MT8188's
 * (drivers/watchdog/mtk_wdt.c).
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 */

#include <asm/mtk-common-wdt.h>
#include <jailhouse/unit.h>

static const wdt_config_descr_t mt8189_wdt_config_descr = {
	/* the page; the registers take its first 0x100 bytes */
	.reg_size = 0x1000,
	/*
	 * GUESS: no source names the subsystem resets of this SoC. Every bit
	 * of SWSYSRST below its key counts as one, as MT8189_TOPRGU_SW_RST_MASK
	 * of the cells says: the root cell owns them all, and its writes pass
	 * unchanged.
	 */
	.swsysrst_mask = 0x00ffffff,
};

static int mt8189_wdt_init(void)
{
	return mtk_wdt_init(&mt8189_wdt_config_descr);
}

static void mt8189_wdt_shutdown(void)
{
	mtk_wdt_shutdown();
}

static unsigned int mt8189_wdt_mmio_count_regions(struct cell *cell)
{
	return mtk_wdt_mmio_count_regions(cell);
}

static int mt8189_wdt_cell_init(struct cell *cell)
{
	return mtk_wdt_cell_init(cell);
}

static void mt8189_wdt_cell_exit(struct cell *cell)
{
	mtk_wdt_cell_exit(cell);
}

static void mt8189_wdt_cell_reset(struct cell *cell)
{
	mtk_wdt_cell_reset(cell);
}

DEFINE_UNIT_WITH_CELL_RESET(mt8189_wdt, "mt8189_wdt");
