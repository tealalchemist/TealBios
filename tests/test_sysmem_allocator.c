// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <stdio.h>

#include <iop/sysmem/allocator.h>

int main()
{
    struct sysmem_allocator allocator;
    u32 page_map[512];
    u32 first;
    u32 last;
    u32 fixed;

    if (sysmem_allocator_initialize(&allocator, 0x200000, 0x1800, page_map) != 0x1800)
    {
        return 1;
    }

    first = sysmem_allocator_allocate(&allocator, IOP_ALLOCATE_LOW, 1, 0);
    last = sysmem_allocator_allocate(&allocator, IOP_ALLOCATE_HIGH, 0x180, 0);
    fixed = sysmem_allocator_allocate(&allocator, IOP_ALLOCATE_AT_ADDRESS, 0x300, 0x10000);

    if (first != 0x1800 || last != 0x1ffe00 || fixed != 0x10000)
    {
        return 2;
    }

    if (sysmem_allocator_block_address(&allocator, 0x10123) != 0x10000)
    {
        return 3;
    }

    if (sysmem_allocator_block_size(&allocator, 0x10123) != 0x300)
    {
        return 3;
    }

    if (sysmem_allocator_free(&allocator, fixed) != 0 || sysmem_allocator_free(&allocator, fixed) == 0)
    {
        return 4;
    }

    if ((sysmem_allocator_block_address(&allocator, 0x10123) & IOP_SYSMEM_FREE_FLAG) == 0)
    {
        return 5;
    }

    if (sysmem_allocator_free(&allocator, first) != 0 || sysmem_allocator_free(&allocator, last) != 0)
    {
        return 6;
    }

    if (sysmem_allocator_total_free(&allocator) != 0x200000 - 0x1800)
    {
        return 7;
    }

    if (sysmem_allocator_max_free(&allocator) != 0x200000 - 0x1800)
    {
        return 7;
    }

    if (sysmem_allocator_allocate(&allocator, IOP_ALLOCATE_AT_ADDRESS, 0x100, 0x1801) != 0)
    {
        return 8;
    }

    if (sysmem_allocator_allocate(&allocator, 3, 0x100, 0) != 0)
    {
        return 8;
    }

    // Rayman 3 requests a streaming buffer after hundreds of small allocations.

    for (u32 i = 0; i < 512; ++i)
    {
        if (sysmem_allocator_allocate(&allocator, IOP_ALLOCATE_LOW, 1, 0) != 0x1800 + i * 256)
        {
            return 9;
        }
    }

    u32 stream = sysmem_allocator_allocate(&allocator, IOP_ALLOCATE_LOW, 0x28010, 0);

    if (stream != 0x21800 || sysmem_allocator_free(&allocator, stream) != 0)
    {
        return 10;
    }

    for (u32 i = 0; i < 512; ++i)
    {
        if (sysmem_allocator_free(&allocator, 0x1800 + i * 256) != 0)
        {
            return 11;
        }
    }

    if (allocator.block_count != 2 || sysmem_allocator_max_free(&allocator) != 0x200000 - 0x1800)
    {
        return 12;
    }

    puts("SYSMEM allocator: first/last/fixed/free/query validated");
    return 0;
}
