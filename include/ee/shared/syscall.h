// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// Syscall wrappers for EE code. The number goes in $v1, arguments in $a0-$a3
// and the result comes back in $v0.

// A syscall can run a C handler, which may change any caller-saved register.
#define EE_CALLER_SAVED_REGISTERS \
    "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15", "$24", "$25", "hi", "lo"

static inline s32 ee_syscall0(s32 number)
{
    register s32 result __asm__("$2");
    register s32 syscall_number __asm__("$3") = number;
    __asm__ volatile("syscall"
                     : "=r"(result), "+r"(syscall_number)
                     :
                     : "$4", "$5", "$6", "$7", EE_CALLER_SAVED_REGISTERS, "memory");
    return result;
}

static inline s32 ee_syscall1(s32 number, uptr argument0)
{
    register s32 result __asm__("$2");
    register s32 syscall_number __asm__("$3") = number;
    register uptr first __asm__("$4") = argument0;
    __asm__ volatile("syscall"
                     : "=r"(result), "+r"(syscall_number), "+r"(first)
                     :
                     : "$5", "$6", "$7", EE_CALLER_SAVED_REGISTERS, "memory");
    return result;
}

static inline s32 ee_syscall2(s32 number, uptr argument0, uptr argument1)
{
    register s32 result __asm__("$2");
    register s32 syscall_number __asm__("$3") = number;
    register uptr first __asm__("$4") = argument0;
    register uptr second __asm__("$5") = argument1;
    __asm__ volatile("syscall"
                     : "=r"(result), "+r"(syscall_number), "+r"(first), "+r"(second)
                     :
                     : "$6", "$7", EE_CALLER_SAVED_REGISTERS, "memory");
    return result;
}

static inline s32 ee_syscall3(s32 number, uptr argument0, uptr argument1, uptr argument2)
{
    register s32 result __asm__("$2");
    register s32 syscall_number __asm__("$3") = number;
    register uptr first __asm__("$4") = argument0;
    register uptr second __asm__("$5") = argument1;
    register uptr third __asm__("$6") = argument2;
    __asm__ volatile("syscall"
                     : "=r"(result), "+r"(syscall_number), "+r"(first), "+r"(second), "+r"(third)
                     :
                     : "$7", EE_CALLER_SAVED_REGISTERS, "memory");
    return result;
}

static inline s32 ee_syscall4(s32 number, uptr argument0, uptr argument1, uptr argument2, uptr argument3)
{
    register s32 result __asm__("$2");
    register s32 syscall_number __asm__("$3") = number;
    register uptr first __asm__("$4") = argument0;
    register uptr second __asm__("$5") = argument1;
    register uptr third __asm__("$6") = argument2;
    register uptr fourth __asm__("$7") = argument3;
    __asm__ volatile("syscall"
                     : "=r"(result), "+r"(syscall_number), "+r"(first), "+r"(second), "+r"(third),
                       "+r"(fourth)
                     :
                     : EE_CALLER_SAVED_REGISTERS, "memory");
    return result;
}
