/*
 * Jailhouse, a Linux-based partitioning hypervisor
 *
 * Copyright (C) 2018 Texas Instruments Incorporated - http://www.ti.com/
 * Copyright 2019 NXP
 *
 * Authors:
 *  Lokesh Vutla <lokeshvutla@ti.com>
 *
 * This work is licensed under the terms of the GNU GPL, version 2.  See
 * the COPYING file in the top-level directory.
 */

#include <jailhouse/control.h>
#include <jailhouse/printk.h>
#include <asm/psci.h>
#include <asm/traps.h>
#include <asm/smc.h>
#include <asm/smccc.h>
#include <asm/spinlock.h>

bool sdei_available;

static bool sdei_probed __attribute__((__unused__));

int smccc_discover(void)
{
	struct per_cpu *cpu_data = this_cpu_data();
	long ret;

	cpu_data->smccc_feat_workaround_1 = ARM_SMCCC_NOT_SUPPORTED;
	cpu_data->smccc_feat_workaround_2 = ARM_SMCCC_NOT_SUPPORTED;

	ret = smc(PSCI_0_2_FN_VERSION);

	/* We need >=PSCIv1.0 for SMCCC. Against the spec, U-Boot may also
	 * return a negative error code. */
	if (ret < 0 || PSCI_VERSION_MAJOR(ret) < 1)
		return sdei_available ? trace_error(-EIO) : 0;

	/* Check if PSCI supports SMCCC version call */
	ret = smc_arg1(PSCI_1_0_FN_FEATURES, SMCCC_VERSION);
	if (ret != ARM_SMCCC_SUCCESS)
		return sdei_available ? trace_error(-EIO) : 0;

#ifdef __aarch64__
	/* Check if we have SDEI (ARMv8 only) */
	ret = smc(SDEI_VERSION);
	if (ret >= ARM_SMCCC_VERSION_1_0) {
		if (sdei_probed && !sdei_available)
			return trace_error(-EIO);
		sdei_available = true;
	}
	sdei_probed = true;
#endif

	/* We need to have at least SMCCC v1.1 */
	ret = smc(SMCCC_VERSION);
	if (ret < ARM_SMCCC_VERSION_1_1)
		return 0;

	/* check if SMCCC_ARCH_FEATURES is actually available */
	ret = smc_arg1(SMCCC_ARCH_FEATURES, SMCCC_ARCH_FEATURES);
	if (ret != ARM_SMCCC_SUCCESS)
		return 0;

	cpu_data->smccc_feat_workaround_1 =
		smc_arg1(SMCCC_ARCH_FEATURES, SMCCC_ARCH_WORKAROUND_1);

	cpu_data->smccc_feat_workaround_2 =
		smc_arg1(SMCCC_ARCH_FEATURES, SMCCC_ARCH_WORKAROUND_2);

	return 0;
}

static void trust_dispatch(struct trap_context *ctx)
{
#ifdef __aarch64__
	register unsigned long x0 asm("x0") = ctx->regs[0];
	register unsigned long x1 asm("x1") = ctx->regs[1];
	register unsigned long x2 asm("x2") = ctx->regs[2];
	register unsigned long x3 asm("x3") = ctx->regs[3];
	register unsigned long x4 asm("x4") = ctx->regs[4];
	register unsigned long x5 asm("x5") = ctx->regs[5];
	register unsigned long x6 asm("x6") = ctx->regs[6];
	register unsigned long x7 asm("x7") = ctx->regs[7];

	asm volatile ("smc #0\n"
		      : "+r" (x0), "+r" (x1), "+r" (x2), "+r" (x3),
		      "+r" (x4), "+r" (x5), "+r" (x6), "+r" (x7)
		      :
		      : "x8", "x9", "x10", "x11", "x12",
		      "x13", "x14", "x15", "x16", "x17" );

	ctx->regs[0] = x0;
	ctx->regs[1] = x1;
	ctx->regs[2] = x2;
	ctx->regs[3] = x3;
#else
	ctx->regs[0] = ARM_SMCCC_NOT_SUPPORTED;
#endif
}

/*
 * SiP calls whose function ID does not say what they do: a cell other than
 * the root cell may make them only with the one operation, in x1, that it
 * needs. Registered by the units that know the firmware.
 */
static struct {
	u32 function_id;
	unsigned long x1;
} sip_x1_filters[4];
static unsigned int num_sip_x1_filters;

int sip_register_x1_filter(u32 function_id, unsigned long x1)
{
	if (num_sip_x1_filters >= ARRAY_SIZE(sip_x1_filters))
		return trace_error(-ENOMEM);

	sip_x1_filters[num_sip_x1_filters].function_id = function_id;
	sip_x1_filters[num_sip_x1_filters].x1 = x1;
	num_sip_x1_filters++;
	return 0;
}

static bool sip_call_permitted(u32 function_id, unsigned long x1)
{
	const struct jailhouse_cell_desc *config = this_cell()->config;
	const __u32 *smc_ids = jailhouse_cell_smc_ids(config);
	unsigned int n;

	for (n = 0; n < config->num_smc_ids; n++)
		if (smc_ids[n] == function_id)
			break;
	if (n == config->num_smc_ids)
		return false;

	if (this_cell() != &root_cell)
		for (n = 0; n < num_sip_x1_filters; n++)
			if (sip_x1_filters[n].function_id == function_id &&
			    sip_x1_filters[n].x1 != x1)
				return false;
	return true;
}

/* reports each denied SiP call once per cell, up to a limit */
static void report_denied_sip_call(u32 function_id)
{
	static spinlock_t lock;
	struct arch_cell *arch = &this_cell()->arch;
	unsigned int n;

	spin_lock(&lock);
	for (n = 0; n < arch->num_denied_sip_ids; n++)
		if (arch->denied_sip_ids[n] == function_id)
			break;
	if (n == arch->num_denied_sip_ids &&
	    n < ARRAY_SIZE(arch->denied_sip_ids)) {
		arch->denied_sip_ids[n] = function_id;
		arch->num_denied_sip_ids++;
		printk("Denied SiP call 0x%08x of cell \"%s\"\n", function_id,
		       this_cell()->config->name);
	}
	spin_unlock(&lock);
}

static inline long handle_arch_features(u32 id)
{
	switch (id) {
	case SMCCC_ARCH_FEATURES:
		return ARM_SMCCC_SUCCESS;

	case SMCCC_ARCH_WORKAROUND_1:
		return this_cpu_data()->smccc_feat_workaround_1;
	case SMCCC_ARCH_WORKAROUND_2:
		return this_cpu_data()->smccc_feat_workaround_2;

	default:
		return ARM_SMCCC_NOT_SUPPORTED;
	}
}

static enum trap_return handle_arch(struct trap_context *ctx)
{
	u32 function_id = ctx->regs[0];
	unsigned long *ret = &ctx->regs[0];

	switch (function_id) {
	case SMCCC_VERSION:
		*ret = ARM_SMCCC_VERSION_1_1;
		break;

	case SMCCC_ARCH_FEATURES:
		*ret = handle_arch_features(ctx->regs[1]);
		break;

	case SMCCC_ARCH_WORKAROUND_2:
		if (this_cpu_data()->smccc_feat_workaround_2 < 0)
			*ret = ARM_SMCCC_NOT_SUPPORTED;
		else
			*ret = smc_arg1(SMCCC_ARCH_WORKAROUND_2, ctx->regs[1]);
		break;

	default:
		/* SMCCC: a function the callee does not know */
		*ret = ARM_SMCCC_NOT_SUPPORTED;
		break;
	}

	return TRAP_HANDLED;
}

enum trap_return handle_smc(struct trap_context *ctx)
{
	unsigned long *regs = ctx->regs;
	enum trap_return ret = TRAP_HANDLED;
	u32 *stats = this_cpu_public()->stats;

	switch (SMCCC_GET_OWNER(regs[0])) {
	case ARM_SMCCC_OWNER_ARCH:
		stats[JAILHOUSE_CPU_STAT_VMEXITS_SMCCC]++;
		ret = handle_arch(ctx);
		break;

	case ARM_SMCCC_OWNER_SIP:
		stats[JAILHOUSE_CPU_STAT_VMEXITS_SMCCC]++;
		if (sip_call_permitted(regs[0], regs[1])) {
			trust_dispatch(ctx);
		} else {
			report_denied_sip_call(regs[0]);
			regs[0] = ARM_SMCCC_NOT_SUPPORTED;
		}
		break;

	case ARM_SMCCC_OWNER_STANDARD:
		regs[0] = psci_dispatch(ctx);
		break;

	case ARM_SMCCC_OWNER_TRUSTED_APP ... ARM_SMCCC_OWNER_TRUSTED_APP_END:
	case ARM_SMCCC_OWNER_TRUSTED_OS ... ARM_SMCCC_OWNER_TRUSTED_OS_END:
		stats[JAILHOUSE_CPU_STAT_VMEXITS_SMCCC]++;
		/* The secure world does not separate cells, keep it for root. */
		if (this_cell() == &root_cell)
			trust_dispatch(ctx);
		else
			regs[0] = ARM_SMCCC_NOT_SUPPORTED;
		break;

	default:
		/* an owner the dispatcher does not serve, as SMCCC asks */
		regs[0] = ARM_SMCCC_NOT_SUPPORTED;
	}

	arch_skip_instruction(ctx);

	return ret;
}
