// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

enum
{
    EE_DMAC_VIF0 = 0x10008000,
    EE_DMAC_VIF1 = 0x10009000,
    EE_DMAC_GIF = 0x1000a000,
    EE_DMAC_FROM_IPU = 0x1000b000,
    EE_DMAC_TO_IPU = 0x1000b400,
    EE_DMAC_SIF0 = 0x1000c000,
    EE_DMAC_SIF1 = 0x1000c400,
    EE_DMAC_SIF2 = 0x1000c800,
    EE_DMAC_FROM_SPR = 0x1000d000,
    EE_DMAC_TO_SPR = 0x1000d400,
    EE_DMAC_CTRL = 0x1000e000,
    EE_DMAC_STAT = 0x1000e010,
    EE_DMAC_PCR = 0x1000e020,
    EE_DMAC_SQWC = 0x1000e030,
    EE_DMAC_RBSR = 0x1000e040,
    EE_DMAC_RBOR = 0x1000e050,
    EE_DMAC_STADR = 0x1000e060
};

#define EE_DMAC_CHCR(channel) ((uptr)(channel) + 0x00)
#define EE_DMAC_MADR(channel) ((uptr)(channel) + 0x10)
#define EE_DMAC_QWC(channel)  ((uptr)(channel) + 0x20)
#define EE_DMAC_TADR(channel) ((uptr)(channel) + 0x30)
#define EE_DMAC_ASR0(channel) ((uptr)(channel) + 0x40)
#define EE_DMAC_ASR1(channel) ((uptr)(channel) + 0x50)
#define EE_DMAC_SADR(channel) ((uptr)(channel) + 0x80)

enum
{
    EE_DMAC_CHCR_DIRECTION_TO_DEVICE = 1u << 0,
    EE_DMAC_CHCR_CHAIN_MODE = 1u << 2,
    EE_DMAC_CHCR_TAG_TRANSFER = 1u << 6,
    EE_DMAC_CHCR_START = 1u << 8
};

// Channel numbers, which select bits in D_STAT.
enum
{
    EE_DMAC_CHANNEL_VIF0 = 0,
    EE_DMAC_CHANNEL_VIF1 = 1,
    EE_DMAC_CHANNEL_GIF = 2,
    EE_DMAC_CHANNEL_FROM_IPU = 3,
    EE_DMAC_CHANNEL_TO_IPU = 4,
    EE_DMAC_CHANNEL_SIF0 = 5,
    EE_DMAC_CHANNEL_SIF1 = 6,
    EE_DMAC_CHANNEL_SIF2 = 7,
    EE_DMAC_CHANNEL_FROM_SPR = 8,
    EE_DMAC_CHANNEL_TO_SPR = 9,
};

// D_CTRL and D_STAT. The low half of D_STAT holds status bits that a 1
// clears; the high half holds the matching masks, which a 1 toggles.
enum
{
    EE_DMAC_CTRL_ENABLE = 1u << 0,
    EE_DMAC_STAT_STALL = 1u << 13,
    EE_DMAC_STAT_MFIFO_EMPTY = 1u << 14,
    EE_DMAC_STAT_BUS_ERROR = 1u << 15,
    EE_DMAC_STAT_MASK_SHIFT = 16,
};
