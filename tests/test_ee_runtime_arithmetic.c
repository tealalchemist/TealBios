// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// Checks the EE runtime's 64-bit multiply against the host's.

#include <common/types.h>

s64 __muldi3(s64 left, s64 right);

// xorshift64: a fixed sequence of varied 64-bit values.
static u64 next_value(u64 *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return *state;
}

static int check(u64 left, u64 right)
{
    return (u64)__muldi3((s64)left, (s64)right) == left * right;
}

int main()
{
    static const u64 edges[] =
    {
        0, 1, 2, 0xffffffffull, 0x100000000ull, 0x7fffffffffffffffull,
        0x8000000000000000ull, 0xffffffffffffffffull,
    };

    for (u32 left = 0; left < sizeof(edges) / sizeof(edges[0]); ++left)
    {
        for (u32 right = 0; right < sizeof(edges) / sizeof(edges[0]); ++right)
        {
            if (!check(edges[left], edges[right]))
            {
                return 1;
            }
        }
    }

    u64 state = 0x9e3779b97f4a7c15ull;

    for (u32 index = 0; index < 1000000; ++index)
    {
        const u64 left = next_value(&state);
        const u64 right = next_value(&state);

        if (!check(left, right) || !check(left & 0xffffffffull, (u64)(s64)(s32)right))
        {
            return 2;
        }
    }

    return 0;
}
