// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

// FILEIO and MCSERV split a read into EE memory at 16-byte boundaries. The
// aligned middle goes to its destination by DMA; the unaligned head and tail
// come back in this block for the EE to copy into place.
enum
{
    UNALIGNED_READ_ALIGNMENT = 16,
};

struct unaligned_read_data
{
    u32 head_size;
    u32 tail_size;
    u32 head_destination;
    u32 tail_destination;
    u8 head[UNALIGNED_READ_ALIGNMENT];
    u8 tail[UNALIGNED_READ_ALIGNMENT];
};

STATIC_ASSERT(sizeof(struct unaligned_read_data) == 48, "unaligned read data size changed");

static inline bool unaligned_read_is_aligned(u32 address)
{
    return (address & (UNALIGNED_READ_ALIGNMENT - 1)) == 0;
}

// Bytes from address to the next 16-byte boundary.
static inline u32 unaligned_read_head_size(u32 address)
{
    return (0u - address) & (UNALIGNED_READ_ALIGNMENT - 1);
}
