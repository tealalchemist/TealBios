// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <iop/hw/cop0_regs.h>

// Coprocessor 0 access for the IOP's R3000. An mfc0 result arrives one
// instruction late, so each read is followed by an sll that does nothing.

static inline u32 iop_cop0_read_status()
{
    u32 value;
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "mfc0 %0, $12\n\t"
                     "sll $zero, $zero, 0\n\t"
                     ".set pop"
                     : "=r"(value));
    return value;
}

static inline void iop_cop0_write_status(u32 value)
{
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "mtc0 %0, $12\n\t"
                     "sll $zero, $zero, 0\n\t"
                     "sll $zero, $zero, 0\n\t"
                     ".set pop"
                     :: "r"(value) : "memory");
}

static inline u32 iop_cop0_read_cause()
{
    u32 value;
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "mfc0 %0, $13\n\t"
                     "sll $zero, $zero, 0\n\t"
                     ".set pop"
                     : "=r"(value));
    return value;
}

static inline void iop_cop0_write_cause(u32 value)
{
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "mtc0 %0, $13\n\t"
                     "sll $zero, $zero, 0\n\t"
                     ".set pop"
                     :: "r"(value) : "memory");
}

// The processor ID (PRId).
static inline u32 iop_cop0_read_processor_id()
{
    u32 value;
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "mfc0 %0, $15\n\t"
                     "sll $zero, $zero, 0\n\t"
                     ".set pop"
                     : "=r"(value));
    return value;
}
