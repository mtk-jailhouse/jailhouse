/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * Copyright (c) 2026 MediaTek
 *
 * Common part for sharing EINT between root and other inmate cells and
 * control concurrent access to shared registers.
 *
 * Authors:
 *   Felix Freimann <felix.freimann@mediatek.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 */

#include <asm/irqchip.h>
#include <asm/mtk-common-eint.h>
#include <asm/spinlock.h>
#include <jailhouse/cell.h>
#include <jailhouse/control.h>
#include <jailhouse/entry.h>
#include <jailhouse/paging.h>
#include <jailhouse/percpu.h>
#include <jailhouse/printk.h>


static spinlock_t lock;

static void* virt_addr = NULL;

/* The block's address, as the root cell names it. */
static unsigned long block_phys = 0;

static bool write_reported = false;
static bool subword_reported = false;

static const eint_config_descr_t*  config_descr = NULL;


static void handle_ro_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr);
static void handle_wo_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr);
static void handle_rw_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr);

static enum mmio_result eint_handle_access (void*                arg,
                                            struct mmio_access*  mmio);

static struct cell* irq_target (u16  irq_id);

static int get_phys_addr (struct cell*    cell,
                          unsigned long*  phys_addr);
                         

static void handle_ro_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr)
{
	if (! (mmio->is_write))
	{
        u32 bitmap = config_descr->addr_to_bitmap (mmio, access_descr);


        if (bitmap != 0)
        {
            mmio_perform_access (virt_addr, mmio);

      		/* Only allow the bits for which access is allowed. */
	    	mmio->value &= bitmap;
        }
        else
        {
            mmio->value = 0;
        }
    }
}

static void handle_wo_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr)
{
	if (mmio->is_write)
	{
        u32 bitmap = config_descr->addr_to_bitmap (mmio, access_descr);
        unsigned long asked = mmio->value;


		/* Only the bits for which access is allowed reach the register; */
		/* writing 0 to the others leaves them unchanged. The write is    */
		/* serialized with the read-update-write of handle_rw_access ():  */
		/* both change the same state where a register has SET and CLR    */
		/* forms, and a change made in between would be written back.     */
        mmio->value &= bitmap;
        if (mmio->value != 0)
        {
            spin_lock (&lock);
            mmio_perform_access (virt_addr, mmio);
            spin_unlock (&lock);
        }
        else if ((asked != 0)                 &&
                 (this_cell () != &root_cell) &&
                 (! (this_cell ()->arch.mtk_dropped_reported & MTK_UNIT_EINT_FOREIGN)))
        {
            /* A write that names only bits of others changes nothing: */
            /* reported once per cell and unit, as a driver's mistake.  */
            printk ("EINT: cell \"%s\" writes only bits it does not own, ignored (0x%lx)\n",
                    this_cell ()->config->name, block_phys + mmio->address);
            this_cell ()->arch.mtk_dropped_reported |= MTK_UNIT_EINT_FOREIGN;
        }
    }
}

static void handle_rw_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr)
{
    if (! (mmio->is_write))
    {
        handle_ro_access (mmio, access_descr);
    }
    else
    {
    	u32 bitmap = config_descr->addr_to_bitmap (mmio, access_descr);


        /* Only the bits for which access is allowed are written; */
        /* the others keep their current value.                   */
        mmio->value &= bitmap;
        if (bitmap != 0)
        {
            struct mmio_access curr_mmio;


            curr_mmio.address  = mmio->address;
            curr_mmio.size     = mmio->size;
            curr_mmio.is_write = false;

    	    /* Perform a read-update-write operation. This must be done inside a lock     */
            /* since the read-update-write operation must be atomic. In addition, this    */
            /* MMIO write operation could be executed from multiple cells simmultanously. */
	        spin_lock (&lock);
	        mmio_perform_access (virt_addr, &curr_mmio);

            mmio->value |= (curr_mmio.value & ~ (bitmap));

            mmio_perform_access (virt_addr, mmio);
        	spin_unlock (&lock);
        }
    }
}

static enum mmio_result eint_handle_access (void*                arg,
                                            struct mmio_access*  mmio)
{
    access_descr_t access_descr;


	/* Registers with entries take 32-bit accesses only. Another access */
	/* to them is an error for a cell; the root cell's is ignored and   */
	/* reported once, so that it cannot stop a Linux CPU.               */
	if ((mmio->size != 4) || ((mmio->address & 0x3) != 0))
	{
		struct mmio_access word = *mmio;


		word.address &= ~0x3UL;
		if (get_access_type (get_access_descr (&word, config_descr->access_descr_map, config_descr->access_descr_map_size)) != ACCESS_ROOT)
		{
			if (this_cell () != &root_cell)
			{
				return (MMIO_ERROR);
			}
			if (! subword_reported)
			{
				printk ("EINT: root cell's %u-byte access to 0x%lx ignored\n",
				        mmio->size, block_phys + mmio->address);
				subword_reported = true;
			}
			if (! (mmio->is_write))
			{
				mmio->value = 0;
			}
			return (MMIO_HANDLED);
		}
	}

    access_descr = get_access_descr (mmio, config_descr->access_descr_map, config_descr->access_descr_map_size);


	switch (get_access_type (access_descr))
	{
        case ACCESS_RO:
            handle_ro_access (mmio, access_descr);
            break;

        case ACCESS_WO:
            handle_wo_access (mmio, access_descr);
            break;

        case ACCESS_RW:
            handle_rw_access (mmio, access_descr);
            break;

        default:
	    	/* The remaing EINT accesses shall only be performed by the root cell. */
            if (this_cell () == &root_cell)
			{
				/* The root cell may read them, but not write them: */
				/* they may control pins of other cells.            */
				if (! (mmio->is_write))
				{
					mmio_perform_access (virt_addr, mmio);
				}
				else if (! write_reported)
				{
					printk ("EINT: root cell writes to undescribed registers ignored (0x%lx)\n",
					        block_phys + mmio->address);
					write_reported = true;
				}
			}
			else
			{
				if (! (mmio->is_write))
				{
					/* Simply return '0' for any read operation. */
					mmio->value = 0;
				}
				else if (! (this_cell ()->arch.mtk_dropped_reported & MTK_UNIT_EINT))
				{
					/* Dropped as before; reported once per cell and */
					/* unit, so that a driver's mistake shows.        */
					printk ("EINT: cell \"%s\" writes to undescribed registers ignored (0x%lx)\n",
					        this_cell ()->config->name, block_phys + mmio->address);
					this_cell ()->arch.mtk_dropped_reported |= MTK_UNIT_EINT;
				}
			}
			break;
	}

	return (MMIO_HANDLED);
}

static struct cell* irq_target (u16  irq_id)
{
    u32          eint_sta;
    size_t       idx = 0;
    struct cell* cell;


    if ((virt_addr == NULL)               ||
        (irq_id != config_descr->irq_id))
	{
        return (NULL);
    }

    while (idx < config_descr->irq_status_map_size)
    {
        /* Find the source for the EINT interrupt. */
        eint_sta = mmio_read32 ((void*) (((unsigned long) virt_addr) + config_descr->irq_status_map [idx].reg)) & config_descr->irq_status_map [idx].mask;
        if (eint_sta != 0)
        {
            /* We found an EINT status which indicated an asserted interrupt. */
            break;
        }

        idx++;
    }

    if (idx >= config_descr->irq_status_map_size)
    {
        /* Didn't find an EINT source. Let the standard */
        /* IRQ handler do the work.                     */
        return (NULL);
    }

    /* Ok, let's now find the cell which owns the pending EINT. The */
    /* EINT IRQ itself stays with the root cell, see                */
    /* irqchip_register_shared_irq ().                              */
    for_each_cell (cell)
    {
        if ((cell->arch.eint_bitmap [idx] & eint_sta) != 0)
        {
            /* Found a cell which can handle this EINT interrupt. */
            break;
        }
    }

    /* A failed cell no longer handles its EINTs. Mask them, so that they */
    /* do not keep the EINT IRQ asserted until the cell is destroyed.     */
    if ((cell != NULL) && (cell->failed))
    {
        mmio_write32 ((void*) (((unsigned long) virt_addr) + config_descr->mask_set_reg + (idx * sizeof (u32))),
                      cell->arch.eint_bitmap [idx] & eint_sta);
        return (NULL);
    }

    /* NULL lets the standard IRQ handler do the work. */
    return (cell);
}

static int get_phys_addr (struct cell*    cell,
                          unsigned long*  phys_addr)
{
	unsigned int                   cnt;
	const struct jailhouse_vendor_resource* vendor;


    (*phys_addr) = 0;

    FOR_EACH_VENDOR (vendor, cell->config, cnt)
	{
		if (vendor->type != JAILHOUSE_VENDOR_MTK_EINT)
		{
			continue;
		}

		if (((*phys_addr) != 0)                         &&
            (vendor->address != (*phys_addr)))
		{
			return (-EINVAL);
		}

        (*phys_addr) = vendor->address;
	}

    return (0);
}                          

/* Mask the EINTs in bitmap, which change their owner. */
static void mask_eints (const u32*  bitmap)
{
	size_t pos;


	for (pos = 0; pos < ARRAY_SIZE (root_cell.arch.eint_bitmap); pos++)
	{
		if (bitmap [pos] != 0)
		{
			mmio_write32 ((void*) (((unsigned long) virt_addr) + config_descr->mask_set_reg + (pos * sizeof (u32))), bitmap [pos]);
		}
	}
}

int mtk_eint_cell_init (struct cell*  cell)
{
	size_t                         pos;
	unsigned int                   cnt;
	unsigned long                  address = 0;
	const struct jailhouse_vendor_resource* vendor;


    if (config_descr == NULL)
    {
        return (-EINVAL);
    }

    cell->arch.mtk_dropped_reported &= ~(MTK_UNIT_EINT | MTK_UNIT_EINT_FOREIGN);

    if (mtk_check_vendor_types (cell->config) != 0)
    {
        return (-EINVAL);
    }

	FOR_EACH_VENDOR (vendor, cell->config, cnt)
	{
		if (vendor->type != JAILHOUSE_VENDOR_MTK_EINT)
		{
			continue;
		}

		/* Verify that the EINT entries in the cell description are valid. */
		if (mtk_check_vendor_base (cell->config, vendor, sizeof (cell->arch.eint_bitmap) * 8) != 0)
		{
			return (-EINVAL);
		}

        /* Only one EINT address per cell is supported. */
		if ((address != 0)                         &&
	        (vendor->address != address))
		{
			return (-EINVAL);
		}

		address = vendor->address;

		/* Copy the EINT entries. */
		for (pos = 0; pos < ARRAY_SIZE (vendor->bitmap); pos++)
		{
			cell->arch.eint_bitmap [(vendor->base / (sizeof (vendor->bitmap [0]) * 8)) + pos] |= vendor->bitmap [pos];
		}
	}

	/* The entries must name the block that the root cell names. */
	if ((address != 0) && (address != block_phys))
	{
		return (-EINVAL);
	}

	if (block_phys != 0)
	{
		int ret = mtk_check_cell (cell, block_phys, config_descr->reg_size,
		                          cell->arch.eint_bitmap, root_cell.arch.eint_bitmap,
		                          ARRAY_SIZE (cell->arch.eint_bitmap));

		if (ret != 0)
		{
			return (ret);
		}

	   	/* Register handler. */
		mmio_region_register (cell, block_phys, config_descr->reg_size, eint_handle_access, (void*) block_phys);
	}

    /* And lastly, remove the EINT entries from the root cell. */
	if (cell != &root_cell)
	{
		for (pos = 0; pos < ARRAY_SIZE (cell->arch.eint_bitmap); pos++)
		{
			root_cell.arch.eint_bitmap [pos] &= ~(cell->arch.eint_bitmap [pos]);
		}

		if (virt_addr != NULL)
		{
			mask_eints (cell->arch.eint_bitmap);
		}
    }

	return (0);
}

void mtk_eint_cell_exit (struct cell*  cell)
{
	size_t                         pos;
	unsigned int                   cnt;
	const struct jailhouse_vendor_resource* vendor;


	if ((config_descr != NULL) && 
        (cell != &root_cell))
	{
		if (virt_addr != NULL)
		{
			mask_eints (cell->arch.eint_bitmap);
		}

		/* Return the EINT entries to the root cell. */
		for (pos = 0; pos < ARRAY_SIZE (cell->arch.eint_bitmap); pos++)
		{
			root_cell.arch.eint_bitmap [pos] |= cell->arch.eint_bitmap [pos];
		}

		/* Mask out bits which were not part of the root cell. */
		FOR_EACH_VENDOR (vendor, root_cell.config, cnt)
		{
			if (vendor->type != JAILHOUSE_VENDOR_MTK_EINT)
			{
				continue;
			}	

			for (pos = 0; pos < ARRAY_SIZE (vendor->bitmap); pos++)
			{
				root_cell.arch.eint_bitmap [(vendor->base / (sizeof (vendor->bitmap [0]) * 8)) + pos] &= vendor->bitmap [pos];
			}
		}
	}
}

/* A cell that is shut down, or started again in place, keeps its EINT    */
/* entries. Its EINTs must not stay unmasked meanwhile: its CPUs are      */
/* parked and take no interrupt, so an EINT of it would keep the shared   */
/* EINT IRQ active, and Linux would get no EINT interrupt until the cell  */
/* is started or destroyed. An EINT injected into the cell and not yet    */
/* completed is released for the same reason.                            */
void mtk_eint_cell_reset (struct cell*  cell)
{
	if ((config_descr != NULL) &&
	    (cell != &root_cell)   &&
	    (virt_addr != NULL))
	{
		mask_eints (cell->arch.eint_bitmap);
		irqchip_release_shared_irqs (cell);
	}
}

unsigned int mtk_eint_mmio_count_regions (struct cell*  cell)
{
	/* Only one MMIO EINT region handler per cell. */
	return (1);
}

int mtk_eint_init (const eint_config_descr_t*  eint_config_descr)
{
	int           ret = 0;
    unsigned long phys_addr = 0;


    if (eint_config_descr == NULL)
    {
        return (-EINVAL);
    }

    /* The cells' vendor entries are handled here, see mtk_check_vendor_types (). */
    vendor_resources_handled = true;

	if (virt_addr == NULL)
	{
		/* Create hypervisor paging for EINT access. */
        /* This is only done once with the root cell. */
        ret = get_phys_addr (&root_cell, &phys_addr);
        block_phys = phys_addr;
		if (ret != 0)
		{
			return (ret);
		}

        if (phys_addr != 0)
        {
            virt_addr = paging_map_device (phys_addr, eint_config_descr->reg_size);
            if (virt_addr == NULL)
            {
                return (-ENOMEM);
            }
        }

        /* Set the config_descr before registering the IRQ handler. */
        config_descr = eint_config_descr;

        /* Only register an IRQ handler if the configuration  */
        /* descriptor contains a non-zero IRQ ID.             */
        if (eint_config_descr->irq_id != 0)
        {
            ret = irqchip_register_shared_irq (eint_config_descr->irq_id, irq_target);
            if (ret != 0)
            {
                /* Cleanup if IRQ handler registration failed. */
                if (virt_addr != NULL)
                {
                    paging_unmap_device (phys_addr, virt_addr, eint_config_descr->reg_size);

                    virt_addr = NULL;
                }

                config_descr = NULL;

                return (ret);
            }
        }

        /* Initialize the root cell. */
    	ret = mtk_eint_cell_init (&root_cell);

    	if (ret != 0)
	    {
		    /* Cleanup if cell initialization failed. The shared IRQ */
		    /* stays registered: the hypervisor setup fails anyway.  */

    		if (virt_addr != NULL)
	    	{
                paging_unmap_device (phys_addr, virt_addr, eint_config_descr->reg_size);

                virt_addr = NULL;
	    	}

            config_descr = NULL;

            return (ret);
	    }
    }

	return (ret);
}

void mtk_eint_shutdown (void)
{
    unsigned long phys_addr;


    if (config_descr != NULL)
    {
        /* The shared IRQ goes with the hypervisor. */

    	if (virt_addr != NULL)
	    {
            get_phys_addr (&root_cell, &phys_addr);

            paging_unmap_device (phys_addr, virt_addr, config_descr->reg_size);

	    	virt_addr = NULL;
	    }
        
        config_descr = NULL;
    }
}