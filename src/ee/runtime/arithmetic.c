// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/types.h>

// The R5900 has no 64-bit multiply, so GCC calls this for one. The low 64
// bits of a product are the same signed or unsigned. It is built from 32x32
// multiplies with 64-bit results, which MULTU gives directly.
s64 __muldi3(s64 left, s64 right);

s64 __muldi3(s64 left, s64 right)
{
    const u64 a = (u64)left;
    const u64 b = (u64)right;
    const u32 a_low = (u32)a;
    const u32 a_high = (u32)(a >> 32);
    const u32 b_low = (u32)b;
    const u32 b_high = (u32)(b >> 32);
    const u64 low = (u64)a_low * b_low;
    const u32 cross = a_low * b_high + a_high * b_low;
    return (s64)(low + ((u64)cross << 32));
}
