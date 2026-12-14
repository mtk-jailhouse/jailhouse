/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * The cells of the Genio 720 EVK (MT8391)
 *
 * Copyright (c) MediaTek Inc., 2026
 *
 * Authors:
 *  Aary Patil <aary.patil@mediatek.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 *
 * What no source confirms is marked GUESS, here and in mt8189.h.
 *
 * Each GENIO_<kind>_CELL("<file>", ...) block builds <file>.cell, whose
 * cell name is <file> without GENIO_BOARD "-" (the build checks it). A
 * block lists what is particular to its cell; genio-evk.h adds what all
 * cells of the kind share and describes the lists. The build reads the file
 * names from the lines that start with GENIO_<kind>_CELL(", so begin each
 * block like that, in the first column.
 *
 * Unlike on the Genio 510 and 700, a cell gets no pin interrupts here: the
 * hypervisor does not mediate this SoC's EINT blocks, and EINT_PINS() does
 * not build.
 *
 * The memory of genio-evk.h, which the hypervisor and the inmates use, is
 * the Genio 510 and 700's. Linux must be kept out of it; this board's device
 * tree reserves nothing there, so an overlay has to.
 *
 * GUESS: SPI 72, the interrupt of the root cell's virtual PCI host. No
 * device tree node uses it.
 */

/* the board's SoC: its header, and the prefix of that header's names */
#include "mt8189.h"
#define GENIO_SOC		MT8189

/*
 * The virtual PCI host's config space is below DRAM, not in the memory that
 * Linux is kept out of as on the Genio 510 and 700. The boot loader of this
 * board writes the device tree's memory node itself, so that memory cannot
 * be cut out of the node, only reserved; and Linux lets no PCI host claim
 * its config space or its memory inside a reserved range.
 */
#define GENIO_MMCONFIG		MT8189_VPCI

#include "genio-evk.h"

/* the root cell's file and name, and the start of the other cells' files */
#define GENIO_BOARD		"genio-720-evk"

/*
 * The cores, by Linux CPU number: 6 Cortex-A55 and 2 Cortex-A78, numbered
 * as on the Genio 700 and with its MPIDR values. The -a78 cell takes the
 * second A78, the -a78-smp cell both.
 */
#define GENIO_CPU_A55_0		0
#define GENIO_CPU_A55_1		1
#define GENIO_CPU_A55_2		2
#define GENIO_CPU_A55_3		3
#define GENIO_CPU_A55_4		4
#define GENIO_CPU_A55_5		5
#define GENIO_CPU_A78_0		6
#define GENIO_CPU_A78_1		7
#define GENIO_BOARD_CPUS						\
	CPUS(GENIO_CPU_A55_0, GENIO_CPU_A55_1, GENIO_CPU_A55_2,		\
	     GENIO_CPU_A55_3, GENIO_CPU_A55_4, GENIO_CPU_A55_5,		\
	     GENIO_CPU_A78_0, GENIO_CPU_A78_1)
/* 8 GiB of DRAM */
#define GENIO_BOARD_DRAM_END	0x240000000

/*
 * GPIO 42 and 85, which Linux's device tree for the board does not use. The
 * EVK has the two pads on pins 18 and 26 of its 40-pin header when its
 * jumpers select the header for them; in the other position each serves the
 * board itself. Set both jumpers to the header before a cell uses the pins.
 */
#define GENIO_720_HEADER_GPIOS						\
	GPIO_PINS(32, 42),						\
	GPIO_PINS(64, 85)

GENIO_ROOT_CELL("genio-720-evk",
	SMC_IDS(MT8189_LINUX_SIP_CALLS));

GENIO_UART_DEMO_CELL("genio-720-evk-uart-demo", CPUS(GENIO_CPU_A55_3));

GENIO_INMATE_CELL("genio-720-evk-zephyr", "zephyr",
	CPUS(GENIO_CPU_A55_3),
	REGIONS(),
	IRQS(),
	NO_PCI,
	SMC_IDS(),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_720_HEADER_GPIOS, WDT()));

GENIO_INMATE_CELL("genio-720-evk-zephyr-a78", "zephyr-a78",
	CPUS(GENIO_CPU_A78_1),
	REGIONS(),
	IRQS(),
	NO_PCI,
	SMC_IDS(),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_720_HEADER_GPIOS, WDT()));

/*
 * Zephyr SMP: the CPUs must be the cpu nodes of mtk-zephyr's
 * boards/mediatek/common/genio-evk-smp.dtsi, MPIDR 0x200 and 0x300 as on
 * the Genio 510 and 700. An SMP image on other CPUs either spins before its
 * console exists (no cpu node for its boot CPU) or panics when CPU_ON is
 * denied. The -a78-smp cell takes both A78s, MPIDR 0x600 and 0x700; its
 * image is the smp variant with an overlay that enables cpu6 and cpu7
 * instead of cpu2 and cpu3.
 */
GENIO_INMATE_CELL("genio-720-evk-zephyr-smp", "zephyr-smp",
	CPUS(GENIO_CPU_A55_2, GENIO_CPU_A55_3),
	REGIONS(),
	IRQS(),
	NO_PCI,
	SMC_IDS(),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_720_HEADER_GPIOS, WDT()));

GENIO_INMATE_CELL("genio-720-evk-zephyr-a78-smp", "zephyr-a78-smp",
	CPUS(GENIO_CPU_A78_0, GENIO_CPU_A78_1),
	REGIONS(),
	IRQS(),
	NO_PCI,
	SMC_IDS(),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_720_HEADER_GPIOS, WDT()));
