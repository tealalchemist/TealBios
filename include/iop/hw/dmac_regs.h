// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// Register addresses, usable from assembly.
#define IOP_DMAC_DPCR             0xbf8010f0
#define IOP_DMAC_DICR             0xbf8010f4
#define IOP_DMAC_DPCR2            0xbf801570
#define IOP_DMAC_DICR2            0xbf801574
#define IOP_DMAC_ENABLE           0xbf801578
#define IOP_DMAC_INTERRUPT_ENABLE 0xbf80157c
#define IOP_DMAC_DPCR3            0xbf8015f0

#define IOP_DMAC_SIF2_MADR 0xbf8010a0
#define IOP_DMAC_SIF2_BCR  0xbf8010a4
#define IOP_DMAC_SIF2_CHCR 0xbf8010a8
#define IOP_DMAC_CDVD_MADR 0xbf8010b0
#define IOP_DMAC_CDVD_BCR  0xbf8010b4
#define IOP_DMAC_CDVD_CHCR 0xbf8010b8
#define IOP_DMAC_SIF0_MADR 0xbf801520
#define IOP_DMAC_SIF0_BCR  0xbf801524
#define IOP_DMAC_SIF0_CHCR 0xbf801528
#define IOP_DMAC_SIF0_TADR 0xbf80152c
#define IOP_DMAC_SIF1_MADR 0xbf801530
#define IOP_DMAC_SIF1_BCR  0xbf801534
#define IOP_DMAC_SIF1_CHCR 0xbf801538
