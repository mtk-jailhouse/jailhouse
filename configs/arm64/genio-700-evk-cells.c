/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * The cells of the Genio 700 EVK (MT8390)
 *
 * Copyright (c) MediaTek Inc., 2025-2026
 *
 * Authors:
 *  Felix Freimann <felix.freimann@mediatek.com>
 *  Andrew Perepech <andrew.perepech@mediatek.com>
 *  Aary Patil <aary.patil@mediatek.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 *
 * Each GENIO_<kind>_CELL("<file>", ...) block builds <file>.cell, whose
 * cell name is <file> without GENIO_BOARD "-" (the build checks it). A
 * block lists what is particular to its cell: CPUs, further memory regions
 * such as shared devices, interrupts, virtual PCI devices, SiP calls, and
 * the pins and clock gates it owns; genio-evk.h adds what all cells of the
 * kind share and describes the lists. The build reads the file names from
 * the lines that start with GENIO_<kind>_CELL(", so begin each block like
 * that, in the first column.
 *
 * To adapt a cell, edit its lists and rebuild; its file name stays. For
 * example, to give a Zephyr cell GPIO 0 and 1 instead of 38 and 40,
 * replace GENIO_HEADER_PINS with EINT_PINS(0, 0, 1) and GPIO_PINS(0, 0, 1);
 * keep GENIO_UART1_RESOURCES, the pins and the clock gate of the console.
 * To share a device with a cell, add its MMIO to REGIONS() and its
 * interrupt to IRQS(). The build checks CPUs, pins and interrupts;
 * "jailhouse config check" checks the cells against each other.
 */

/* the board's SoC: its header, and the prefix of that header's names */
#include "mt8188.h"
#define GENIO_SOC		MT8188

#include "genio-evk.h"

/* the root cell's file and name, and the start of the other cells' files */
#define GENIO_BOARD		"genio-700-evk"

/*
 * The cores, by Linux CPU number: 6 Cortex-A55 and 2 Cortex-A78. The
 * -a78 cells take the second A78, the -a78-smp cells both.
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

GENIO_ROOT_CELL("genio-700-evk",
	SMC_IDS(MT8188_LINUX_SIP_CALLS));

GENIO_UART_DEMO_CELL("genio-700-evk-uart-demo", CPUS(GENIO_CPU_A55_3));

GENIO_INMATE_CELL("genio-700-evk-zephyr", "zephyr",
	CPUS(GENIO_CPU_A55_3),
	REGIONS(),
	IRQS(),
	NO_PCI,
	SMC_IDS(),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_HEADER_PINS, WDT()));

GENIO_INMATE_CELL("genio-700-evk-zephyr-a78", "zephyr-a78",
	CPUS(GENIO_CPU_A78_1),
	REGIONS(),
	IRQS(),
	NO_PCI,
	SMC_IDS(),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_HEADER_PINS, WDT()));

/*
 * Zephyr SMP (-smp, -afe-smp): the CPUs must be the cpu nodes of
 * mtk-zephyr's boards/mediatek/common/genio-evk-smp.dtsi. An SMP image on
 * other CPUs either spins before its console exists (no cpu node for its
 * boot CPU) or panics when CPU_ON is denied. The -a78-smp cells take both
 * A78s, MPIDR 0x600 and 0x700 on both boards; their images are the smp
 * variant with an overlay that enables cpu6 and cpu7 instead of cpu2 and
 * cpu3.
 */
GENIO_INMATE_CELL("genio-700-evk-zephyr-smp", "zephyr-smp",
	CPUS(GENIO_CPU_A55_2, GENIO_CPU_A55_3),
	REGIONS(),
	IRQS(),
	NO_PCI,
	SMC_IDS(),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_HEADER_PINS, WDT()));

GENIO_INMATE_CELL("genio-700-evk-zephyr-a78-smp", "zephyr-a78-smp",
	CPUS(GENIO_CPU_A78_0, GENIO_CPU_A78_1),
	REGIONS(),
	IRQS(),
	NO_PCI,
	SMC_IDS(),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_HEADER_PINS, WDT()));

GENIO_INMATE_CELL("genio-700-evk-zephyr-afe", "zephyr-afe",
	CPUS(GENIO_CPU_A55_3),
	REGIONS(GENIO_AFE_REGIONS),
	IRQS(),
	NO_PCI,
	SMC_IDS(MT8188_SIP_AUDIO_CONTROL),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_HEADER_PINS,
		  GENIO_ETDM_PINS, WDT(MT8188_TOPRGU_AUDIO_SW_RST)));

GENIO_INMATE_CELL("genio-700-evk-zephyr-afe-a78", "zephyr-afe-a78",
	CPUS(GENIO_CPU_A78_1),
	REGIONS(GENIO_AFE_REGIONS),
	IRQS(),
	NO_PCI,
	SMC_IDS(MT8188_SIP_AUDIO_CONTROL),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_HEADER_PINS,
		  GENIO_ETDM_PINS, WDT(MT8188_TOPRGU_AUDIO_SW_RST)));

GENIO_INMATE_CELL("genio-700-evk-zephyr-afe-smp", "zephyr-afe-smp",
	CPUS(GENIO_CPU_A55_2, GENIO_CPU_A55_3),
	REGIONS(GENIO_AFE_REGIONS),
	IRQS(),
	NO_PCI,
	SMC_IDS(MT8188_SIP_AUDIO_CONTROL),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_HEADER_PINS,
		  GENIO_ETDM_PINS, WDT(MT8188_TOPRGU_AUDIO_SW_RST)));

GENIO_INMATE_CELL("genio-700-evk-zephyr-afe-a78-smp", "zephyr-afe-a78-smp",
	CPUS(GENIO_CPU_A78_0, GENIO_CPU_A78_1),
	REGIONS(GENIO_AFE_REGIONS),
	IRQS(),
	NO_PCI,
	SMC_IDS(MT8188_SIP_AUDIO_CONTROL),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_HEADER_PINS,
		  GENIO_ETDM_PINS, WDT(MT8188_TOPRGU_AUDIO_SW_RST)));

GENIO_INMATE_CELL("genio-700-evk-zephyr-rpmsg", "zephyr-rpmsg",
	CPUS(GENIO_CPU_A55_3),
	REGIONS(GENIO_RPMSG_REGIONS),
	IRQS(),
	PCI(GENIO_INMATE_VPCI_SPI, GENIO_IVSHMEM_DEVICE(1, 0)),
	SMC_IDS(),
	RESOURCES(GENIO_UART1_RESOURCES, GENIO_HEADER_PINS, WDT()));
