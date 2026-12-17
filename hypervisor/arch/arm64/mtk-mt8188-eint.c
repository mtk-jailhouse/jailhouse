/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * Copyright (c) 2025 MediaTek
 *
 * The EINT unit of the MT8188: the engine (mtk-common-eint.c) with the
 * interrupt of the SoC's EINT block.
 *
 * Authors:
 *   Felix Freimann <felix.freimann@mediatek.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 */

#include <asm/mtk-common-eint.h>
#include <jailhouse/unit.h>


#define EINT_IRQ_ID  267        /* SPI interrupt for EINT's. */


static int mt8188_eint_cell_init (struct cell*  cell)
{
    return (mtk_eint_cell_init (cell));
}

static void mt8188_eint_cell_exit (struct cell*  cell)
{
    mtk_eint_cell_exit (cell);
}

static void mt8188_eint_cell_reset (struct cell*  cell)
{
    mtk_eint_cell_reset (cell);
}

static unsigned int mt8188_eint_mmio_count_regions (struct cell*  cell)
{
    return (mtk_eint_mmio_count_regions (cell));
}

static int mt8188_eint_init (void)
{
    return (mtk_eint_init (&mtk_eint_generic_layout, EINT_IRQ_ID));
}

static void mt8188_eint_shutdown (void)
{
    mtk_eint_shutdown ();
}

DEFINE_UNIT_WITH_CELL_RESET (mt8188_eint, "mt8188_eint");
