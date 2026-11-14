// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <iop/hw/dmac_regs.h>

enum
{
    IOP_DMAC_CHANNEL_COUNT = 13,
};

// Channel control (CHCR) bits. Bits 8 and 30 are named by position.
#define IOP_DMAC_CHCR_FROM_RAM   (1u << 0)
#define IOP_DMAC_CHCR_BIT8       (1u << 8)
#define IOP_DMAC_CHCR_MODE_SLICE (1u << 9)
#define IOP_DMAC_CHCR_MODE_CHAIN (3u << 9)
#define IOP_DMAC_CHCR_START      (1u << 24)
#define IOP_DMAC_CHCR_BIT30      (1u << 30)

// Priority control (DPCR) gives each channel a 4-bit slot: a priority, 0 the
// highest, and an enable bit.
#define IOP_DMAC_DPCR_PRIORITY        7u
#define IOP_DMAC_DPCR_PRIORITY_LOWEST 7u
#define IOP_DMAC_DPCR_ENABLE          8u
#define IOP_DMAC_DPCR_SLOT_BITS       4
// Interrupt control (DICR): per-channel fields of 7 bits. Writing 1 to a flag
// acknowledges it, so writes keep only the bits below the flags.
#define IOP_DMAC_DICR_CHANNEL_BITS   0x7fu
#define IOP_DMAC_DICR_BUS_ERROR      (1u << 15)
#define IOP_DMAC_DICR_ENABLE_SHIFT   16
#define IOP_DMAC_DICR_MASTER_ENABLE  (1u << 23)
#define IOP_DMAC_DICR_FLAG_SHIFT     24
#define IOP_DMAC_DICR_FLAGS          (IOP_DMAC_DICR_CHANNEL_BITS << IOP_DMAC_DICR_FLAG_SHIFT)
#define IOP_DMAC_DICR_SETTINGS       0x00ffffffu

#define IOP_DMAC_DPCR_FIELD(slot, value) ((u32)(value) << ((slot) * IOP_DMAC_DPCR_SLOT_BITS))
