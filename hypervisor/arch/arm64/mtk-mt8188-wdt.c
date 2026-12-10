/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * Copyright (c) 2026 MediaTek
 *
 * MT8188 watchdog: the TOPRGU block and its subsystem resets.
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 */

#include <asm/mtk-common-wdt.h>
#include <asm/smccc.h>
#include <jailhouse/unit.h>

/*
 * MediaTek's audio control call. An audio cell's driver makes it once, with
 * the DOMAIN_SIDEBANDS operation, and a cell gets only that operation. The
 * watchdog unit already holds the audio cells' other grant to the audio
 * subsystem, its reset.
 */
#define MT8188_SIP_AUDIO_CONTROL	0xc2000517
#define MT8188_AUDIO_DOMAIN_SIDEBANDS	7

static const wdt_config_descr_t mt8188_wdt_config_descr = {
	/* the page; the registers take its first 0x100 bytes */
	.reg_size = 0x1000,
	/* 24 subsystem resets, MT8188_TOPRGU_SW_RST_NUM */
	.swsysrst_mask = 0x00ffffff,
};

static int mt8188_wdt_init(void)
{
	int err;

	err = sip_register_x1_filter(MT8188_SIP_AUDIO_CONTROL,
				     MT8188_AUDIO_DOMAIN_SIDEBANDS);
	if (err)
		return err;

	return mtk_wdt_init(&mt8188_wdt_config_descr);
}

static void mt8188_wdt_shutdown(void)
{
	mtk_wdt_shutdown();
}

static unsigned int mt8188_wdt_mmio_count_regions(struct cell *cell)
{
	return mtk_wdt_mmio_count_regions(cell);
}

static int mt8188_wdt_cell_init(struct cell *cell)
{
	return mtk_wdt_cell_init(cell);
}

static void mt8188_wdt_cell_exit(struct cell *cell)
{
	mtk_wdt_cell_exit(cell);
}

static void mt8188_wdt_cell_reset(struct cell *cell)
{
	mtk_wdt_cell_reset(cell);
}

DEFINE_UNIT_WITH_CELL_RESET(mt8188_wdt, "mt8188_wdt");
