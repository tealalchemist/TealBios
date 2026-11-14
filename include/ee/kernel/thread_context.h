// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/kernel/thread_layout.h>
#include <ee/types.h>

struct thread_context
{
    qword registers[32];
    u64 hi;
    u64 lo;
    u64 hi1;
    u64 lo1;
    u32 sa;
    u32 pc;
    u32 status;
};
struct thread_fpu_context
{
    u32 fpr[32];
    u32 fcsr;
    u32 acc;
    u32 reserved[2];
};
STATIC_ASSERT(sizeof(struct thread_fpu_context) == THREAD_FPU_CONTEXT_SIZE,
              "Thread FPU context layout changed");
STATIC_ASSERT(sizeof(struct thread_context) == THREAD_CONTEXT_SIZE,
              "Thread context layout changed");
