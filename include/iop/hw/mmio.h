// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

static inline u8 iop_mmio_read8(uptr address)
{
    return *(volatile u8 *)address;
}

static inline u16 iop_mmio_read16(uptr address)
{
    return *(volatile u16 *)address;
}

static inline u32 iop_mmio_read32(uptr address)
{
    return *(volatile u32 *)address;
}

static inline void iop_mmio_write8(uptr address, u8 value)
{
    *(volatile u8 *)address = value;
}

static inline void iop_mmio_write16(uptr address, u16 value)
{
    *(volatile u16 *)address = value;
}

static inline void iop_mmio_write32(uptr address, u32 value)
{
    *(volatile u32 *)address = value;
}

// Writes, then reads the register back so the write reaches the device
// before execution continues.
static inline void iop_mmio_write32_sync(uptr address, u32 value)
{
    *(volatile u32 *)address = value;
    (void)*(volatile u32 *)address;
}
