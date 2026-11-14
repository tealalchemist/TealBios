// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/shared/unaligned_read.h>

#include <ee/hw/addresses.h>
#include <ipc/unaligned_read.h>

static void copy_to_uncached(u32 destination, const volatile u8 *source, u32 size)
{
    for (u32 index = 0; index < size; ++index)
    {
        *(volatile u8 *)ee_uncached((void *)(uptr)(destination + index)) = source[index];
    }
}

bool ee_finish_unaligned_read(const void *data)
{
    // The IOP wrote the block by DMA, so read it around the cache.
    const volatile struct unaligned_read_data *read = ee_uncached(data);
    const u32 head_size = read->head_size;
    const u32 tail_size = read->tail_size;

    if (head_size > UNALIGNED_READ_ALIGNMENT || tail_size > UNALIGNED_READ_ALIGNMENT)
    {
        return false;
    }

    copy_to_uncached(read->head_destination, read->head, head_size);
    copy_to_uncached(read->tail_destination, read->tail, tail_size);
    return true;
}
