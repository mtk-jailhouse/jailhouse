/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * Copyright (c) ARM Limited, 2014
 *
 * Authors:
 *  Jean-Philippe Brucker <jean-philippe.brucker@arm.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 */

#ifndef _JAILHOUSE_ASM_IRQCHIP_H
#define _JAILHOUSE_ASM_IRQCHIP_H

#define MAX_PENDING_IRQS	256

#include <jailhouse/cell.h>
#include <jailhouse/mmio.h>

#ifndef __ASSEMBLY__

struct per_cpu;
struct public_per_cpu;

struct sgi {
	/*
	 * Routing mode values:
	 * 0: use aff3.aff2.aff1.targets
	 * 1: all processors in the cell except this CPU
	 * 2: only this CPU
	 */
	u8	routing_mode;
	/* cluster_id: mpidr & MPIDR_CLUSTERID_MASK */
	u64	cluster_id;
	u16	targets;
	u16	id;
};

struct irqchip {
	int	(*init)(void);
	int	(*cpu_init)(struct per_cpu *cpu_data);
	void	(*cpu_reset)(struct per_cpu *cpu_data);
	int	(*cpu_shutdown)(struct public_per_cpu *cpu_public);
	int	(*cell_init)(struct cell *cell);
	void	(*cell_exit)(struct cell *cell);
	void	(*adjust_irq_target)(struct cell *cell, u16 irq_id);

	void	(*send_sgi)(struct sgi *sgi);
	u32	(*read_iar_irqn)(void);
	void	(*eoi_irq)(u32 irqn, bool deactivate);
	int	(*inject_irq)(u16 irq_id, u16 sender);
	void	(*enable_maint_irq)(bool enable);
	void	(*handle_eoi)(void);
	bool	(*has_pending_irqs)(void);
	int	(*get_pending_irq)(void);
	void	(*inject_phys_irq)(u16 irq_id);

	int 	(*get_cpu_target)(unsigned int cpu_id);
	u64 	(*get_cluster_target)(unsigned int cpu_id);

	enum mmio_result (*handle_irq_route)(struct mmio_access *mmio,
					     unsigned int irq);
	enum mmio_result (*handle_irq_target)(struct mmio_access *mmio,
					      unsigned int irq);
	enum mmio_result (*handle_dist_access)(struct mmio_access *mmio);

	unsigned long gicd_size;
};

/* an entry of struct pending_irqs cleared before its injection */
#define PENDING_IRQ_CLEARED	0xffff

struct pending_irqs {
	/* synchronizes parallel insertions of SGIs into the pending ring */
	spinlock_t lock;
	u16 irqs[MAX_PENDING_IRQS];
	/* contains the calling CPU ID in case of a SGI */
	u16 sender[MAX_PENDING_IRQS];
	unsigned int head;
	/* removal from the ring happens lockless, thus tail is volatile */
	volatile unsigned int tail;
};

int irqchip_cpu_init(struct per_cpu *cpu_data);
int irqchip_get_cpu_target(unsigned int cpu_id);
u64 irqchip_get_cluster_target(unsigned int cpu_id);
void irqchip_cpu_reset(struct per_cpu *cpu_data);

void irqchip_cpu_shutdown(struct public_per_cpu *cpu_public);

void irqchip_cell_reset(struct cell *cell);
void irqchip_release_shared_irqs(struct cell *cell);

void irqchip_config_commit(struct cell *cell_added_removed);

void irqchip_send_sgi(unsigned int cpu_id, u16 sgi_id);
void irqchip_handle_irq(void);

bool irqchip_has_pending_irqs(void);

void irqchip_handle_eoi(void);
void irqchip_inject_pending(void);
void irqchip_set_pending(struct public_per_cpu *cpu_public, u16 irq_id);
u32 irqchip_queued_sgis(u32 clear);

void irqchip_trigger_external_irq(u16 irq_id);

bool irqchip_irq_in_cell(struct cell *cell, unsigned int irq_id);
bool irqchip_root_shadow_route(struct mmio_access *mmio, unsigned int irq);

/*
 * A shared IRQ stays with the root cell, also if other cells list it. Only
 * the root cell can configure it. On each occurrence, get_target returns the
 * cell to inject it into, or NULL for the cell of the receiving CPU.
 *
 * With SHARED_IRQ_MASKED, get_target masks the source of an occurrence
 * before it returns a cell other than the root cell. The physical IRQ is
 * then ended at once, and that cell gets a virtual IRQ without a physical
 * one behind it; when the cell has ended it, end is called on the cell's
 * CPU, and the cell gets the IRQ again on that CPU if end returns true.
 * get_target runs on a root cell's CPU, as the IRQ is routed only to those.
 * Not available with GICv2.
 */
#define SHARED_IRQ_MASKED	(1 << 0)

int irqchip_register_shared_irq(u16 irq_id,
				struct cell *(*get_target)(u16 irq_id),
				unsigned int flags,
				bool (*end)(u16 irq_id, struct cell *cell));
bool irqchip_shared_irq_virtual(u16 irq_id);
void irqchip_shared_irq_ended(u16 irq_id);

#endif /* __ASSEMBLY__ */
#endif /* _JAILHOUSE_ASM_IRQCHIP_H */
