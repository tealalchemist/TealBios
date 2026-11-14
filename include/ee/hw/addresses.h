// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

#define EE_UNCACHED_SEGMENT ((uptr)0x20000000u)
#define EE_KSEG1 ((uptr)0xa0000000u)
#define EE_PHYSICAL_MASK ((uptr)0x1fffffffu)

#define EE_DMAC_BASE ((uptr)0x10008000u)
#define EE_SIF_BASE  ((uptr)0x1000f200u)
#define EE_GIF_BASE  ((uptr)0x10003000u)
#define EE_GIF_FIFO  ((uptr)0x10006000u)
#define EE_GS_BASE   ((uptr)0x12000000u)
#define EE_GS_CSR_BASE ((uptr)0x12001000u)
#define EE_OSD_DEVICE_BASE ((uptr)0x1a000000u)

// The same user memory, bypassing the data cache.
static inline void *ee_uncached(const volatile void *address)
{
    return (void *)((uptr)address | EE_UNCACHED_SEGMENT);
}

// Kernel uncached view of a physical address.
static inline uptr ee_kseg1(uptr address)
{
    return address | EE_KSEG1;
}

static inline u32 ee_physical(uptr address)
{
    return (u32)(address & EE_PHYSICAL_MASK);
}
