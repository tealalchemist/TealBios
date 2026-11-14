// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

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

static inline void ee_sync()
{
    __asm__ volatile("sync" ::: "memory");
}

static inline void ee_sync_pipeline()
{
    __asm__ volatile("sync.p" ::: "memory");
}
