/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * MT8189 (MT8371, MT8391): addresses and interrupts of the SoC, and the
 * memory map of MediaTek's board support package for it
 *
 * Copyright (c) MediaTek Inc., 2026
 *
 * Authors:
 *  Aary Patil <aary.patil@mediatek.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 *
 * Interrupts are GIC interrupt IDs (SPI number + 32).
 *
 * The values are those of MediaTek's Linux 6.6 for the Genio 720 EVK
 * (mt8189.dtsi, mt8391-genio-720-evk.dts and the bus clock driver); a value
 * that no such source gives is marked GUESS.
 */

#ifndef _MT8189_H
#define _MT8189_H

/* GICv3, at the MT8188's addresses, with 16 redistributor frames */
#define MT8189_GICD			0x0c000000
#define MT8189_GICR			0x0c040000
#define MT8189_GICR_SIZE		0x00200000
#define MT8189_GIC_MAINTENANCE_IRQ	25

/* 8250-compatible UARTs, register spacing 4, each in a page of its own */
#define MT8189_UART0			0x11001000
#define MT8189_UART1			0x11002000
#define MT8189_UART_SIZE		0x1000
#define MT8189_UART1_IRQ		(398 + 32)
#define MT8189_UART1_CLK_GATE		1

/*
 * Register blocks shared between cells and mediated by the hypervisor: the
 * clock gates at the start of pericfg_ao, GPIO and the watchdog (TOPRGU).
 * The pin configuration (IOCFG) blocks of the GPIO controller are not
 * mediated: the root cell maps them.
 */
#define MT8189_PERICFG_AO		0x11036000
#define MT8189_PERICFG_AO_SIZE		0x1000
#define MT8189_PERI_CG			MT8189_PERICFG_AO
#define MT8189_PERI_CG_SIZE		0x400
#define MT8189_PERI_CG0_CLR		(MT8189_PERI_CG + 0x28)
#define MT8189_GPIO			0x10005000
#define MT8189_TOPRGU			0x1c00a000
/*
 * GUESS: its subsystem resets (SWSYSRST). No source names them for this
 * SoC, so every bit below the register's key counts as a reset, and no
 * reset has a name that a cell could be given.
 */
#define MT8189_TOPRGU_SW_RST_MASK	0x00ffffff

/*
 * The pin interrupts (EINT) are five blocks behind one interrupt, and each
 * line has a block and a bit of its own there. The hypervisor does not
 * mediate them yet: the root cell maps the blocks and has no EINT entries,
 * and no other cell gets pin interrupts.
 */
#define MT8189_EINT_E			0x11ce0000
#define MT8189_EINT_S			0x11de0000
#define MT8189_EINT_W			0x11e60000
#define MT8189_EINT_C			0x1c01e000
#define MT8189_EINT_N			0x11f00000
#define MT8189_EINT_IRQ			(239 + 32)

/*
 * What the cells of every Genio board take from their SoC under one name
 * (SOC() in genio-evk.h): the block of the mediated clock gates, the
 * register that opens UART1's gate, and the root cell's entries for the
 * EINTs: none, see above.
 */
#define MT8189_CG			MT8189_PERI_CG
#define MT8189_UART1_CLK_GATE_CLR	MT8189_PERI_CG0_CLR
#define MT8189_ROOT_EINTS(entry)

/*
 * SiP calls (MTK_SIP_*) that the firmware takes from Linux: one table for
 * all its platforms, so the MT8188's. Linux's UFS driver also makes the UFS
 * control call, 0xc2000276, which is not in that table and not in the root
 * cell's list: on a board that boots from UFS the hypervisor reports it
 * once.
 */
#define MT8189_SIP_KERNEL_TIME_SYNC	0xc2000202
#define MT8189_SIP_KERNEL_DFD		0xc2000205
#define MT8189_SIP_KERNEL_MSDC		0xc2000273
#define MT8189_SIP_VCORE_CONTROL	0xc2000506
#define MT8189_SIP_MTK_LPM_CONTROL	0xc2000507
#define MT8189_SIP_IOMMU_CONTROL	0xc2000514
#define MT8189_SIP_AUDIO_CONTROL	0xc2000517
#define MT8189_SIP_DISP_CONTROL		0xc200051c
#define MT8189_SIP_APUSYS_CONTROL	0xc200051e
#define MT8189_SIP_DP_CONTROL		0xc2000523
#define MT8189_SIP_KERNEL_GIC_OP	0xc2000526
#define MT8189_SIP_PLAT_BINFO		0xc2000529

/*
 * The BSP's memory map below the memory that a Jailhouse overlay would
 * withhold: DRAM starts at 0x40000000; OP-TEE and the secure monitor are
 * inside the RAM ranges, the coprocessors' memory and the audio DMA buffers
 * are reserved for them.
 */
#define MT8189_DRAM			0x40000000
#define MT8189_SCP_MEM			0x50000000
#define MT8189_SCP_MEM_SIZE		0x02900000
#define MT8189_APU_MEM			0x55000000
#define MT8189_APU_MEM_SIZE		0x01400000
#define MT8189_VPU_MEM			0x57000000
#define MT8189_VPU_MEM_SIZE		0x01400000
#define MT8189_SSPM_MEM			0x5b000000
#define MT8189_SSPM_MEM_SIZE		0x00200000
#define MT8189_AUDIO_DMA		0x60000000
#define MT8189_AUDIO_DMA_SIZE		0x00800000

/*
 * GUESS: 2 MiB below DRAM for the config space of a virtual PCI host and the
 * BARs behind it, which no cell maps. The device tree of the SoC names
 * nothing there. On this SoC's boards the virtual PCI host cannot be in a
 * hole of the RAM, see genio-720-evk-cells.c.
 */
#define MT8189_VPCI			0x3fe00000
#define MT8189_VPCI_SIZE		0x00200000

_Static_assert(MT8189_VPCI + MT8189_VPCI_SIZE == MT8189_DRAM,
	       "the virtual PCI host must end where DRAM starts");

/* memory region initializers, identity-mapped */
#define MT8189_REGION(start, end, region_flags)				\
	{								\
		.phys_start = (start),					\
		.virt_start = (start),					\
		.size = (end) - (start),				\
		.flags = (region_flags),				\
	}
#define MT8189_MMIO(start, end)						\
	MT8189_REGION(start, end, JAILHOUSE_MEM_READ | JAILHOUSE_MEM_WRITE | \
		      JAILHOUSE_MEM_IO)
#define MT8189_RAM(start, end)						\
	MT8189_REGION(start, end, JAILHOUSE_MEM_READ | JAILHOUSE_MEM_WRITE | \
		      JAILHOUSE_MEM_EXECUTE)
#define MT8189_RESERVED(start, size)					\
	MT8189_REGION(start, (start) + (size),				\
		      JAILHOUSE_MEM_READ | JAILHOUSE_MEM_WRITE)

/*
 * All MMIO below 0x20000000 except the GIC and the mediated blocks. The
 * rest of pericfg_ao takes 32-bit accesses only.
 */
#define MT8189_MMIO_REGIONS						\
	MT8189_MMIO(0, MT8189_GICD),					\
	MT8189_MMIO(MT8189_GICR + MT8189_GICR_SIZE, MT8189_GPIO),	\
	MT8189_MMIO(MT8189_GPIO + 0x1000, MT8189_PERI_CG),		\
	MT8189_REGION(MT8189_PERI_CG + MT8189_PERI_CG_SIZE,		\
		      MT8189_PERICFG_AO + MT8189_PERICFG_AO_SIZE,	\
		      JAILHOUSE_MEM_READ | JAILHOUSE_MEM_WRITE |	\
		      JAILHOUSE_MEM_IO | JAILHOUSE_MEM_IO_32),		\
	MT8189_MMIO(MT8189_PERICFG_AO + MT8189_PERICFG_AO_SIZE,	\
		    MT8189_TOPRGU),					\
	MT8189_MMIO(MT8189_TOPRGU + 0x1000, 0x20000000)

/*
 * Memory up to end: what is below DRAM except the virtual PCI host, then the
 * BSP's RAM, with OP-TEE and the secure monitor inside, and its reservations
 * for the coprocessors and the audio DMA buffers
 */
#define MT8189_BSP_MEM_REGIONS(end)					\
	MT8189_RAM(0x20000000, MT8189_VPCI),				\
	MT8189_RAM(MT8189_DRAM, MT8189_SCP_MEM),			\
	MT8189_RESERVED(MT8189_SCP_MEM, MT8189_SCP_MEM_SIZE),		\
	MT8189_RAM(MT8189_SCP_MEM + MT8189_SCP_MEM_SIZE, MT8189_APU_MEM), \
	MT8189_RESERVED(MT8189_APU_MEM, MT8189_APU_MEM_SIZE),		\
	MT8189_RAM(MT8189_APU_MEM + MT8189_APU_MEM_SIZE, MT8189_VPU_MEM), \
	MT8189_RESERVED(MT8189_VPU_MEM, MT8189_VPU_MEM_SIZE),		\
	MT8189_RAM(MT8189_VPU_MEM + MT8189_VPU_MEM_SIZE, MT8189_SSPM_MEM), \
	MT8189_RESERVED(MT8189_SSPM_MEM, MT8189_SSPM_MEM_SIZE),	\
	MT8189_RAM(MT8189_SSPM_MEM + MT8189_SSPM_MEM_SIZE,		\
		   MT8189_AUDIO_DMA),					\
	MT8189_RESERVED(MT8189_AUDIO_DMA, MT8189_AUDIO_DMA_SIZE),	\
	MT8189_RAM(MT8189_AUDIO_DMA + MT8189_AUDIO_DMA_SIZE, end)

/* SiP calls of Linux */
#define MT8189_LINUX_SIP_CALLS						\
	MT8189_SIP_KERNEL_TIME_SYNC,					\
	MT8189_SIP_KERNEL_DFD,						\
	MT8189_SIP_KERNEL_MSDC,						\
	MT8189_SIP_VCORE_CONTROL,					\
	MT8189_SIP_MTK_LPM_CONTROL,					\
	MT8189_SIP_IOMMU_CONTROL,					\
	MT8189_SIP_AUDIO_CONTROL,					\
	MT8189_SIP_DISP_CONTROL,					\
	MT8189_SIP_APUSYS_CONTROL,					\
	MT8189_SIP_DP_CONTROL,						\
	MT8189_SIP_KERNEL_GIC_OP,					\
	MT8189_SIP_PLAT_BINFO

#endif /* !_MT8189_H */
