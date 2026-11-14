// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/shared/memory.h>

void *memcpy(void *destination, const void *source, usize size)
{
    u8 *to = destination;
    const u8 *from = source;

    while (size-- != 0)
    {
        *to++ = *from++;
    }

    return destination;
}

void *memset(void *destination, int value, usize size)
{
    u8 *bytes = destination;

    while (size-- != 0)
    {
        *bytes++ = (u8)value;
    }

    return destination;
}
