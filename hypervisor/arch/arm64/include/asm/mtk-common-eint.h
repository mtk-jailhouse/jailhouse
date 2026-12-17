/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * Copyright (c) 2026 MediaTek
 *
 * Common MediaTek macro's and definitions.
 *
 * Authors:
 *   Felix Freimann <felix.freimann@mediatek.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 */

#include <asm/mtk-common.h>
#include <jailhouse/cell.h>
#include <jailhouse/mmio.h>


/* The EINT blocks that the root cell's entries may name. */
#define MTK_EINT_MAX_BLOCKS  8

/* The register layout of an EINT block. */
typedef struct
{
    const access_descr_map_t*  access_descr_map;
    const irq_descr_map_t*     irq_status_map;

    size_t  access_descr_map_size;
    size_t  irq_status_map_size;

    size_t  reg_size;

    /* MASK_SET registers, one bit per EINT, for EINTs changing owner. */
    u32  mask_set_reg;

    /* The first words of the registers that a cell's held EINTs need. */
    u32  sta_reg;
    u32  ack_reg;
    u32  mask_reg;
    u32  mask_clr_reg;
    u32  sens_reg;
}   eint_layout_t;

/* The layout of the MediaTek SoCs' EINT blocks (Linux: the generic set). */
extern const eint_layout_t mtk_eint_generic_layout;


extern int mtk_eint_cell_init (struct cell*  cell);
extern void mtk_eint_cell_exit (struct cell*  cell);
extern void mtk_eint_cell_reset (struct cell*  cell);

extern unsigned int mtk_eint_mmio_count_regions (struct cell*  cell);

extern int mtk_eint_init (const eint_layout_t*  eint_config_descr,
                          u16                   eint_irq_id);
extern void mtk_eint_shutdown (void);
