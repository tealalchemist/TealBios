// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/runtime/memory.h>
#include <ee/types.h>

enum
{
    QUADWORD_BYTES = 16,
    QUADWORD_MASK = QUADWORD_BYTES - 1
};

// LQ and SQ ignore the low four address bits, so both addresses must be
// 16-byte aligned.
static inline void copy_quadword(void *destination, const void *source)
{
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "lq $8, 0(%0)\n\t"
                     "sq $8, 0(%1)\n\t"
                     ".set pop"
                     :: "r"(source), "r"(destination) : "$8", "memory");
}

void *memcpy(void *destination, const void *source, usize size)
{
    u8 *to = destination;
    const u8 *from = source;

    // Quadword copies need both addresses at the same offset within 16 bytes.
    if ((((uptr)to ^ (uptr)from) & QUADWORD_MASK) == 0)
    {
        while (size != 0 && ((uptr)to & QUADWORD_MASK) != 0)
        {
            *to++ = *from++;
            --size;
        }

        while (size >= QUADWORD_BYTES)
        {
            copy_quadword(to, from);
            to += QUADWORD_BYTES;
            from += QUADWORD_BYTES;
            size -= QUADWORD_BYTES;
        }
    }

    while (size-- != 0)
    {
        *to++ = *from++;
    }

    return destination;
}

void *memset(void *destination, int value, usize size)
{
    u8 *bytes = destination;
    const u8 fill = (u8)value;

    while (size != 0 && ((uptr)bytes & QUADWORD_MASK) != 0)
    {
        *bytes++ = fill;
        --size;
    }

    if (size >= QUADWORD_BYTES)
    {
        qword pattern;

        for (u32 index = 0; index < QUADWORD_BYTES; ++index)
        {
            pattern.bytes[index] = fill;
        }

        while (size >= QUADWORD_BYTES)
        {
            copy_quadword(bytes, &pattern);
            bytes += QUADWORD_BYTES;
            size -= QUADWORD_BYTES;
        }
    }

    while (size-- != 0)
    {
        *bytes++ = fill;
    }

    return destination;
}
