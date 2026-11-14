// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// Thread context sizes and offsets, shared with the kernel's assembly.
#define THREAD_CONTEXT_SIZE 560
#define THREAD_COUNT 256
// A new thread's stack holds its register context and a 112-byte caller area.
#define THREAD_STACK_RESERVE (THREAD_CONTEXT_SIZE + 112)
#define THREAD_FPU_CONTEXT_SIZE 144
#define THREAD_FCSR_OFFSET 128
#define THREAD_ACC_OFFSET 132
