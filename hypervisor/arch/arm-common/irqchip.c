/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * Copyright (c) ARM Limited, 2014
 * Copyright (c) Siemens AG, 2016
 *
 * Authors:
 *  Jean-Philippe Brucker <jean-philippe.brucker@arm.com>
 *  Jan Kiszka <jan.kiszka@siemens.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 */

#include <jailhouse/control.h>
#include <jailhouse/entry.h>
#include <jailhouse/mmio.h>
#include <jailhouse/paging.h>
#include <jailhouse/printk.h>
#include <jailhouse/string.h>
#include <jailhouse/unit.h>
#include <asm/control.h>
#include <asm/gic.h>
#include <asm/gic_v3.h>
#include <asm/irqchip.h>
#include <asm/smccc.h>

#define for_each_irqchip(chip, config, counter)				\
	for ((chip) = jailhouse_cell_irqchips(config), (counter) = 0;	\
	     (counter) < (config)->num_irqchips;			\
	     (chip)++, (counter)++)

#define MAX_SHARED_IRQS		4

spinlock_t dist_lock;

void *gicd_base;

/*
 * The init function must be called after the MMU setup, and whilst in the
 * per-cpu setup, which means that a bool must be set by the master CPU
 */
static bool irqchip_is_init;

static struct irqchip irqchip;

static struct {
	u16 irq_id;
	unsigned int flags;
	struct cell *(*get_target)(u16 irq_id);
	bool (*end)(u16 irq_id, struct cell *cell);
	/* the cell that got the last occurrence */
	struct cell *cell;
} shared_irqs[MAX_SHARED_IRQS];
static unsigned int num_shared_irqs;

/*
 * The root cell's view of the SPIs of its configuration that another cell
 * holds (GICv3). Its writes to their enable, configuration, priority and
 * routing registers are kept here instead of being dropped, its reads see
 * them, and the SPIs go back to it as it last set them when the cell is
 * destroyed (irqchip_cell_exit). The arrays follow the distributor's layout.
 */
static u32 root_config_irqs[1024 / 32];
static struct {
	u32 isenabler[1024 / 32];
	u32 icfgr[1024 / 16];
	u32 ipriorityr[1024 / 4];
	u64 irouter[1024];
} root_shadow;

enum shadow_op { SHADOW_NONE, SHADOW_SET, SHADOW_CLEAR, SHADOW_FIELDS };

static bool root_shadow_used(void)
{
	return system_config->platform_info.arm.gic_version >= 3;
}

/* An SPI of the root cell's configuration that another cell holds now */
static bool root_irq_held(unsigned int irq)
{
	return is_spi(irq) &&
		(root_config_irqs[irq / 32] & (1U << (irq % 32))) &&
		!irqchip_irq_in_cell(&root_cell, irq);
}

/*
 * Most of the GIC distributor writes only reconfigure the IRQs corresponding to
 * the bits of the written value, by using separate `set' and `clear' registers.
 * Such registers can be handled by setting the `is_poke' boolean, which allows
 * to simply restrict the mmio->value with the cell configuration mask.
 * Others, such as the priority registers, will need to be read and written back
 * with a restricted value, by using the distributor lock.
 */
static enum mmio_result
restrict_bitmask_access(struct mmio_access *mmio, unsigned int reg_index,
			unsigned int bits_per_irq, bool is_poke,
			enum shadow_op op, u32 *shadow)
{
	struct cell *cell = this_cell();
	unsigned int irq;
	unsigned long access_mask = 0;
	u32 held = 0;
	/*
	 * In order to avoid division, the number of bits per irq is limited
	 * to powers of 2 for the moment.
	 */
	unsigned long irqs_per_reg = 32 >> ffsl(bits_per_irq);
	unsigned long irq_bits = (1 << bits_per_irq) - 1;
	/* First, extract the first interrupt affected by this access */
	unsigned int first_irq = reg_index * irqs_per_reg;

	for (irq = 0; irq < irqs_per_reg; irq++)
		if (irqchip_irq_in_cell(cell, first_irq + irq))
			access_mask |= irq_bits << (irq * bits_per_irq);

	/* the root cell's fields of SPIs that another cell holds: the shadow */
	if (op != SHADOW_NONE && cell == &root_cell && root_shadow_used() &&
	    mmio->size == 4)
		for (irq = 0; irq < irqs_per_reg; irq++)
			if (root_irq_held(first_irq + irq))
				held |= irq_bits << (irq * bits_per_irq);

	if (!mmio->is_write) {
		/* Restrict the read value */
		mmio_perform_access(gicd_base, mmio);
		mmio->value &= access_mask;
		if (held)
			mmio->value |= shadow[reg_index] & held;
		return MMIO_HANDLED;
	}

	if (held) {
		spin_lock(&dist_lock);
		if (op == SHADOW_SET)
			shadow[reg_index] |= mmio->value & held;
		else if (op == SHADOW_CLEAR)
			shadow[reg_index] &= ~(mmio->value & held);
		else
			shadow[reg_index] = (shadow[reg_index] & ~held) |
				(mmio->value & held);
		spin_unlock(&dist_lock);
	}

	if (!is_poke) {
		/*
		 * Modify the existing value of this register by first reading
		 * it into mmio->value
		 * Relies on a spinlock since we need two mmio accesses.
		 */
		unsigned long access_val = mmio->value;

		spin_lock(&dist_lock);

		mmio->is_write = false;
		mmio_perform_access(gicd_base, mmio);
		mmio->is_write = true;

		mmio->value &= ~access_mask;
		mmio->value |= access_val & access_mask;
		mmio_perform_access(gicd_base, mmio);

		spin_unlock(&dist_lock);
	} else {
		mmio->value &= access_mask;
		mmio_perform_access(gicd_base, mmio);
	}
	return MMIO_HANDLED;
}

void gic_handle_sgir_write(struct sgi *sgi)
{
	struct public_per_cpu *cpu_public = this_cpu_public();
	unsigned int cpu, target;
	u64 cluster;

	if (sgi->routing_mode == 2)
		/* Route to the caller itself */
		irqchip_set_pending(cpu_public, sgi->id);
	else
		for_each_cpu(cpu, this_cell()->cpu_set) {
			if (sgi->routing_mode == 1) {
				/* Route to all (cell) CPUs but the caller. */
				if (cpu == cpu_public->cpu_id)
					continue;
			} else {
				target = irqchip_get_cpu_target(cpu);
				cluster = irqchip_get_cluster_target(cpu);

				/* Route to target CPUs in cell */
				if ((sgi->cluster_id != cluster) ||
				    !(sgi->targets & target))
					continue;
			}

			irqchip_set_pending(public_per_cpu(cpu), sgi->id);
		}
}

static enum mmio_result gic_handle_dist_access(void *arg,
					       struct mmio_access *mmio)
{
	unsigned long reg = mmio->address;
	enum mmio_result ret;

	switch (reg) {
	case REG_RANGE(GICD_IROUTER, 1024, 8):
		ret = irqchip.handle_irq_route(mmio, (reg - GICD_IROUTER) / 8);
		break;

	case REG_RANGE(GICD_ITARGETSR, 1024, 1):
		ret = irqchip.handle_irq_target(mmio, reg - GICD_ITARGETSR);
		break;

	case REG_RANGE(GICD_ISENABLER, 32, 4):
		ret = restrict_bitmask_access(mmio, (reg & 0x7f) / 4, 1, true,
					      SHADOW_SET, root_shadow.isenabler);
		break;

	case REG_RANGE(GICD_ICENABLER, 32, 4):
		ret = restrict_bitmask_access(mmio, (reg & 0x7f) / 4, 1, true,
					      SHADOW_CLEAR,
					      root_shadow.isenabler);
		break;

	case REG_RANGE(GICD_ICPENDR, 32, 4):
	case REG_RANGE(GICD_ISPENDR, 32, 4):
	case REG_RANGE(GICD_ICACTIVER, 32, 4):
	case REG_RANGE(GICD_ISACTIVER, 32, 4):
		ret = restrict_bitmask_access(mmio, (reg & 0x7f) / 4, 1, true,
					      SHADOW_NONE, NULL);
		break;

	case REG_RANGE(GICD_IGROUPR, 32, 4):
		ret = restrict_bitmask_access(mmio, (reg & 0x7f) / 4, 1, false,
					      SHADOW_NONE, NULL);
		break;

	case REG_RANGE(GICD_ICFGR, 64, 4):
		ret = restrict_bitmask_access(mmio, (reg & 0xff) / 4, 2, false,
					      SHADOW_FIELDS, root_shadow.icfgr);
		break;

	case REG_RANGE(GICD_IPRIORITYR, 255, 4):
		ret = restrict_bitmask_access(mmio, (reg & 0x3ff) / 4, 8,
					      false, SHADOW_FIELDS,
					      root_shadow.ipriorityr);
		break;

	default:
		ret = irqchip.handle_dist_access(mmio);
	}

	return ret;
}

static bool irqchip_handle_phys_irq(u32 irq_id, unsigned int count_event)
{
	struct cell *cell = NULL;
	unsigned int n;

	for (n = 0; n < num_shared_irqs; n++)
		if (shared_irqs[n].irq_id == irq_id) {
			cell = shared_irqs[n].get_target(irq_id);
			if ((shared_irqs[n].flags & SHARED_IRQ_MASKED) &&
			    cell && cell != &root_cell) {
				/*
				 * The source is masked: end the physical IRQ
				 * now, the cell gets a virtual one.
				 */
				shared_irqs[n].cell = cell;
				this_cpu_public()->stats[JAILHOUSE_CPU_STAT_VMEXITS_VIRQ] +=
					count_event;
				irqchip_set_pending(public_per_cpu(first_cpu(cell->cpu_set)),
						    irq_id);
				return true;
			}
			if (!cell)
				cell = this_cell();
			shared_irqs[n].cell = cell;
			break;
		}

	if (!cell || cell == this_cell())
		return arch_handle_phys_irq(irq_id, count_event);

	this_cpu_public()->stats[JAILHOUSE_CPU_STAT_VMEXITS_VIRQ] += count_event;
	irqchip_set_pending(public_per_cpu(first_cpu(cell->cpu_set)), irq_id);

	return false;
}

void irqchip_handle_irq(void)
{
	unsigned int count_event = 1;
	bool handled = false;
	u32 irq_id;

	while (1) {
		/* Read IAR1: set 'active' state */
		irq_id = irqchip.read_iar_irqn();

		if (irq_id == 0x3ff) /* Spurious IRQ */
			break;

		/* Handle IRQ */
		if (is_sgi(irq_id)) {
			arch_handle_sgi(irq_id, count_event);
			handled = true;
		} else {
			isb();
			handled = irqchip_handle_phys_irq(irq_id, count_event);
		}
		count_event = 0;

		/*
		 * Write EOIR1: drop priority, but stay active if handled is
		 * false.
		 * This allows to not be re-interrupted by a level-triggered
		 * interrupt that needs handling in the guest (e.g. timer)
		 */
		irqchip.eoi_irq(irq_id, handled);
	}
}

/*
 * The root cell's 64-bit access to the routing register of an SPI that another
 * cell holds: kept in the shadow. Returns false for any other access.
 */
bool irqchip_root_shadow_route(struct mmio_access *mmio, unsigned int irq)
{
	if (this_cell() != &root_cell || !root_shadow_used() ||
	    mmio->size != 8 || !root_irq_held(irq))
		return false;

	if (mmio->is_write)
		root_shadow.irouter[irq] = mmio->value;
	else
		mmio->value = root_shadow.irouter[irq];
	return true;
}

bool irqchip_irq_in_cell(struct cell *cell, unsigned int irq_id)
{
	if (irq_id >= sizeof(cell->arch.irq_bitmap) * 8)
		return false;

	return (cell->arch.irq_bitmap[irq_id / 32] & (1 << (irq_id % 32))) != 0;
}

bool irqchip_has_pending_irqs(void)
{
	return irqchip.has_pending_irqs();
}

void irqchip_set_pending(struct public_per_cpu *cpu_public, u16 irq_id)
{
	struct pending_irqs *pending = &cpu_public->pending_irqs;
	bool local_injection = (this_cpu_public() == cpu_public);
	const u16 sender = this_cpu_id();
	unsigned int new_tail;

	if (sdei_available) {
		irqchip_send_sgi(cpu_public->cpu_id, irq_id);
		return;
	}

	if (local_injection && irqchip.inject_irq(irq_id, sender) != -EBUSY)
		return;

	spin_lock(&pending->lock);

	new_tail = (pending->tail + 1) % MAX_PENDING_IRQS;

	/* Queue space available? */
	if (new_tail != pending->head) {
		pending->irqs[pending->tail] = irq_id;
		pending->sender[pending->tail] = sender;
		/*
		 * Make the entry content is visible before updating the tail
		 * index.
		 */
		memory_barrier();
		pending->tail = new_tail;
	}

	/*
	 * The unlock has memory barrier semantic on ARM v7 and v8. Therefore
	 * the change to tail will be visible when sending SGI_INJECT later on.
	 */
	spin_unlock(&pending->lock);

	/*
	 * The list registers are full, trigger maintenance interrupt if we are
	 * on the target CPU. In the other case, send SGI_INJECT to the target
	 * CPU.
	 */
	if (local_injection)
		irqchip.enable_maint_irq(true);
	else
		irqchip_send_sgi(cpu_public->cpu_id, SGI_INJECT);
}

/* Reports the ends of virtual shared IRQs on this CPU (maintenance IRQ). */
void irqchip_handle_eoi(void)
{
	if (irqchip.handle_eoi)
		irqchip.handle_eoi();
}

void irqchip_inject_pending(void)
{
	struct pending_irqs *pending = &this_cpu_public()->pending_irqs;
	u16 irq_id, sender;

	while (pending->head != pending->tail) {
		irq_id = pending->irqs[pending->head];
		sender = pending->sender[pending->head];

		if (irq_id != PENDING_IRQ_CLEARED &&
		    irqchip.inject_irq(irq_id, sender) == -EBUSY) {
			/*
			 * The list registers are full, trigger maintenance
			 * interrupt and leave.
			 */
			irqchip.enable_maint_irq(true);
			return;
		}

		/*
		 * Ensure that the entry was read before updating the head
		 * index.
		 */
		memory_barrier();
		pending->head = (pending->head + 1) % MAX_PENDING_IRQS;
	}

	/*
	 * The software interrupt queue is empty - turn off the maintenance
	 * interrupt.
	 */
	irqchip.enable_maint_irq(false);
}

/*
 * Returns the SGIs queued for this CPU, and drops those in clear from the
 * queue.
 */
u32 irqchip_queued_sgis(u32 clear)
{
	struct pending_irqs *pending = &this_cpu_public()->pending_irqs;
	unsigned int n;
	u32 sgis = 0;
	u16 irq_id;

	spin_lock(&pending->lock);
	for (n = pending->head; n != pending->tail;
	     n = (n + 1) % MAX_PENDING_IRQS) {
		irq_id = pending->irqs[n];
		if (!is_sgi(irq_id))
			continue;
		sgis |= 1 << irq_id;
		if (clear & (1 << irq_id))
			pending->irqs[n] = PENDING_IRQ_CLEARED;
	}
	spin_unlock(&pending->lock);

	return sgis;
}

void irqchip_trigger_external_irq(u16 irq_id)
{
	/* Injection via GICD */
	mmio_write32(gicd_base + GICD_ISPENDR + (irq_id / 32) * 4,
		     1 << (irq_id % 32));
}

void irqchip_send_sgi(unsigned int cpu_id, u16 sgi_id)
{
	struct sgi sgi;

	sgi.targets = irqchip_get_cpu_target(cpu_id);
	sgi.cluster_id = irqchip_get_cluster_target(cpu_id);
	sgi.routing_mode = 0;
	sgi.id = sgi_id;
	irqchip.send_sgi(&sgi);
}

int irqchip_cpu_init(struct per_cpu *cpu_data)
{
	int err;

	/* Only execute once, on master CPU */
	if (!irqchip_is_init) {
		switch (system_config->platform_info.arm.gic_version) {
		case 2:
			irqchip = gicv2_irqchip;
			break;
		case 3:
			irqchip = gicv3_irqchip;
			break;
		default:
			return trace_error(-EINVAL);
		}

		gicd_base = paging_map_device(
				system_config->platform_info.arm.gicd_base,
				irqchip.gicd_size);
		if (!gicd_base)
			return -ENOMEM;

		err = irqchip.init();
		if (err)
			return err;

		irqchip_is_init = true;
	}

	return irqchip.cpu_init(cpu_data);
}

int irqchip_get_cpu_target(unsigned int cpu_id)
{
	return irqchip.get_cpu_target(cpu_id);
}

u64 irqchip_get_cluster_target(unsigned int cpu_id)
{
	return irqchip.get_cluster_target(cpu_id);
}

void irqchip_cpu_reset(struct per_cpu *cpu_data)
{
	cpu_data->public.pending_irqs.head = 0;
	cpu_data->public.pending_irqs.tail = 0;

	irqchip.cpu_reset(cpu_data);
}

void irqchip_cpu_shutdown(struct public_per_cpu *cpu_public)
{
	struct pending_irqs *pending = &cpu_public->pending_irqs;
	int irq_id;

	/*
	 * The GIC implementation must take care of only resetting the hyp
	 * interface if it has been initialized because this function may be
	 * executed during the setup phase. It returns an error if the
	 * initialization do not take place yet.
	 */
	if (irqchip.cpu_shutdown(cpu_public) < 0)
		return;

	/*
	 * Migrate interrupts queued in the GICV.
	 * No locking required at this stage because no other CPU is able to
	 * inject anymore.
	 */
	do {
		irq_id = irqchip.get_pending_irq();
		if (irq_id >= 0)
			irqchip.inject_phys_irq(irq_id);
	} while (irq_id >= 0);

	/* Migrate interrupts queued in software. */
	while (pending->head != pending->tail) {
		irq_id = pending->irqs[pending->head];

		if (irq_id != PENDING_IRQ_CLEARED)
			irqchip.inject_phys_irq(irq_id);

		/*
		 * Ensure that the entry was read before updating the head
		 * index.
		 */
		memory_barrier();
		pending->head = (pending->head + 1) % MAX_PENDING_IRQS;
	}
}

/* The SPI's state goes into the root cell's shadow as the cell takes it. */
static void root_shadow_take(unsigned int irq)
{
	unsigned int pos = irq % 32, cfg = (irq % 16) * 2, prio = (irq % 4) * 8;
	u32 bit = 1U << pos;

	root_shadow.isenabler[irq / 32] &= ~bit;
	root_shadow.isenabler[irq / 32] |=
		mmio_read32(gicd_base + GICD_ISENABLER + irq / 32 * 4) & bit;
	root_shadow.icfgr[irq / 16] &= ~(0x3U << cfg);
	root_shadow.icfgr[irq / 16] |=
		mmio_read32(gicd_base + GICD_ICFGR + irq / 16 * 4) &
		(0x3U << cfg);
	root_shadow.ipriorityr[irq / 4] &= ~(0xffU << prio);
	root_shadow.ipriorityr[irq / 4] |=
		mmio_read32(gicd_base + GICD_IPRIORITYR + irq / 4 * 4) &
		(0xffU << prio);
	root_shadow.irouter[irq] = mmio_read64(gicd_base + GICD_IROUTER +
					       irq * 8);
}

/*
 * The SPI goes back to the root cell as the shadow has it, after the cell's
 * use masked and deactivated it. Its route moves to a CPU of the root cell if
 * the shadow's target is not one now; a target that Linux has not brought up
 * again yet is fine: Linux moves the interrupt when it does.
 */
static void root_shadow_give_back(unsigned int irq)
{
	unsigned int pos = irq % 32, cfg = (irq % 16) * 2, prio = (irq % 4) * 8;
	u64 route = root_shadow.irouter[irq];
	void *reg;
	unsigned int cpu;
	bool root_target = false;

	spin_lock(&dist_lock);

	reg = gicd_base + GICD_ICFGR + irq / 16 * 4;
	mmio_write32(reg, (mmio_read32(reg) & ~(0x3U << cfg)) |
		     (root_shadow.icfgr[irq / 16] & (0x3U << cfg)));
	reg = gicd_base + GICD_IPRIORITYR + irq / 4 * 4;
	mmio_write32(reg, (mmio_read32(reg) & ~(0xffU << prio)) |
		     (root_shadow.ipriorityr[irq / 4] & (0xffU << prio)));

	for_each_cpu(cpu, root_cell.cpu_set)
		if ((public_per_cpu(cpu)->mpidr & MPIDR_CPUID_MASK) == route)
			root_target = true;
	if (!root_target)
		route = public_per_cpu(first_cpu(root_cell.cpu_set))->mpidr;
	mmio_write64(gicd_base + GICD_IROUTER + irq * 8, route);

	if (root_shadow.isenabler[irq / 32] & (1U << pos))
		mmio_write32(gicd_base + GICD_ISENABLER + irq / 32 * 4,
			     1U << pos);

	spin_unlock(&dist_lock);
}

static int irqchip_cell_init(struct cell *cell)
{
	unsigned int mnt_irq = system_config->platform_info.arm.maintenance_irq;
	const struct jailhouse_irqchip *chip;
	unsigned int n, pos, irq;
	int err;

	for_each_irqchip(chip, cell->config, n) {
		if (chip->address != system_config->platform_info.arm.gicd_base)
			continue;
		if (chip->pin_base % 32 != 0 ||
		    chip->pin_base + sizeof(chip->pin_bitmap) * 8 >
		    sizeof(cell->arch.irq_bitmap) * 8)
			return trace_error(-EINVAL);
		for (pos = 0; pos < ARRAY_SIZE(chip->pin_bitmap); pos++) {
			cell->arch.irq_bitmap[chip->pin_base / 32 + pos] |=
				chip->pin_bitmap[pos];
		}
	}
	if (cell == &root_cell)
		memcpy(root_config_irqs, cell->arch.irq_bitmap,
		       sizeof(root_config_irqs));

	/*
	 * Permit direct access to all SGIs and PPIs except for those used by
	 * the hypervisor.
	 */
	cell->arch.irq_bitmap[0] = ~((1 << SGI_INJECT) | (1 << SGI_EVENT) |
				     (1 << mnt_irq));

	err = irqchip.cell_init(cell);
	if (err)
		return err;

	mmio_region_register(cell, system_config->platform_info.arm.gicd_base,
			     irqchip.gicd_size, gic_handle_dist_access, NULL);

	if (cell == &root_cell)
		return 0;

	/* Shared IRQs remain with the root cell. */
	for (n = 0; n < num_shared_irqs; n++)
		cell->arch.irq_bitmap[shared_irqs[n].irq_id / 32] &=
			~(1 << (shared_irqs[n].irq_id % 32));

	/* The root cell's view of the SPIs that the cell takes from it */
	if (root_shadow_used())
		for (irq = 32; irq < 1020; irq++)
			if (irqchip_irq_in_cell(cell, irq) &&
			    irqchip_irq_in_cell(&root_cell, irq))
				root_shadow_take(irq);

	for_each_irqchip(chip, cell->config, n) {
		if (chip->address != system_config->platform_info.arm.gicd_base)
			continue;
		for (pos = 0; pos < ARRAY_SIZE(chip->pin_bitmap); pos++)
			root_cell.arch.irq_bitmap[chip->pin_base / 32 + pos] &=
				~(chip->pin_bitmap[pos] &
				  cell->arch.irq_bitmap[chip->pin_base / 32 + pos]);
	}

	return 0;
}

void irqchip_cell_reset(struct cell *cell)
{
	unsigned int n;
	u32 mask;

	/* mask and deactivate all SPIs belonging to the cell */
	for (n = 1; n < ARRAY_SIZE(cell->arch.irq_bitmap); n++) {
		mask = cell->arch.irq_bitmap[n];
		mmio_write32(gicd_base + GICD_ICENABLER + n * 4, mask);
		mmio_write32(gicd_base + GICD_ICACTIVER + n * 4, mask);
	}

	if (cell != &root_cell)
		irqchip_release_shared_irqs(cell);
}

void irqchip_release_shared_irqs(struct cell *cell)
{
	unsigned int n;

	/*
	 * A shared IRQ injected into the cell may not have been completed. One
	 * with SHARED_IRQ_MASKED was ended when it was injected.
	 */
	for (n = 0; n < num_shared_irqs; n++)
		if (shared_irqs[n].cell == cell &&
		    !(shared_irqs[n].flags & SHARED_IRQ_MASKED))
			mmio_write32(gicd_base + GICD_ICACTIVER +
				     shared_irqs[n].irq_id / 32 * 4,
				     1 << (shared_irqs[n].irq_id % 32));
}

int irqchip_register_shared_irq(u16 irq_id,
				struct cell *(*get_target)(u16 irq_id),
				unsigned int flags,
				bool (*end)(u16 irq_id, struct cell *cell))
{
	/* without trapped IRQs, there is no way to redirect them */
	if (sdei_available)
		return trace_error(-ENOSYS);

	/* the end of a virtual IRQ is only reported with GICv3 */
	if ((flags & SHARED_IRQ_MASKED) && !irqchip.handle_eoi)
		return trace_error(-ENOSYS);

	if (irq_id < 32 || !irqchip_irq_in_cell(&root_cell, irq_id))
		return trace_error(-EINVAL);

	if (num_shared_irqs >= MAX_SHARED_IRQS)
		return trace_error(-ENOMEM);

	shared_irqs[num_shared_irqs].irq_id = irq_id;
	shared_irqs[num_shared_irqs].flags = flags;
	shared_irqs[num_shared_irqs].get_target = get_target;
	shared_irqs[num_shared_irqs].end = end;
	num_shared_irqs++;

	return 0;
}

/*
 * True for a shared IRQ with SHARED_IRQ_MASKED on a CPU of a cell other than
 * the root cell: it is injected there without a physical IRQ behind it.
 */
bool irqchip_shared_irq_virtual(u16 irq_id)
{
	unsigned int n;

	if (this_cell() == &root_cell)
		return false;

	for (n = 0; n < num_shared_irqs; n++)
		if (shared_irqs[n].irq_id == irq_id)
			return shared_irqs[n].flags & SHARED_IRQ_MASKED;

	return false;
}

/*
 * The cell of this CPU has ended a virtual shared IRQ. It gets the IRQ again
 * if the unit says so; called from the maintenance IRQ, which injects the
 * pending IRQs right after.
 */
void irqchip_shared_irq_ended(u16 irq_id)
{
	unsigned int n;

	for (n = 0; n < num_shared_irqs; n++)
		if (shared_irqs[n].irq_id == irq_id &&
		    (shared_irqs[n].flags & SHARED_IRQ_MASKED) &&
		    shared_irqs[n].end &&
		    shared_irqs[n].end(irq_id, this_cell()))
			irqchip_set_pending(this_cpu_public(), irq_id);
}

static void irqchip_cell_exit(struct cell *cell)
{
	const struct jailhouse_irqchip *chip;
	unsigned int n, pos, irq;

	/* might be called by arch_shutdown while rolling back
	 * a failed setup */
	if (!irqchip_is_init)
		return;

	/* ensure all SPIs of the cell are masked and deactivated */
	irqchip_cell_reset(cell);

	/* set all pins of the old cell in the root cell */
	for_each_irqchip(chip, cell->config, n) {
		if (chip->address != system_config->platform_info.arm.gicd_base)
			continue;
		for (pos = 0; pos < ARRAY_SIZE(chip->pin_bitmap); pos++)
			root_cell.arch.irq_bitmap[chip->pin_base / 32 + pos] |=
				chip->pin_bitmap[pos];
	}

	/* mask out pins again that actually didn't belong to the root cell */
	for_each_irqchip(chip, root_cell.config, n) {
		if (chip->address != system_config->platform_info.arm.gicd_base)
			continue;
		for (pos = 0; pos < ARRAY_SIZE(chip->pin_bitmap); pos++)
			root_cell.arch.irq_bitmap[chip->pin_base / 32 + pos] &=
				chip->pin_bitmap[pos];
	}

	/* The root cell's SPIs go back to it as it last set them. */
	if (cell != &root_cell && root_shadow_used()) {
		for (irq = 32; irq < 1020; irq++)
			if (irqchip_irq_in_cell(cell, irq) &&
			    irqchip_irq_in_cell(&root_cell, irq))
				root_shadow_give_back(irq);
		/*
		 * The cell is gone: the configuration commit that follows
		 * must not route its SPIs to its CPUs again.
		 */
		memset(cell->arch.irq_bitmap, 0, sizeof(cell->arch.irq_bitmap));
	}

	if (irqchip.cell_exit)
		irqchip.cell_exit(cell);
}

void irqchip_config_commit(struct cell *cell_added_removed)
{
	unsigned int n;

	if (!cell_added_removed)
		return;

	for (n = 32; n < sizeof(cell_added_removed->arch.irq_bitmap) * 8; n++) {
		if (irqchip_irq_in_cell(cell_added_removed, n) &&
			(cell_added_removed != &root_cell))
			irqchip.adjust_irq_target(cell_added_removed, n);

		if (irqchip_irq_in_cell(&root_cell, n))
			irqchip.adjust_irq_target(&root_cell, n);
	}
}

static unsigned int irqchip_mmio_count_regions(struct cell *cell)
{
	unsigned int regions = 1; /* GICD */
	unsigned int slots;

	if (system_config->platform_info.arm.gic_version >= 3) {
		/* 1 GICR per CPU */
		regions += hypervisor_header.online_cpus;

		/* at most 1 per remaining GICR slot, see gicv3_cell_init */
		slots = system_config->platform_info.arm.gicr_size /
			GIC_V3_REDIST_SIZE;
		if (slots > hypervisor_header.online_cpus)
			regions += slots - hypervisor_header.online_cpus;
	}

	return regions;
}

static int irqchip_init(void)
{
	if (sdei_available)
		printk("Using SDEI-based management interrupt\n");

	/* Setup the SPI bitmap */
	return irqchip_cell_init(&root_cell);
}

DEFINE_UNIT_SHUTDOWN_STUB(irqchip);
DEFINE_UNIT(irqchip, "irqchip");
