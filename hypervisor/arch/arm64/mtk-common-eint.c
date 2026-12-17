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
#include <jailhouse/string.h>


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

/* The debounce registers: word n holds EINTs 4n to 4n + 3, 8 bits each. */
#define DBNC_DESCR(_type, _idx)  ACCESS_DESCR_WITH_IDX (_, _idx, _type, ACCESS_EIGHT_BITS)

/* Access descriptor for the debounce control registers */
static const access_descr_t eint_access_descr_dbnc_ctrl [] =
{
    /* 0x0500 */ DBNC_DESCR (ACCESS_RO, 0), DBNC_DESCR (ACCESS_RO, 1), DBNC_DESCR (ACCESS_RO, 2), DBNC_DESCR (ACCESS_RO, 3),
    /* 0x0510 */ DBNC_DESCR (ACCESS_RO, 4), DBNC_DESCR (ACCESS_RO, 5), DBNC_DESCR (ACCESS_RO, 6), DBNC_DESCR (ACCESS_RO, 7),
    /* 0x0520 */ DBNC_DESCR (ACCESS_RO, 8), DBNC_DESCR (ACCESS_RO, 9), DBNC_DESCR (ACCESS_RO, 10), DBNC_DESCR (ACCESS_RO, 11),
    /* 0x0530 */ DBNC_DESCR (ACCESS_RO, 12), DBNC_DESCR (ACCESS_RO, 13), DBNC_DESCR (ACCESS_RO, 14), DBNC_DESCR (ACCESS_RO, 15),
    /* 0x0540 */ DBNC_DESCR (ACCESS_RO, 16), DBNC_DESCR (ACCESS_RO, 17), DBNC_DESCR (ACCESS_RO, 18), DBNC_DESCR (ACCESS_RO, 19),
    /* 0x0550 */ DBNC_DESCR (ACCESS_RO, 20), DBNC_DESCR (ACCESS_RO, 21), DBNC_DESCR (ACCESS_RO, 22), DBNC_DESCR (ACCESS_RO, 23),
    /* 0x0560 */ DBNC_DESCR (ACCESS_RO, 24), DBNC_DESCR (ACCESS_RO, 25), DBNC_DESCR (ACCESS_RO, 26), DBNC_DESCR (ACCESS_RO, 27),
    /* 0x0570 */ DBNC_DESCR (ACCESS_RO, 28), DBNC_DESCR (ACCESS_RO, 29), DBNC_DESCR (ACCESS_RO, 30), DBNC_DESCR (ACCESS_RO, 31),
    /* 0x0580 */ DBNC_DESCR (ACCESS_RO, 32), DBNC_DESCR (ACCESS_RO, 33), DBNC_DESCR (ACCESS_RO, 34), DBNC_DESCR (ACCESS_RO, 35),
    /* 0x0590 */ DBNC_DESCR (ACCESS_RO, 36), DBNC_DESCR (ACCESS_RO, 37), DBNC_DESCR (ACCESS_RO, 38), DBNC_DESCR (ACCESS_RO, 39),
    /* 0x05a0 */ DBNC_DESCR (ACCESS_RO, 40), DBNC_DESCR (ACCESS_RO, 41), DBNC_DESCR (ACCESS_RO, 42), DBNC_DESCR (ACCESS_RO, 43),
    /* 0x05b0 */ DBNC_DESCR (ACCESS_RO, 44), DBNC_DESCR (ACCESS_RO, 45), DBNC_DESCR (ACCESS_RO, 46), DBNC_DESCR (ACCESS_RO, 47),
    /* 0x05c0 */ DBNC_DESCR (ACCESS_RO, 48), DBNC_DESCR (ACCESS_RO, 49), DBNC_DESCR (ACCESS_RO, 50), DBNC_DESCR (ACCESS_RO, 51),
    /* 0x05d0 */ DBNC_DESCR (ACCESS_RO, 52), DBNC_DESCR (ACCESS_RO, 53), DBNC_DESCR (ACCESS_RO, 54), DBNC_DESCR (ACCESS_RO, 55),
    /* 0x05e0 */ DBNC_DESCR (ACCESS_RO, 56), DBNC_DESCR (ACCESS_RO, 57), DBNC_DESCR (ACCESS_RO, 58), DBNC_DESCR (ACCESS_RO, 59),
    /* 0x05f0 */ DBNC_DESCR (ACCESS_RO, 60), DBNC_DESCR (ACCESS_RO, 61), DBNC_DESCR (ACCESS_RO, 62), DBNC_DESCR (ACCESS_RO, 63),
};

/* Access descriptor for the debounce set registers */
static const access_descr_t eint_access_descr_dbnc_set [] =
{
    /* 0x0600 */ DBNC_DESCR (ACCESS_WO, 0), DBNC_DESCR (ACCESS_WO, 1), DBNC_DESCR (ACCESS_WO, 2), DBNC_DESCR (ACCESS_WO, 3),
    /* 0x0610 */ DBNC_DESCR (ACCESS_WO, 4), DBNC_DESCR (ACCESS_WO, 5), DBNC_DESCR (ACCESS_WO, 6), DBNC_DESCR (ACCESS_WO, 7),
    /* 0x0620 */ DBNC_DESCR (ACCESS_WO, 8), DBNC_DESCR (ACCESS_WO, 9), DBNC_DESCR (ACCESS_WO, 10), DBNC_DESCR (ACCESS_WO, 11),
    /* 0x0630 */ DBNC_DESCR (ACCESS_WO, 12), DBNC_DESCR (ACCESS_WO, 13), DBNC_DESCR (ACCESS_WO, 14), DBNC_DESCR (ACCESS_WO, 15),
    /* 0x0640 */ DBNC_DESCR (ACCESS_WO, 16), DBNC_DESCR (ACCESS_WO, 17), DBNC_DESCR (ACCESS_WO, 18), DBNC_DESCR (ACCESS_WO, 19),
    /* 0x0650 */ DBNC_DESCR (ACCESS_WO, 20), DBNC_DESCR (ACCESS_WO, 21), DBNC_DESCR (ACCESS_WO, 22), DBNC_DESCR (ACCESS_WO, 23),
    /* 0x0660 */ DBNC_DESCR (ACCESS_WO, 24), DBNC_DESCR (ACCESS_WO, 25), DBNC_DESCR (ACCESS_WO, 26), DBNC_DESCR (ACCESS_WO, 27),
    /* 0x0670 */ DBNC_DESCR (ACCESS_WO, 28), DBNC_DESCR (ACCESS_WO, 29), DBNC_DESCR (ACCESS_WO, 30), DBNC_DESCR (ACCESS_WO, 31),
    /* 0x0680 */ DBNC_DESCR (ACCESS_WO, 32), DBNC_DESCR (ACCESS_WO, 33), DBNC_DESCR (ACCESS_WO, 34), DBNC_DESCR (ACCESS_WO, 35),
    /* 0x0690 */ DBNC_DESCR (ACCESS_WO, 36), DBNC_DESCR (ACCESS_WO, 37), DBNC_DESCR (ACCESS_WO, 38), DBNC_DESCR (ACCESS_WO, 39),
    /* 0x06a0 */ DBNC_DESCR (ACCESS_WO, 40), DBNC_DESCR (ACCESS_WO, 41), DBNC_DESCR (ACCESS_WO, 42), DBNC_DESCR (ACCESS_WO, 43),
    /* 0x06b0 */ DBNC_DESCR (ACCESS_WO, 44), DBNC_DESCR (ACCESS_WO, 45), DBNC_DESCR (ACCESS_WO, 46), DBNC_DESCR (ACCESS_WO, 47),
    /* 0x06c0 */ DBNC_DESCR (ACCESS_WO, 48), DBNC_DESCR (ACCESS_WO, 49), DBNC_DESCR (ACCESS_WO, 50), DBNC_DESCR (ACCESS_WO, 51),
    /* 0x06d0 */ DBNC_DESCR (ACCESS_WO, 52), DBNC_DESCR (ACCESS_WO, 53), DBNC_DESCR (ACCESS_WO, 54), DBNC_DESCR (ACCESS_WO, 55),
    /* 0x06e0 */ DBNC_DESCR (ACCESS_WO, 56), DBNC_DESCR (ACCESS_WO, 57), DBNC_DESCR (ACCESS_WO, 58), DBNC_DESCR (ACCESS_WO, 59),
    /* 0x06f0 */ DBNC_DESCR (ACCESS_WO, 60), DBNC_DESCR (ACCESS_WO, 61), DBNC_DESCR (ACCESS_WO, 62), DBNC_DESCR (ACCESS_WO, 63),
};

/* Access descriptor for the debounce clear registers */
static const access_descr_t eint_access_descr_dbnc_clr [] =
{
    /* 0x0700 */ DBNC_DESCR (ACCESS_WO, 0), DBNC_DESCR (ACCESS_WO, 1), DBNC_DESCR (ACCESS_WO, 2), DBNC_DESCR (ACCESS_WO, 3),
    /* 0x0710 */ DBNC_DESCR (ACCESS_WO, 4), DBNC_DESCR (ACCESS_WO, 5), DBNC_DESCR (ACCESS_WO, 6), DBNC_DESCR (ACCESS_WO, 7),
    /* 0x0720 */ DBNC_DESCR (ACCESS_WO, 8), DBNC_DESCR (ACCESS_WO, 9), DBNC_DESCR (ACCESS_WO, 10), DBNC_DESCR (ACCESS_WO, 11),
    /* 0x0730 */ DBNC_DESCR (ACCESS_WO, 12), DBNC_DESCR (ACCESS_WO, 13), DBNC_DESCR (ACCESS_WO, 14), DBNC_DESCR (ACCESS_WO, 15),
    /* 0x0740 */ DBNC_DESCR (ACCESS_WO, 16), DBNC_DESCR (ACCESS_WO, 17), DBNC_DESCR (ACCESS_WO, 18), DBNC_DESCR (ACCESS_WO, 19),
    /* 0x0750 */ DBNC_DESCR (ACCESS_WO, 20), DBNC_DESCR (ACCESS_WO, 21), DBNC_DESCR (ACCESS_WO, 22), DBNC_DESCR (ACCESS_WO, 23),
    /* 0x0760 */ DBNC_DESCR (ACCESS_WO, 24), DBNC_DESCR (ACCESS_WO, 25), DBNC_DESCR (ACCESS_WO, 26), DBNC_DESCR (ACCESS_WO, 27),
    /* 0x0770 */ DBNC_DESCR (ACCESS_WO, 28), DBNC_DESCR (ACCESS_WO, 29), DBNC_DESCR (ACCESS_WO, 30), DBNC_DESCR (ACCESS_WO, 31),
    /* 0x0780 */ DBNC_DESCR (ACCESS_WO, 32), DBNC_DESCR (ACCESS_WO, 33), DBNC_DESCR (ACCESS_WO, 34), DBNC_DESCR (ACCESS_WO, 35),
    /* 0x0790 */ DBNC_DESCR (ACCESS_WO, 36), DBNC_DESCR (ACCESS_WO, 37), DBNC_DESCR (ACCESS_WO, 38), DBNC_DESCR (ACCESS_WO, 39),
    /* 0x07a0 */ DBNC_DESCR (ACCESS_WO, 40), DBNC_DESCR (ACCESS_WO, 41), DBNC_DESCR (ACCESS_WO, 42), DBNC_DESCR (ACCESS_WO, 43),
    /* 0x07b0 */ DBNC_DESCR (ACCESS_WO, 44), DBNC_DESCR (ACCESS_WO, 45), DBNC_DESCR (ACCESS_WO, 46), DBNC_DESCR (ACCESS_WO, 47),
    /* 0x07c0 */ DBNC_DESCR (ACCESS_WO, 48), DBNC_DESCR (ACCESS_WO, 49), DBNC_DESCR (ACCESS_WO, 50), DBNC_DESCR (ACCESS_WO, 51),
    /* 0x07d0 */ DBNC_DESCR (ACCESS_WO, 52), DBNC_DESCR (ACCESS_WO, 53), DBNC_DESCR (ACCESS_WO, 54), DBNC_DESCR (ACCESS_WO, 55),
    /* 0x07e0 */ DBNC_DESCR (ACCESS_WO, 56), DBNC_DESCR (ACCESS_WO, 57), DBNC_DESCR (ACCESS_WO, 58), DBNC_DESCR (ACCESS_WO, 59),
    /* 0x07f0 */ DBNC_DESCR (ACCESS_WO, 60), DBNC_DESCR (ACCESS_WO, 61), DBNC_DESCR (ACCESS_WO, 62), DBNC_DESCR (ACCESS_WO, 63),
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
    },
    {
        .reg_start    = REG_NAME (DBNC_3_0),
        .reg_end      = REG_NAME (DBNC_3_0) + (64 * REG_SIZE),
        .access_descr = eint_access_descr_dbnc_ctrl
    },
    {
        .reg_start    = REG_NAME (DBNC_SET_3_0),
        .reg_end      = REG_NAME (DBNC_SET_3_0) + (64 * REG_SIZE),
        .access_descr = eint_access_descr_dbnc_set
    },
    {
        .reg_start    = REG_NAME (DBNC_CLR_3_0),
        .reg_end      = REG_NAME (DBNC_CLR_3_0) + (64 * REG_SIZE),
        .access_descr = eint_access_descr_dbnc_clr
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

    .sta_reg      = EINT_OFFSET_STA_0,
    .ack_reg      = EINT_OFFSET_ACK_0,
    .mask_reg     = EINT_OFFSET_MASK_0,
    .mask_clr_reg = EINT_OFFSET_MASK_CLR_0,
    .sens_reg     = EINT_OFFSET_SENS_0,
};


static spinlock_t lock;

/*
 * The EINT blocks, as the root cell's entries name them: each distinct
 * address is a block, in the order in which it first appears. The words
 * of all blocks follow each other in a cell's eint_bitmap: block b has the
 * words first to first + words - 1, as many as its status words that
 * hold a line the root cell names.
 */
static struct
{
    unsigned long  phys;
    void*          virt;
    unsigned int   first;
    unsigned int   words;
}   blocks [MTK_EINT_MAX_BLOCKS];

static unsigned int num_blocks = 0;

/* The EINTs that the root cell's entries name, in the same words. */
static u32 lines [sizeof (((struct arch_cell*) 0)->eint_bitmap) / sizeof (u32)];

static bool write_reported = false;
static bool subword_reported = false;

static const eint_layout_t*  config_descr = NULL;
static u16                   irq_id = 0;


static void handle_ro_access (unsigned int         block,
                              struct mmio_access*  mmio,
                              access_descr_t       access_descr);
static void handle_wo_access (unsigned int         block,
                              struct mmio_access*  mmio,
                              access_descr_t       access_descr);
static void handle_rw_access (unsigned int         block,
                              struct mmio_access*  mmio,
                              access_descr_t       access_descr);

static enum mmio_result eint_handle_access (void*                arg,
                                            struct mmio_access*  mmio);

static u32 addr_to_bitmap (unsigned int    block,
                           access_descr_t  access_descr);

static struct cell* irq_target (u16  irq);


static inline void* block_reg (unsigned int  block,
                               unsigned long reg)
{
    return ((void*) (((unsigned long) blocks [block].virt) + reg));
}

/* The index of the block at address, or -1. */
static int find_block (unsigned long  address)
{
    unsigned int b;


    for (b = 0; b < num_blocks; b++)
    {
        if (blocks [b].phys == address)
        {
            return ((int) b);
        }
    }

    return (-1);
}

/* The word of the register at reg that address is in, or -1. */
static int reg_word (unsigned int   block,
                     u32            reg,
                     unsigned long  address)
{
    if ((address < reg) ||
        (address >= (reg + (blocks [block].words * sizeof (u32)))))
    {
        return (-1);
    }

    return ((int) ((address - reg) / sizeof (u32)));
}

/*
 * A cell's EINT that is pending and unmasked when the EINT IRQ is handed to
 * the cell is masked until the cell completes it, so that the IRQ is free
 * for all others meanwhile (irqchip_register_shared_irq ()). It is "shown"
 * until the cell acknowledges it, masks it or unmasks it. An edge EINT is
 * unmasked at the acknowledge. A level EINT is "acked" then, and unmasked
 * when the cell ends its interrupt (irq_end ()), so that it fires again only
 * if its source is still asserted. An EINT still shown when the cell ends
 * its interrupt is delivered again, so an interrupt of the cell is on its
 * way or in it while it shows one. The cell sees a held EINT as unmasked, a
 * shown one as pending, an acked one as not pending.
 */
static void hold_view (unsigned int         block,
                       struct mmio_access*  mmio)
{
    struct cell*  cell = this_cell ();
    unsigned int  i;
    int           w;


    if (cell == &root_cell)
    {
        return;
    }

    w = reg_word (block, config_descr->sta_reg, mmio->address);
    if (w >= 0)
    {
        i = blocks [block].first + (unsigned int) w;
        mmio->value &= ~(cell->arch.eint_acked [i]);
        mmio->value |= cell->arch.eint_shown [i];
        return;
    }

    w = reg_word (block, config_descr->mask_reg, mmio->address);
    if (w >= 0)
    {
        i = blocks [block].first + (unsigned int) w;
        mmio->value &= ~(cell->arch.eint_shown [i] | cell->arch.eint_acked [i]);
    }
}

/* A cell's write of the bits in mmio->value, done, under the lock. */
static void hold_write (unsigned int         block,
                        struct mmio_access*  mmio)
{
    struct cell*  cell = this_cell ();
    unsigned int  i;
    u32           bits, level;
    int           w;


    if (cell == &root_cell)
    {
        return;
    }

    w = reg_word (block, config_descr->ack_reg, mmio->address);
    if (w >= 0)
    {
        i = blocks [block].first + (unsigned int) w;
        bits = mmio->value & cell->arch.eint_shown [i];
        if (bits == 0)
        {
            return;
        }

        cell->arch.eint_shown [i] &= ~bits;

        level = bits & mmio_read32 (block_reg (block, config_descr->sens_reg + (w * sizeof (u32))));
        cell->arch.eint_acked [i] |= level;

        if ((bits & ~level) != 0)
        {
            mmio_write32 (block_reg (block, config_descr->mask_clr_reg + (w * sizeof (u32))),
                          bits & ~level);
        }
        return;
    }

    /* The cell's own mask or unmask ends the hold. */
    w = reg_word (block, config_descr->mask_set_reg, mmio->address);
    if (w < 0)
    {
        w = reg_word (block, config_descr->mask_clr_reg, mmio->address);
    }
    if (w >= 0)
    {
        i = blocks [block].first + (unsigned int) w;
        cell->arch.eint_shown [i] &= ~(mmio->value);
        cell->arch.eint_acked [i] &= ~(mmio->value);
    }
}

/* The cell has ended the EINT IRQ: unmask its acked EINTs. It gets the IRQ */
/* again, on this CPU, if it still has a shown EINT.                          */
static bool irq_end (u16           irq,
                     struct cell*  cell)
{
    unsigned int b, w, i;
    bool         again = false;


    spin_lock (&lock);

    for (b = 0; b < num_blocks; b++)
    {
        for (w = 0; w < blocks [b].words; w++)
        {
            i = blocks [b].first + w;
            if (cell->arch.eint_acked [i] != 0)
            {
                mmio_write32 (block_reg (b, config_descr->mask_clr_reg + (w * sizeof (u32))),
                              cell->arch.eint_acked [i]);
                cell->arch.eint_acked [i] = 0;
            }
            if (cell->arch.eint_shown [i] != 0)
            {
                again = true;
            }
        }
    }

    spin_unlock (&lock);

    return (again);
}

/* A cell that is reset or destroyed holds no EINT any more. */
static void drop_hold (struct cell*  cell)
{
    spin_lock (&lock);

    memset (cell->arch.eint_shown, 0, sizeof (cell->arch.eint_shown));
    memset (cell->arch.eint_acked, 0, sizeof (cell->arch.eint_acked));

    spin_unlock (&lock);
}

/* The bits of the cell's EINTs in the register that access_descr names. */
static u32 addr_to_bitmap (unsigned int    block,
                           access_descr_t  access_descr)
{
    u32          idx = get_access_dist_idx (access_descr);
    struct cell* cell = this_cell ();
    u32          owned, fields = 0;
    unsigned int n;


    switch (get_access_num_of_bits (access_descr))
    {
        case ACCESS_ONE_BIT:
            if (idx >= blocks [block].words)
            {
                return (0);
            }
            return (cell->arch.eint_bitmap [blocks [block].first + idx]);

        case ACCESS_EIGHT_BITS:
            /* Word idx holds the EINTs 4 * idx to 4 * idx + 3. */
            if ((idx / 8) >= blocks [block].words)
            {
                return (0);
            }
            owned = cell->arch.eint_bitmap [blocks [block].first + (idx / 8)] >> ((idx % 8) * 4);
            for (n = 0; n < 4; n++)
            {
                if ((owned & (1 << n)) != 0)
                {
                    fields |= 0xffU << (n * 8);
                }
            }
            return (fields);

        default:
            return (0);
    }
}

static void handle_ro_access (unsigned int         block,
                              struct mmio_access*  mmio,
                              access_descr_t       access_descr)
{
	if (! (mmio->is_write))
	{
        u32 bitmap = addr_to_bitmap (block, access_descr);


        if (bitmap != 0)
        {
            mmio_perform_access (blocks [block].virt, mmio);

      		/* Only allow the bits for which access is allowed. */
	    	mmio->value &= bitmap;

            hold_view (block, mmio);
        }
        else
        {
            mmio->value = 0;
        }
    }
}

static void handle_wo_access (unsigned int         block,
                              struct mmio_access*  mmio,
                              access_descr_t       access_descr)
{
	if (mmio->is_write)
	{
        u32 bitmap = addr_to_bitmap (block, access_descr);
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
            mmio_perform_access (blocks [block].virt, mmio);
            hold_write (block, mmio);
            spin_unlock (&lock);
        }
        else if ((asked != 0)                 &&
                 (this_cell () != &root_cell) &&
                 (! (this_cell ()->arch.mtk_dropped_reported & MTK_UNIT_EINT_FOREIGN)))
        {
            /* A write that names only bits of others changes nothing: */
            /* reported once per cell and unit, as a driver's mistake.  */
            printk ("EINT: cell \"%s\" writes only bits it does not own, ignored (0x%lx)\n",
                    this_cell ()->config->name, blocks [block].phys + mmio->address);
            this_cell ()->arch.mtk_dropped_reported |= MTK_UNIT_EINT_FOREIGN;
        }
    }
}

static void handle_rw_access (unsigned int         block,
                              struct mmio_access*  mmio,
                              access_descr_t       access_descr)
{
    if (! (mmio->is_write))
    {
        handle_ro_access (block, mmio, access_descr);
    }
    else
    {
    	u32 bitmap = addr_to_bitmap (block, access_descr);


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
	        mmio_perform_access (blocks [block].virt, &curr_mmio);

            mmio->value |= (curr_mmio.value & ~ (bitmap));

            mmio_perform_access (blocks [block].virt, mmio);
        	spin_unlock (&lock);
        }
    }
}

static enum mmio_result eint_handle_access (void*                arg,
                                            struct mmio_access*  mmio)
{
    unsigned int   block = (unsigned int) (unsigned long) arg;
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
				        mmio->size, blocks [block].phys + mmio->address);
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
            handle_ro_access (block, mmio, access_descr);
            break;

        case ACCESS_WO:
            handle_wo_access (block, mmio, access_descr);
            break;

        case ACCESS_RW:
            handle_rw_access (block, mmio, access_descr);
            break;

        default:
	    	/* The remaing EINT accesses shall only be performed by the root cell. */
            if (this_cell () == &root_cell)
			{
				/* The root cell may read them, but not write them: */
				/* they may control pins of other cells.            */
				if (! (mmio->is_write))
				{
					mmio_perform_access (blocks [block].virt, mmio);
				}
				else if (! write_reported)
				{
					printk ("EINT: root cell writes to undescribed registers ignored (0x%lx)\n",
					        blocks [block].phys + mmio->address);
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
					        this_cell ()->config->name, blocks [block].phys + mmio->address);
					this_cell ()->arch.mtk_dropped_reported |= MTK_UNIT_EINT;
				}
			}
			break;
	}

	return (MMIO_HANDLED);
}

/*
 * The cell that gets the EINT IRQ: the blocks are read in their order, and
 * in the first status word with a pending EINT that the root cell's entries
 * name, the first cell of the cell list that owns one wins. The list
 * starts with the root cell.
 */
static struct cell* irq_target (u16  irq)
{
    u32          eint_sta = 0, held;
    unsigned int b, w = 0;
    struct cell* cell;


    if ((num_blocks == 0) ||
        (irq != irq_id))
	{
        return (NULL);
    }

    for (b = 0; b < num_blocks; b++)
    {
        for (w = 0; w < blocks [b].words; w++)
        {
            /* Find the source for the EINT interrupt. */
            eint_sta = mmio_read32 (block_reg (b, config_descr->irq_status_map [w].reg)) &
                       config_descr->irq_status_map [w].mask &
                       lines [blocks [b].first + w];
            if (eint_sta != 0)
            {
                /* Only unmasked ones, so never one of a cell's hold. */
                eint_sta &= ~mmio_read32 (block_reg (b, config_descr->mask_reg + (w * sizeof (u32))));
            }
            if (eint_sta != 0)
            {
                break;
            }
        }

        if (eint_sta != 0)
        {
            break;
        }
    }

    if (eint_sta == 0)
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
        if ((cell->arch.eint_bitmap [blocks [b].first + w] & eint_sta) != 0)
        {
            /* Found a cell which can handle this EINT interrupt. */
            break;
        }
    }

    /* A failed cell no longer handles its EINTs. Mask them, so that they */
    /* do not keep the EINT IRQ asserted until the cell is destroyed.     */
    if ((cell != NULL) && (cell->failed))
    {
        mmio_write32 (block_reg (b, config_descr->mask_set_reg + (w * sizeof (u32))),
                      cell->arch.eint_bitmap [blocks [b].first + w] & eint_sta);
        return (NULL);
    }

    if ((cell == NULL) || (cell == &root_cell))
    {
        /* NULL lets the standard IRQ handler do the work. */
        return (cell);
    }

    /* Hand the IRQ over: the cell's pending EINTs are masked until it has */
    /* completed them. Those it masked itself meanwhile are not held.      */
    spin_lock (&lock);
    held = cell->arch.eint_bitmap [blocks [b].first + w] & eint_sta &
           ~mmio_read32 (block_reg (b, config_descr->mask_reg + (w * sizeof (u32))));
    if (held != 0)
    {
        cell->arch.eint_shown [blocks [b].first + w] |= held;
        mmio_write32 (block_reg (b, config_descr->mask_set_reg + (w * sizeof (u32))), held);
    }
    spin_unlock (&lock);

    return ((held != 0) ? cell : NULL);
}

/* Mask the EINTs in bitmap, which change their owner. */
static void mask_eints (const u32*  bitmap)
{
	unsigned int b, w;


	for (b = 0; b < num_blocks; b++)
	{
		for (w = 0; w < blocks [b].words; w++)
		{
			if (bitmap [blocks [b].first + w] != 0)
			{
				mmio_write32 (block_reg (b, config_descr->mask_set_reg + (w * sizeof (u32))),
				              bitmap [blocks [b].first + w]);
			}
		}
	}
}

/*
 * Takes the blocks from the root cell's entries: their addresses, their
 * order, how many status words each has, and the EINTs named.
 */
static int find_blocks (void)
{
	const struct jailhouse_vendor_resource* vendor;
	unsigned int                            cnt, b, pos, words;
	int                                     found;


	FOR_EACH_VENDOR (vendor, root_cell.config, cnt)
	{
		if (vendor->type != JAILHOUSE_VENDOR_MTK_EINT)
		{
			continue;
		}

		if (mtk_check_vendor_base (root_cell.config, vendor,
		                           config_descr->irq_status_map_size * BITS_PER_U32) != 0)
		{
			return (-EINVAL);
		}

		found = find_block (vendor->address);
		if (found < 0)
		{
			if (num_blocks >= MTK_EINT_MAX_BLOCKS)
			{
				printk ("ERROR: more than %u EINT blocks\n", (unsigned int) MTK_EINT_MAX_BLOCKS);
				return (-E2BIG);
			}
			found = (int) num_blocks;
			blocks [num_blocks].phys = vendor->address;
			num_blocks++;
		}

		/* A block has as many words as its last EINT named needs. */
		for (pos = 0; pos < ARRAY_SIZE (vendor->bitmap); pos++)
		{
			words = (vendor->base / BITS_PER_U32) + pos + 1;
			if ((vendor->bitmap [pos] != 0) &&
			    (blocks [found].words < words))
			{
				blocks [found].words = words;
			}
		}
	}

	words = 0;
	for (b = 0; b < num_blocks; b++)
	{
		blocks [b].first = words;
		words += blocks [b].words;
	}

	if (words > ARRAY_SIZE (lines))
	{
		printk ("ERROR: the EINT blocks have %u status words, more than %u\n",
		        words, (unsigned int) (ARRAY_SIZE (lines)));
		return (-E2BIG);
	}

	FOR_EACH_VENDOR (vendor, root_cell.config, cnt)
	{
		if (vendor->type != JAILHOUSE_VENDOR_MTK_EINT)
		{
			continue;
		}

		b = (unsigned int) find_block (vendor->address);
		for (pos = 0; pos < ARRAY_SIZE (vendor->bitmap); pos++)
		{
			if (vendor->bitmap [pos] != 0)
			{
				lines [blocks [b].first + (vendor->base / BITS_PER_U32) + pos] |= vendor->bitmap [pos];
			}
		}
	}

	return (0);
}

int mtk_eint_cell_init (struct cell*  cell)
{
	unsigned int                   pos, cnt, b, word;
	int                            found;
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
		if (mtk_check_vendor_base (cell->config, vendor,
		                           config_descr->irq_status_map_size * BITS_PER_U32) != 0)
		{
			return (-EINVAL);
		}

		/* An entry names one of the blocks of the root cell. */
		found = find_block (vendor->address);
		if (found < 0)
		{
			printk ("ERROR: Cell \"%s\": EINT entry for 0x%lx, which is no "
			        "EINT block of the root cell\n", cell->config->name,
			        (unsigned long) vendor->address);
			return (-EINVAL);
		}

		/* Copy the EINT entries. Words beyond the block's hold no EINT */
		/* of the root cell, so a cell cannot take one there.           */
		for (pos = 0; pos < ARRAY_SIZE (vendor->bitmap); pos++)
		{
			word = (vendor->base / BITS_PER_U32) + pos;
			if (vendor->bitmap [pos] == 0)
			{
				continue;
			}
			if (word >= blocks [found].words)
			{
				return (-EBUSY);
			}
			cell->arch.eint_bitmap [blocks [found].first + word] |= vendor->bitmap [pos];
		}
	}

	/* Every cell gets every block, mediated: one that names no EINT of a */
	/* block reads 0 there, and its writes are dropped and reported.      */
	for (b = 0; b < num_blocks; b++)
	{
		int ret = mtk_check_cell (cell, blocks [b].phys, config_descr->reg_size,
		                          &cell->arch.eint_bitmap [blocks [b].first],
		                          &root_cell.arch.eint_bitmap [blocks [b].first],
		                          blocks [b].words);

		if (ret != 0)
		{
			return (ret);
		}
	}

	for (b = 0; b < num_blocks; b++)
	{
	   	/* Register handler. */
		mmio_region_register (cell, blocks [b].phys, config_descr->reg_size,
		                      eint_handle_access, (void*) (unsigned long) b);
	}

    /* And lastly, remove the EINT entries from the root cell. */
	if (cell != &root_cell)
	{
		for (pos = 0; pos < ARRAY_SIZE (cell->arch.eint_bitmap); pos++)
		{
			root_cell.arch.eint_bitmap [pos] &= ~(cell->arch.eint_bitmap [pos]);
		}

		mask_eints (cell->arch.eint_bitmap);
    }

	return (0);
}

void mtk_eint_cell_exit (struct cell*  cell)
{
	unsigned int pos;


	if ((config_descr != NULL) &&
        (cell != &root_cell))
	{
		mask_eints (cell->arch.eint_bitmap);
		drop_hold (cell);

		/* Return the EINT entries to the root cell, those that the */
		/* root cell's entries name.                                */
		for (pos = 0; pos < ARRAY_SIZE (cell->arch.eint_bitmap); pos++)
		{
			root_cell.arch.eint_bitmap [pos] |= cell->arch.eint_bitmap [pos] & lines [pos];
		}
	}
}

/* A cell that is shut down, or started again in place, keeps its EINT    */
/* entries. Its EINTs must not stay unmasked meanwhile: its CPUs are      */
/* parked and take no interrupt. They are masked, and no longer held.     */
void mtk_eint_cell_reset (struct cell*  cell)
{
	if ((config_descr != NULL) &&
	    (cell != &root_cell)   &&
	    (num_blocks != 0))
	{
		mask_eints (cell->arch.eint_bitmap);
		drop_hold (cell);
	}
}

/*
 * One region per EINT block for every cell: the blocks that the root
 * cell's entries name. This is also asked for the root cell before the
 * units are initialized, so it is counted from the root cell's entries.
 */
unsigned int mtk_eint_mmio_count_regions (struct cell*  cell)
{
	const struct jailhouse_vendor_resource* vendor;
	const struct jailhouse_vendor_resource* other;
	unsigned int                            cnt, n, count = 0;


	FOR_EACH_VENDOR (vendor, root_cell.config, cnt)
	{
		if (vendor->type != JAILHOUSE_VENDOR_MTK_EINT)
		{
			continue;
		}

		/* Count an address at its first entry. */
		FOR_EACH_VENDOR (other, root_cell.config, n)
		{
			if (other == vendor)
			{
				count++;
				break;
			}
			if ((other->type == JAILHOUSE_VENDOR_MTK_EINT) &&
			    (other->address == vendor->address))
			{
				break;
			}
		}
	}

	return (count);
}

int mtk_eint_init (const eint_layout_t*  eint_config_descr,
                   u16                   eint_irq_id)
{
	int          ret = 0;
	unsigned int b;


    if (eint_config_descr == NULL)
    {
        return (-EINVAL);
    }

    /* The cells' vendor entries are handled here, see mtk_check_vendor_types (). */
    vendor_resources_handled = true;

	if (config_descr == NULL)
	{
        /* The blocks are taken from the root cell's entries once. */
        config_descr = eint_config_descr;
        irq_id = eint_irq_id;

        ret = find_blocks ();

        /* Create hypervisor paging for EINT access. */
        for (b = 0; (ret == 0) && (b < num_blocks); b++)
        {
            blocks [b].virt = paging_map_device (blocks [b].phys, config_descr->reg_size);
            if (blocks [b].virt == NULL)
            {
                ret = -ENOMEM;
            }
        }

        /* Only register an IRQ handler for a non-zero IRQ ID. */
        if ((ret == 0) && (eint_irq_id != 0))
        {
            ret = irqchip_register_shared_irq (eint_irq_id, irq_target,
                                               SHARED_IRQ_MASKED, irq_end);
        }

        /* Initialize the root cell. The shared IRQ stays registered if */
        /* this fails: the hypervisor setup fails anyway.               */
        if (ret == 0)
        {
    	    ret = mtk_eint_cell_init (&root_cell);
        }

    	if (ret != 0)
	    {
		    /* Cleanup. */
            mtk_eint_shutdown ();

            return (ret);
	    }
    }

	return (ret);
}

void mtk_eint_shutdown (void)
{
    unsigned int b;


    if (config_descr != NULL)
    {
        /* The shared IRQ goes with the hypervisor. */

        for (b = 0; b < num_blocks; b++)
        {
            if (blocks [b].virt != NULL)
            {
                paging_unmap_device (blocks [b].phys, blocks [b].virt, config_descr->reg_size);
            }
        }

        memset (blocks, 0, sizeof (blocks));
        memset (lines, 0, sizeof (lines));
        num_blocks = 0;
        config_descr = NULL;
        irq_id = 0;
    }
}
