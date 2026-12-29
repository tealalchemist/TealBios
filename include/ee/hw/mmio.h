// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <ee/types.h>

static inline u32 ee_mmio_read32(uptr address)
{
    return *(volatile u32 *)address;
}

static inline void ee_mmio_write32(uptr address, u32 value)
{
    *(volatile u32 *)address = value;
}

static inline u64 ee_mmio_read64(uptr address)
{
    return *(volatile u64 *)address;
}

static inline void ee_mmio_write64(uptr address, u64 value)
{
    *(volatile u64 *)address = value;
}

// Writes one quadword from 16-byte aligned memory, as one 128-bit store. LQ
// ignores the low four address bits, so an unaligned value reads the wrong data.
static inline void ee_mmio_write128(uptr address, const void *value)
{
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "lq $8, 0(%0)\n\t"
                     "sq $8, 0(%1)\n\t"
                     ".set pop"
                     :: "r"(value), "r"(address) : "$8", "memory");
}

// Writes count quadwords from 16-byte aligned data to a FIFO.
static inline void ee_fifo_write(uptr fifo, const void *data, u32 count)
{
    const u8 *bytes = (const u8 *)data;

    for (u32 index = 0; index < count; ++index)
    {
        ee_mmio_write128(fifo, bytes + index * sizeof(qword));
    }
}

static inline void ee_sync()
{
    __asm__ volatile("sync" ::: "memory");
}

static inline void ee_sync_pipeline()
{
    __asm__ volatile("sync.p" ::: "memory");
}
