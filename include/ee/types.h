// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

typedef unsigned int u128 __attribute__((mode(TI)));

typedef union qword
{
    u128 quadword;
    struct
    {
        u64 low;
        u64 high;
    };
    u64 words[2];
    u32 dwords[4];
    u16 halfwords[8];
    u8 bytes[16];
} qword ALIGN(16);

STATIC_ASSERT(sizeof(qword) == 16, "EE qword size changed");
STATIC_ASSERT(ALIGNOF(qword) == 16, "EE qword alignment changed");
