// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/sysmem/allocator.h>

enum page_state
{
    PAGE_FREE = 0,
    PAGE_START = 1,
    PAGE_CONTINUATION = 2,
};

// Rayman 3 exhausts 256 block descriptors before requesting its movie buffer.
// Two bits per allocation unit represent every possible block in IOP memory.
static u32 page_count(const struct sysmem_allocator *allocator)
{
    return allocator->memory_size / SYSMEM_BLOCK_ALIGNMENT;
}

u32 sysmem_allocator_storage_size(u32 memory_size)
{
    return ((memory_size / SYSMEM_BLOCK_ALIGNMENT + 15) / 16) * sizeof(u32);
}

static u32 get_page(const struct sysmem_allocator *allocator, u32 page)
{
    return (allocator->page_map[page / 16] >> ((page % 16) * 2)) & 3;
}

static void set_page(struct sysmem_allocator *allocator, u32 page, u32 state)
{
    u32 shift = (page % 16) * 2;
    u32 *word = &allocator->page_map[page / 16];
    *word = (*word & ~(3u << shift)) | (state << shift);
}

static u32 run_end(const struct sysmem_allocator *allocator, u32 page, u32 state)
{
    u32 limit = page_count(allocator);
    u32 repeated = state * 0x55555555u;

    while (page < limit)
    {
        if (page % 16 == 0 && limit - page >= 16 && allocator->page_map[page / 16] == repeated)
        {
            page += 16;
        }
        else if (get_page(allocator, page) == state)
        {
            ++page;
        }
        else
        {
            break;
        }
    }

    return page;
}

static u32 block_end(const struct sysmem_allocator *allocator, u32 page)
{
    if (get_page(allocator, page) == PAGE_FREE)
    {
        return run_end(allocator, page, PAGE_FREE);
    }

    return run_end(allocator, page + 1, PAGE_CONTINUATION);
}

static void set_range(struct sysmem_allocator *allocator, u32 start, u32 end, u32 state)
{
    while (start < end)
    {
        if (start % 16 == 0 && end - start >= 16)
        {
            allocator->page_map[start / 16] = state * 0x55555555u;
            start += 16;
        }
        else
        {
            set_page(allocator, start++, state);
        }
    }
}

int sysmem_allocator_initialize(struct sysmem_allocator *allocator,
                                u32 memory_size, u32 reserved_end, u32 *page_map)
{
    memory_size &= ~(SYSMEM_BLOCK_ALIGNMENT - 1);

    if (!allocator || !page_map || !reserved_end || reserved_end >= memory_size
        || reserved_end > 0xffffffffu - 255)
    {
        return -1;
    }

    reserved_end = (reserved_end + 255) & ~255u;

    if (reserved_end >= memory_size)
    {
        return -1;
    }

    allocator->memory_size = memory_size;
    allocator->block_count = 2;
    allocator->page_map = page_map;

    for (u32 i = 0; i < sysmem_allocator_storage_size(memory_size) / sizeof(u32); ++i)
    {
        page_map[i] = 0;
    }

    set_page(allocator, 0, PAGE_START);
    set_range(allocator, 1, reserved_end / 256, PAGE_CONTINUATION);
    return (int)reserved_end;
}

u32 sysmem_allocator_allocate(struct sysmem_allocator *allocator,
                              u32 mode, u32 size, u32 address)
{
    if (!allocator || mode > IOP_ALLOCATE_AT_ADDRESS || !size || size > allocator->memory_size)
    {
        return 0;
    }

    u32 pages = (size + 255) / 256;
    u32 selected = 0;
    u32 prefix = 0;
    u32 suffix = 0;

    if (mode == IOP_ALLOCATE_AT_ADDRESS && (address % 256 || address >= allocator->memory_size))
    {
        return 0;
    }

    for (u32 page = 0; page < page_count(allocator);)
    {
        u32 end = block_end(allocator, page);

        if (get_page(allocator, page) == PAGE_FREE && end - page >= pages)
        {
            u32 candidate = page;

            if (mode == IOP_ALLOCATE_HIGH)
            {
                candidate = end - pages;
            }
            else if (mode == IOP_ALLOCATE_AT_ADDRESS)
            {
                candidate = address / 256;
            }

            if (candidate >= page && candidate <= end - pages)
            {
                selected = candidate;
                prefix = candidate - page;
                suffix = end - candidate - pages;

                if (mode != IOP_ALLOCATE_HIGH)
                {
                    break;
                }
            }
        }

        page = end;
    }

    if (!selected)
    {
        return 0;
    }

    set_page(allocator, selected, PAGE_START);
    set_range(allocator, selected + 1, selected + pages, PAGE_CONTINUATION);
    allocator->block_count += (prefix != 0) + (suffix != 0);
    return selected * 256;
}

int sysmem_allocator_free(struct sysmem_allocator *allocator, u32 address)
{
    if (!allocator || !address || address % 256 || address >= allocator->memory_size)
    {
        return -1;
    }

    u32 page = address / 256;

    if (get_page(allocator, page) != PAGE_START)
    {
        return -1;
    }

    u32 end = block_end(allocator, page);
    allocator->block_count -= get_page(allocator, page - 1) == PAGE_FREE;
    allocator->block_count -= end < page_count(allocator) && get_page(allocator, end) == PAGE_FREE;
    set_range(allocator, page, end, PAGE_FREE);
    return 0;
}

u32 sysmem_allocator_max_free(const struct sysmem_allocator *allocator)
{
    u32 largest = 0;

    for (u32 page = 0; page < page_count(allocator);)
    {
        u32 end = block_end(allocator, page);

        if (get_page(allocator, page) == PAGE_FREE && end - page > largest)
        {
            largest = end - page;
        }

        page = end;
    }

    return largest * 256;
}

u32 sysmem_allocator_total_free(const struct sysmem_allocator *allocator)
{
    u32 total = 0;

    for (u32 page = 0; page < page_count(allocator);)
    {
        u32 end = block_end(allocator, page);

        if (get_page(allocator, page) == PAGE_FREE)
        {
            total += end - page;
        }

        page = end;
    }

    return total * 256;
}

static u32 block_start(const struct sysmem_allocator *allocator, u32 page)
{
    if (get_page(allocator, page) == PAGE_FREE)
    {
        while (page && get_page(allocator, page - 1) == PAGE_FREE)
        {
            --page;
        }
    }
    else
    {
        while (page && get_page(allocator, page) == PAGE_CONTINUATION)
        {
            --page;
        }
    }

    return page;
}

// IOP_SYSMEM_FREE_FLAG for a free block, which the query results carry.
static u32 free_flag(const struct sysmem_allocator *allocator, u32 page)
{
    if (get_page(allocator, page) == PAGE_FREE)
    {
        return IOP_SYSMEM_FREE_FLAG;
    }

    return 0;
}

u32 sysmem_allocator_block_address(const struct sysmem_allocator *allocator, u32 address)
{
    if (address >= allocator->memory_size)
    {
        return IOP_SYSMEM_NO_BLOCK;
    }

    u32 page = block_start(allocator, address / 256);
    return page * 256 | free_flag(allocator, page);
}

u32 sysmem_allocator_block_size(const struct sysmem_allocator *allocator, u32 address)
{
    if (address >= allocator->memory_size)
    {
        return IOP_SYSMEM_NO_BLOCK;
    }

    u32 page = block_start(allocator, address / 256);
    u32 size = (block_end(allocator, page) - page) * 256;
    return size | free_flag(allocator, page);
}
