// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <ee/hw/cop0_regs.h>

// The cycle counter (Count).
static inline u32 ee_cop0_read_count()
{
    u32 value;
    __asm__ volatile("mfc0 %0, $9" : "=r"(value));
    return value;
}

static inline u32 ee_cop0_read_status()
{
    u32 value;
    __asm__ volatile("mfc0 %0, $12" : "=r"(value));
    return value;
}

// sync.p makes the new Status take effect before the next instruction.
static inline void ee_cop0_write_status(u32 value)
{
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "mtc0 %0, $12\n\t"
                     "sync.p\n\t"
                     ".set pop"
                     :: "r"(value) : "memory");
}
