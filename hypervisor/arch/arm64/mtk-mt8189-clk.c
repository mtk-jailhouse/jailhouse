/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * Copyright (c) 2026 MediaTek
 *
 * MT8189 clock gates: the three gate groups of pericfg_ao, shared between the
 * root cell and the other cells by gate.
 *
 * The registers are those of Linux's bus clock driver for the SoC,
 * drivers/clk/mediatek/clk-mt8189-bus.c (Linux 6.6 of MediaTek): for each
 * group a status register, in which a set bit is a closed gate, a register
 * that sets its bits and one that clears them.
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 */

#include <asm/mtk-common-clk.h>
#include <jailhouse/control.h>
#include <jailhouse/unit.h>

#define PERI_CG_0		0x10
#define PERI_CG_2_CLR		0x38

/* the start of pericfg_ao that is mediated: MT8189_PERI_CG_SIZE of the cells */
#define PERI_CG_SIZE		0x400

#define CG(group, type)							\
	ACCESS_DESCR_WITH_IDX(group, group, type, ACCESS_ONE_BIT)

/*
 * One entry per register from PERI_CG_0 to PERI_CG_2_CLR: its group, and what
 * a cell may do with its own gates there. A cell only reads the status
 * registers: Linux's driver does no more, and no source says what a write to
 * them does on this SoC.
 */
static const access_descr_t clk_access_descr[] = {
	/* 0x10: status 0 */	CG(0, ACCESS_RO),
	/* 0x14: status 1 */	CG(1, ACCESS_RO),
	/* 0x18: status 2 */	CG(2, ACCESS_RO),
	/* 0x1c */		ACCESS_DESCR_EMPTY,
	/* 0x20 */		ACCESS_DESCR_EMPTY,
	/* 0x24: set 0 */	CG(0, ACCESS_WO),
	/* 0x28: clear 0 */	CG(0, ACCESS_WO),
	/* 0x2c: set 1 */	CG(1, ACCESS_WO),
	/* 0x30: clear 1 */	CG(1, ACCESS_WO),
	/* 0x34: set 2 */	CG(2, ACCESS_WO),
	/* 0x38: clear 2 */	CG(2, ACCESS_WO),
};

static const access_descr_map_t clk_access_descr_map[] = {
	{
		.reg_start = PERI_CG_0,
		.reg_end = PERI_CG_2_CLR + sizeof(u32),
		.access_descr = clk_access_descr,
	},
};

/* The gates of the register's group that the accessing cell owns. */
static u32 addr_to_bitmap(struct mmio_access *mmio,
			  access_descr_t access_descr)
{
	u32 group = get_access_dist_idx(access_descr);
	struct cell *cell = this_cell();

	if (get_access_num_of_bits(access_descr) != ACCESS_ONE_BIT ||
	    group >= ARRAY_SIZE(cell->arch.clk_bitmap))
		return 0;

	return cell->arch.clk_bitmap[group];
}

static const clk_config_descr_t mt8189_clk_config_descr = {
	.addr_to_bitmap = addr_to_bitmap,
	.access_descr_map = clk_access_descr_map,
	.access_descr_map_size = ARRAY_SIZE(clk_access_descr_map),
	.reg_size = PERI_CG_SIZE,
};

static int mt8189_clk_init(void)
{
	return mtk_clk_init(&mt8189_clk_config_descr);
}

static void mt8189_clk_shutdown(void)
{
	mtk_clk_shutdown();
}

static unsigned int mt8189_clk_mmio_count_regions(struct cell *cell)
{
	return mtk_clk_mmio_count_regions(cell);
}

static int mt8189_clk_cell_init(struct cell *cell)
{
	return mtk_clk_cell_init(cell);
}

static void mt8189_clk_cell_exit(struct cell *cell)
{
	mtk_clk_cell_exit(cell);
}

DEFINE_UNIT(mt8189_clk, "mt8189_clk");
