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


#define EINT_OFFSET_STA_0                   0x0000
#define EINT_OFFSET_STA_1                   0x0004
#define EINT_OFFSET_STA_2                   0x0008
#define EINT_OFFSET_STA_3                   0x000c
#define EINT_OFFSET_STA_4                   0x0010
#define EINT_OFFSET_STA_5                   0x0014
#define EINT_OFFSET_STA_6                   0x0018
#define EINT_OFFSET_STA_7                   0x001c
#define EINT_OFFSET_ACK_0                   0x0040
#define EINT_OFFSET_ACK_1                   0x0044
#define EINT_OFFSET_ACK_2                   0x0048
#define EINT_OFFSET_ACK_3                   0x004c
#define EINT_OFFSET_ACK_4                   0x0050
#define EINT_OFFSET_ACK_5                   0x0054
#define EINT_OFFSET_ACK_6                   0x0058
#define EINT_OFFSET_ACK_7                   0x005c
#define EINT_OFFSET_MASK_0                  0x0080
#define EINT_OFFSET_MASK_1                  0x0084
#define EINT_OFFSET_MASK_2                  0x0088
#define EINT_OFFSET_MASK_3                  0x008c
#define EINT_OFFSET_MASK_4                  0x0090
#define EINT_OFFSET_MASK_5                  0x0094
#define EINT_OFFSET_MASK_6                  0x0098
#define EINT_OFFSET_MASK_7                  0x009c
#define EINT_OFFSET_MASK_SET_0              0x00c0
#define EINT_OFFSET_MASK_SET_1              0x00c4
#define EINT_OFFSET_MASK_SET_2              0x00c8
#define EINT_OFFSET_MASK_SET_3              0x00cc
#define EINT_OFFSET_MASK_SET_4              0x00d0
#define EINT_OFFSET_MASK_SET_5              0x00d4
#define EINT_OFFSET_MASK_SET_6              0x00d8
#define EINT_OFFSET_MASK_SET_7              0x00dc
#define EINT_OFFSET_MASK_CLR_0              0x0100
#define EINT_OFFSET_MASK_CLR_1              0x0104
#define EINT_OFFSET_MASK_CLR_2              0x0108
#define EINT_OFFSET_MASK_CLR_3              0x010c
#define EINT_OFFSET_MASK_CLR_4              0x0110
#define EINT_OFFSET_MASK_CLR_5              0x0114
#define EINT_OFFSET_MASK_CLR_6              0x0118
#define EINT_OFFSET_MASK_CLR_7              0x011c
#define EINT_OFFSET_SENS_0                  0x0140
#define EINT_OFFSET_SENS_1                  0x0144
#define EINT_OFFSET_SENS_2                  0x0148
#define EINT_OFFSET_SENS_3                  0x014c
#define EINT_OFFSET_SENS_4                  0x0150
#define EINT_OFFSET_SENS_5                  0x0154
#define EINT_OFFSET_SENS_6                  0x0158
#define EINT_OFFSET_SENS_7                  0x015c
#define EINT_OFFSET_SENS_SET_0              0x0180
#define EINT_OFFSET_SENS_SET_1              0x0184
#define EINT_OFFSET_SENS_SET_2              0x0188
#define EINT_OFFSET_SENS_SET_3              0x018c
#define EINT_OFFSET_SENS_SET_4              0x0190
#define EINT_OFFSET_SENS_SET_5              0x0194
#define EINT_OFFSET_SENS_SET_6              0x0198
#define EINT_OFFSET_SENS_SET_7              0x019c
#define EINT_OFFSET_SENS_CLR_0              0x01c0
#define EINT_OFFSET_SENS_CLR_1              0x01c4
#define EINT_OFFSET_SENS_CLR_2              0x01c8
#define EINT_OFFSET_SENS_CLR_3              0x01cc
#define EINT_OFFSET_SENS_CLR_4              0x01d0
#define EINT_OFFSET_SENS_CLR_5              0x01d4
#define EINT_OFFSET_SENS_CLR_6              0x01d8
#define EINT_OFFSET_SENS_CLR_7              0x01dc
#define EINT_OFFSET_SOFT_0                  0x0200
#define EINT_OFFSET_SOFT_1                  0x0204
#define EINT_OFFSET_SOFT_2                  0x0208
#define EINT_OFFSET_SOFT_3                  0x020c
#define EINT_OFFSET_SOFT_4                  0x0210
#define EINT_OFFSET_SOFT_5                  0x0214
#define EINT_OFFSET_SOFT_6                  0x0218
#define EINT_OFFSET_SOFT_7                  0x021c
#define EINT_OFFSET_SOFT_SET_0              0x0240
#define EINT_OFFSET_SOFT_SET_1              0x0244
#define EINT_OFFSET_SOFT_SET_2              0x0248
#define EINT_OFFSET_SOFT_SET_3              0x024c
#define EINT_OFFSET_SOFT_SET_4              0x0250
#define EINT_OFFSET_SOFT_SET_5              0x0254
#define EINT_OFFSET_SOFT_SET_6              0x0258
#define EINT_OFFSET_SOFT_SET_7              0x025c
#define EINT_OFFSET_SOFT_CLR_0              0x0280
#define EINT_OFFSET_SOFT_CLR_1              0x0284
#define EINT_OFFSET_SOFT_CLR_2              0x0288
#define EINT_OFFSET_SOFT_CLR_3              0x028c
#define EINT_OFFSET_SOFT_CLR_4              0x0290
#define EINT_OFFSET_SOFT_CLR_5              0x0294
#define EINT_OFFSET_SOFT_CLR_6              0x0298
#define EINT_OFFSET_SOFT_CLR_7              0x029c
#define EINT_OFFSET_POL_0                   0x0300
#define EINT_OFFSET_POL_1                   0x0304
#define EINT_OFFSET_POL_2                   0x0308
#define EINT_OFFSET_POL_3                   0x030c
#define EINT_OFFSET_POL_4                   0x0310
#define EINT_OFFSET_POL_5                   0x0314
#define EINT_OFFSET_POL_6                   0x0318
#define EINT_OFFSET_POL_7                   0x031c
#define EINT_OFFSET_POL_SET_0               0x0340
#define EINT_OFFSET_POL_SET_1               0x0344
#define EINT_OFFSET_POL_SET_2               0x0348
#define EINT_OFFSET_POL_SET_3               0x034c
#define EINT_OFFSET_POL_SET_4               0x0350
#define EINT_OFFSET_POL_SET_5               0x0354
#define EINT_OFFSET_POL_SET_6               0x0358
#define EINT_OFFSET_POL_SET_7               0x035c
#define EINT_OFFSET_POL_CLR_0               0x0380
#define EINT_OFFSET_POL_CLR_1               0x0384
#define EINT_OFFSET_POL_CLR_2               0x0388
#define EINT_OFFSET_POL_CLR_3               0x038c
#define EINT_OFFSET_POL_CLR_4               0x0390
#define EINT_OFFSET_POL_CLR_5               0x0394
#define EINT_OFFSET_POL_CLR_6               0x0398
#define EINT_OFFSET_POL_CLR_7               0x039c
#define EINT_OFFSET_D0EN_0                  0x0400
#define EINT_OFFSET_D0EN_1                  0x0404
#define EINT_OFFSET_D0EN_2                  0x0408
#define EINT_OFFSET_D0EN_3                  0x040c
#define EINT_OFFSET_D0EN_4                  0x0410
#define EINT_OFFSET_D0EN_5                  0x0414
#define EINT_OFFSET_D0EN_6                  0x0418
#define EINT_OFFSET_DBNC_3_0                0x0500
#define EINT_OFFSET_DBNC_7_4                0x0504
#define EINT_OFFSET_DBNC_B_8                0x0508
#define EINT_OFFSET_DBNC_F_C                0x050c
#define EINT_OFFSET_DBNC_1_3_0              0x0510
#define EINT_OFFSET_DBNC_1_7_4              0x0514
#define EINT_OFFSET_DBNC_SET_3_0            0x0600
#define EINT_OFFSET_DBNC_SET_7_4            0x0604
#define EINT_OFFSET_DBNC_SET_B_8            0x0608
#define EINT_OFFSET_DBNC_SET_F_C            0x060c
#define EINT_OFFSET_DBNC_SET_1_3_0          0x0610
#define EINT_OFFSET_DBNC_SET_1_7_4          0x0614
#define EINT_OFFSET_DBNC_CLR_3_0            0x0700
#define EINT_OFFSET_DBNC_CLR_7_4            0x0704
#define EINT_OFFSET_DBNC_CLR_B_8            0x0708
#define EINT_OFFSET_DBNC_CLR_F_C            0x070c
#define EINT_OFFSET_DBNC_CLR_1_3_0          0x0710
#define EINT_OFFSET_DBNC_CLR_1_7_4          0x0714
#define EINT_OFFSET_EVENT_MASK_0            0x0800
#define EINT_OFFSET_EVENT_MASK_0_SET        0x0840
#define EINT_OFFSET_EVENT_MASK_0_CLR        0x0880
#define EINT_OFFSET_CON_0                   0x0900
#define EINT_OFFSET_SEL_0                   0x0940
#define EINT_OFFSET_SEL_0_SET               0x0980
#define EINT_OFFSET_SEL_0_CLR               0x09c0
#define EINT_OFFSET_EEVT                    0x09f0
#define EINT_OFFSET_RAW_STA_0               0x0a00
#define EINT_OFFSET_RAW_STA_1               0x0a04
#define EINT_OFFSET_RAW_STA_2               0x0a08
#define EINT_OFFSET_RAW_STA_3               0x0a0c
#define EINT_OFFSET_RAW_STA_4               0x0a10
#define EINT_OFFSET_RAW_STA_5               0x0a14
#define EINT_OFFSET_RAW_STA_6               0x0a18
#define EINT_OFFSET_RAW_STA_7               0x0a1c
#define EINT_OFFSET_SECURE_EINT_EN          0x0b00
#define EINT_OFFSET_SECURE_DIR_EINT_EN      0x0b10
#define EINT_OFFSET_DCM_ON                  0x0b20
#define EINT_OFFSET_SECURE_STATUS           0x0b30
#define EINT_OFFSET_SYNC_EN_0               0x0c00
#define EINT_OFFSET_SYNC_EN_1               0x0c04
#define EINT_OFFSET_SYS_TIMER_LATCH_CTRL    0x0c20
#define EINT_OFFSET_SYS_TIMER_LATCH_0_L     0x0c24
#define EINT_OFFSET_SYS_TIMER_LATCH_0_H     0x0c28
#define EINT_OFFSET_SYS_TIMER_LATCH_1_L     0x0c2c
#define EINT_OFFSET_SYS_TIMER_LATCH_1_H     0x0c30
#define EINT_OFFSET_SYS_TIMER_LATCH_2_L     0x0c34
#define EINT_OFFSET_SYS_TIMER_LATCH_2_H     0x0c38
#define EINT_OFFSET_SYNC_EN_SET_0           0x0d00
#define EINT_OFFSET_SYNC_EN_SET_1           0x0d04
#define EINT_OFFSET_SYS_TIMER_IRQ_SRC_SEL   0x0d20
#define EINT_OFFSET_SYNC_EN_CLR_0           0x0e00
#define EINT_OFFSET_SYNC_EN_CLR_1           0x0e04
#define EINT_OFFSET_FPGA_EMUL_0             0x0f00

#define EINT_SIZE  (0x00001000)
#define REG_SIZE   (sizeof (u32))

/* The following two macro's are required to customize the common macro's. */
#define REG_DIST_IDX_SHIFT  (2)
#define REG_NAME(_name)     EINT_OFFSET_ ## _name


/* Access descriptor for [EINT_OFFSET_STA_0 .. EINT_OFFSET_D0EN_6] */
static const access_descr_t eint_access_descr_0 [] =
{
    /* 0x0000 */ ACCESS_DESCR (STA_0, STA_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (STA_1, STA_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (STA_2, STA_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (STA_3, STA_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0010 */ ACCESS_DESCR (STA_4, STA_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (STA_5, STA_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (STA_6, STA_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (STA_7, STA_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0020 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0030 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0040 */ ACCESS_DESCR (ACK_0, ACK_0, ACCESS_WO, ACCESS_ONE_BIT),           ACCESS_DESCR (ACK_1, ACK_0, ACCESS_WO, ACCESS_ONE_BIT),           ACCESS_DESCR (ACK_2, ACK_0, ACCESS_WO, ACCESS_ONE_BIT),           ACCESS_DESCR (ACK_3, ACK_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0050 */ ACCESS_DESCR (ACK_4, ACK_0, ACCESS_WO, ACCESS_ONE_BIT),           ACCESS_DESCR (ACK_5, ACK_0, ACCESS_WO, ACCESS_ONE_BIT),           ACCESS_DESCR (ACK_6, ACK_0, ACCESS_WO, ACCESS_ONE_BIT),           ACCESS_DESCR (ACK_7, ACK_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0060 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0070 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0080 */ ACCESS_DESCR (MASK_0, MASK_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (MASK_1, MASK_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (MASK_2, MASK_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (MASK_3, MASK_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0090 */ ACCESS_DESCR (MASK_4, MASK_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (MASK_5, MASK_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (MASK_6, MASK_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (MASK_7, MASK_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x00a0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x00b0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x00c0 */ ACCESS_DESCR (MASK_SET_0, MASK_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_SET_1, MASK_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_SET_2, MASK_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_SET_3, MASK_SET_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x00d0 */ ACCESS_DESCR (MASK_SET_4, MASK_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_SET_5, MASK_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_SET_6, MASK_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_SET_7, MASK_SET_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x00e0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x00f0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0100 */ ACCESS_DESCR (MASK_CLR_0, MASK_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_CLR_1, MASK_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_CLR_2, MASK_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_CLR_3, MASK_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0110 */ ACCESS_DESCR (MASK_CLR_4, MASK_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_CLR_5, MASK_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_CLR_6, MASK_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (MASK_CLR_7, MASK_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0120 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0130 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0140 */ ACCESS_DESCR (SENS_0, SENS_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SENS_1, SENS_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SENS_2, SENS_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SENS_3, SENS_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0150 */ ACCESS_DESCR (SENS_4, SENS_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SENS_5, SENS_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SENS_6, SENS_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SENS_7, SENS_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0160 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0170 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0180 */ ACCESS_DESCR (SENS_SET_0, SENS_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_SET_1, SENS_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_SET_2, SENS_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_SET_3, SENS_SET_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0190 */ ACCESS_DESCR (SENS_SET_4, SENS_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_SET_5, SENS_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_SET_6, SENS_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_SET_7, SENS_SET_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x01a0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x01b0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x01c0 */ ACCESS_DESCR (SENS_CLR_0, SENS_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_CLR_1, SENS_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_CLR_2, SENS_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_CLR_3, SENS_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x01d0 */ ACCESS_DESCR (SENS_CLR_4, SENS_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_CLR_5, SENS_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_CLR_6, SENS_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SENS_CLR_7, SENS_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x01e0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x01f0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0200 */ ACCESS_DESCR (SOFT_0, SOFT_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SOFT_1, SOFT_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SOFT_2, SOFT_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SOFT_3, SOFT_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0210 */ ACCESS_DESCR (SOFT_4, SOFT_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SOFT_5, SOFT_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SOFT_6, SOFT_0, ACCESS_RO, ACCESS_ONE_BIT),         ACCESS_DESCR (SOFT_7, SOFT_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0220 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0230 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0240 */ ACCESS_DESCR (SOFT_SET_0, SOFT_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_SET_1, SOFT_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_SET_2, SOFT_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_SET_3, SOFT_SET_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0250 */ ACCESS_DESCR (SOFT_SET_4, SOFT_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_SET_5, SOFT_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_SET_6, SOFT_SET_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_SET_7, SOFT_SET_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0260 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0270 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0280 */ ACCESS_DESCR (SOFT_CLR_0, SOFT_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_CLR_1, SOFT_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_CLR_2, SOFT_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_CLR_3, SOFT_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0290 */ ACCESS_DESCR (SOFT_CLR_4, SOFT_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_CLR_5, SOFT_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_CLR_6, SOFT_CLR_0, ACCESS_WO, ACCESS_ONE_BIT), ACCESS_DESCR (SOFT_CLR_7, SOFT_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x02a0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x02b0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x02c0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x02d0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x02e0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x02f0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0300 */ ACCESS_DESCR (POL_0, POL_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (POL_1, POL_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (POL_2, POL_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (POL_3, POL_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0310 */ ACCESS_DESCR (POL_4, POL_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (POL_5, POL_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (POL_6, POL_0, ACCESS_RO, ACCESS_ONE_BIT),           ACCESS_DESCR (POL_7, POL_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0320 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0330 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0340 */ ACCESS_DESCR (POL_SET_0, POL_SET_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_SET_1, POL_SET_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_SET_2, POL_SET_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_SET_3, POL_SET_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0350 */ ACCESS_DESCR (POL_SET_4, POL_SET_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_SET_5, POL_SET_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_SET_6, POL_SET_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_SET_7, POL_SET_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0360 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0370 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0380 */ ACCESS_DESCR (POL_CLR_0, POL_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_CLR_1, POL_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_CLR_2, POL_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_CLR_3, POL_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x0390 */ ACCESS_DESCR (POL_CLR_4, POL_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_CLR_5, POL_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_CLR_6, POL_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),   ACCESS_DESCR (POL_CLR_7, POL_CLR_0, ACCESS_WO, ACCESS_ONE_BIT),
    /* 0x03a0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x03b0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x03c0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x03d0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x03e0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x03f0 */ ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,                                               ACCESS_DESCR_EMPTY,
    /* 0x0400 */ ACCESS_DESCR (D0EN_0, D0EN_0, ACCESS_RW, ACCESS_ONE_BIT),         ACCESS_DESCR (D0EN_1, D0EN_0, ACCESS_RW, ACCESS_ONE_BIT),         ACCESS_DESCR (D0EN_2, D0EN_0, ACCESS_RW, ACCESS_ONE_BIT),         ACCESS_DESCR (D0EN_3, D0EN_0, ACCESS_RW, ACCESS_ONE_BIT),
    /* 0x0410 */ ACCESS_DESCR (D0EN_4, D0EN_0, ACCESS_RW, ACCESS_ONE_BIT),         ACCESS_DESCR (D0EN_5, D0EN_0, ACCESS_RW, ACCESS_ONE_BIT),         ACCESS_DESCR (D0EN_6, D0EN_0, ACCESS_RW, ACCESS_ONE_BIT),         ACCESS_DESCR_EMPTY,
};

/* Access descriptor for [EINT_OFFSET_RAW_STA_0 .. EINT_OFFSET_RAW_STA_7] */
static const access_descr_t eint_access_descr_1 [] =
{
    /* 0x0a00 */ ACCESS_DESCR (RAW_STA_0, RAW_STA_0, ACCESS_RO, ACCESS_ONE_BIT), ACCESS_DESCR (RAW_STA_1, RAW_STA_0, ACCESS_RO, ACCESS_ONE_BIT), ACCESS_DESCR (RAW_STA_2, RAW_STA_0, ACCESS_RO, ACCESS_ONE_BIT), ACCESS_DESCR (RAW_STA_3, RAW_STA_0, ACCESS_RO, ACCESS_ONE_BIT),
    /* 0x0a10 */ ACCESS_DESCR (RAW_STA_4, RAW_STA_0, ACCESS_RO, ACCESS_ONE_BIT), ACCESS_DESCR (RAW_STA_5, RAW_STA_0, ACCESS_RO, ACCESS_ONE_BIT), ACCESS_DESCR (RAW_STA_6, RAW_STA_0, ACCESS_RO, ACCESS_ONE_BIT), ACCESS_DESCR (RAW_STA_7, RAW_STA_0, ACCESS_RO, ACCESS_ONE_BIT),
};

static const access_descr_map_t  eint_access_descr_map [] =
{
    {
        .reg_start    = REG_NAME (STA_0),
        .reg_end      = REG_NAME (D0EN_6) + REG_SIZE,
        .access_descr = eint_access_descr_0
    },
    {
        .reg_start    = REG_NAME (RAW_STA_0),
        .reg_end      = REG_NAME (RAW_STA_7) + REG_SIZE,
        .access_descr = eint_access_descr_1
    }
};

static const irq_descr_map_t  eint_irq_status_map [] =
{
    {
        .reg  = REG_NAME (STA_0),
        .size = REG_SIZE,
        .mask = 0xffffffff,
    },
    {
        .reg  = REG_NAME (STA_1),
        .size = REG_SIZE,
        .mask = 0xffffffff,
    },
    {
        .reg  = REG_NAME (STA_2),
        .size = REG_SIZE,
        .mask = 0xffffffff,
    },
    {
        .reg  = REG_NAME (STA_3),
        .size = REG_SIZE,
        .mask = 0xffffffff,
    },
    {
        .reg  = REG_NAME (STA_4),
        .size = REG_SIZE,
        .mask = 0xffffffff,
    },
    {
        .reg  = REG_NAME (STA_5),
        .size = REG_SIZE,
        .mask = 0xffffffff,
    },
    {
        .reg  = REG_NAME (STA_6),
        .size = REG_SIZE,
        .mask = 0xffffffff,
    },
    {
        .reg  = REG_NAME (STA_7),
        .size = REG_SIZE,
        .mask = 0xffffffff,
    },
};

/* The layout of the EINT blocks of the MediaTek SoCs that the engine     */
/* supports: the register set that Linux calls generic (mtk-eint.c).      */
const eint_layout_t mtk_eint_generic_layout =
{
    .access_descr_map = eint_access_descr_map,
    .irq_status_map   = eint_irq_status_map,

    .access_descr_map_size = ARRAY_SIZE (eint_access_descr_map),
    .irq_status_map_size   = ARRAY_SIZE (eint_irq_status_map),
    .reg_size              = EINT_SIZE,

    .mask_set_reg = EINT_OFFSET_MASK_SET_0,
};


static spinlock_t lock;

static void* virt_addr = NULL;

/* The block's address, as the root cell names it. */
static unsigned long block_phys = 0;

static bool write_reported = false;
static bool subword_reported = false;

static const eint_layout_t*  config_descr = NULL;
static u16                   irq_id = 0;


static void handle_ro_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr);
static void handle_wo_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr);
static void handle_rw_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr);

static enum mmio_result eint_handle_access (void*                arg,
                                            struct mmio_access*  mmio);

static u32 addr_to_bitmap (struct mmio_access*  mmio,
                           access_descr_t       access_descr);

static struct cell* irq_target (u16  irq);

static int get_phys_addr (struct cell*    cell,
                          unsigned long*  phys_addr);
                         

/* The bits of the cell's EINTs in the register that access_descr names. */
static u32 addr_to_bitmap (struct mmio_access*  mmio,
                           access_descr_t       access_descr)
{
    u32          idx = get_access_dist_idx (access_descr);
    struct cell* cell = this_cell ();


    if ((get_access_num_of_bits (access_descr) != ACCESS_ONE_BIT) ||
        (idx >= ARRAY_SIZE (cell->arch.eint_bitmap)))
    {
        return (0);
    }

    return (cell->arch.eint_bitmap [idx]);
}

static void handle_ro_access (struct mmio_access*  mmio,
                              access_descr_t       access_descr)
{
	if (! (mmio->is_write))
	{
        u32 bitmap = addr_to_bitmap (mmio, access_descr);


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
        u32 bitmap = addr_to_bitmap (mmio, access_descr);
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
    	u32 bitmap = addr_to_bitmap (mmio, access_descr);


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

static struct cell* irq_target (u16  irq)
{
    u32          eint_sta;
    size_t       idx = 0;
    struct cell* cell;


    if ((virt_addr == NULL)               ||
        (irq != irq_id))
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

int mtk_eint_init (const eint_layout_t*  eint_config_descr,
                   u16                   eint_irq_id)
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
        irq_id = eint_irq_id;

        /* Only register an IRQ handler for a non-zero IRQ ID. */
        if (eint_irq_id != 0)
        {
            ret = irqchip_register_shared_irq (eint_irq_id, irq_target);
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