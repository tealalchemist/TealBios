// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/sysmem/allocator.h>

static u32 align_up(u32 value)
{
    return (value + SYSMEM_BLOCK_ALIGNMENT - 1)
         & ~(SYSMEM_BLOCK_ALIGNMENT - 1);
}

static int insert_block(struct sysmem_allocator *allocator, u32 index,
                        struct sysmem_block block)
{
    u32 cursor;

    if (allocator->block_count >= SYSMEM_MAX_BLOCKS)
    {
        return -1;
    }

    cursor = allocator->block_count;

    while (cursor > index)
    {
        allocator->blocks[cursor] = allocator->blocks[cursor - 1];
        --cursor;
    }

    allocator->blocks[index] = block;
    ++allocator->block_count;
    return 0;
}

static void erase_block(struct sysmem_allocator *allocator, u32 index)
{
    while (index + 1 < allocator->block_count)
    {
        allocator->blocks[index] = allocator->blocks[index + 1];
        ++index;
    }

    --allocator->block_count;
}

int sysmem_allocator_initialize(struct sysmem_allocator *allocator,
                                u32 memory_size, u32 reserved_end)
{
    u32 index;

    if (allocator == 0)
    {
        return -1;
    }

    memory_size &= ~(SYSMEM_BLOCK_ALIGNMENT - 1);
    reserved_end = align_up(reserved_end);

    if (reserved_end == 0 || reserved_end >= memory_size)
    {
        return -1;
    }

    allocator->memory_size = memory_size;
    allocator->block_count = 2;
    allocator->blocks[0].address = 0;
    allocator->blocks[0].size = reserved_end;
    allocator->blocks[0].allocated = 1;
    allocator->blocks[1].address = reserved_end;
    allocator->blocks[1].size = memory_size - reserved_end;
    allocator->blocks[1].allocated = 0;

    for (index = 2; index < SYSMEM_MAX_BLOCKS; ++index)
    {
        allocator->blocks[index].address = 0;
        allocator->blocks[index].size = 0;
        allocator->blocks[index].allocated = 0;
    }

    return (int)reserved_end;
}

static u32 allocate_from_block(struct sysmem_allocator *allocator, u32 index,
                               u32 address, u32 size)
{
    struct sysmem_block original = allocator->blocks[index];
    u32 prefix = address - original.address;
    u32 suffix = original.size - prefix - size;
    u32 required = (prefix != 0) + (suffix != 0);

    struct sysmem_block allocated =
    {
        .address = address,
        .size = size,
        .allocated = 1,
    };

    if (allocator->block_count + required > SYSMEM_MAX_BLOCKS)
    {
        return 0;
    }

    if (prefix == 0)
    {
        allocator->blocks[index] = allocated;
    }
    else
    {
        allocator->blocks[index].size = prefix;
        ++index;

        if (insert_block(allocator, index, allocated) < 0)
        {
            return 0;
        }
    }

    if (suffix != 0)
    {
        struct sysmem_block trailing =
        {
            .address = address + size,
            .size = suffix,
            .allocated = 0,
        };

        if (insert_block(allocator, index + 1, trailing) < 0)
        {
            return 0;
        }
    }

    return address;
}

u32 sysmem_allocator_allocate(struct sysmem_allocator *allocator,
                              u32 mode, u32 size, u32 address)
{
    u32 rounded;
    u32 index;
    u32 selected = SYSMEM_MAX_BLOCKS;
    u32 selected_address = 0;

    if (allocator == 0 || mode > IOP_ALLOCATE_AT_ADDRESS || size == 0
        || size > 0xffffffff - (SYSMEM_BLOCK_ALIGNMENT - 1))
    {
        return 0;
    }

    rounded = align_up(size);

    if (mode == IOP_ALLOCATE_AT_ADDRESS)
    {
        if ((address & (SYSMEM_BLOCK_ALIGNMENT - 1)) != 0 || address > allocator->memory_size)
        {
            return 0;
        }

        if (rounded > allocator->memory_size - address)
        {
            return 0;
        }

        for (index = 0; index < allocator->block_count; ++index)
        {
            const struct sysmem_block *block = &allocator->blocks[index];

            if (!block->allocated && address >= block->address && address - block->address <= block->size)
            {
                if (rounded <= block->size - (address - block->address))
                {
                    selected = index;
                    selected_address = address;
                    break;
                }
            }
        }
    }
    else
    {
        for (index = 0; index < allocator->block_count; ++index)
        {
            const struct sysmem_block *block = &allocator->blocks[index];

            if (!block->allocated && block->size >= rounded)
            {
                selected = index;

                if (mode == IOP_ALLOCATE_LOW)
                {
                    selected_address = block->address;
                }
                else
                {
                    selected_address = block->address + block->size - rounded;
                }

                if (mode == IOP_ALLOCATE_LOW)
                {
                    break;
                }
            }
        }
    }

    if (selected == SYSMEM_MAX_BLOCKS)
    {
        return 0;
    }

    return allocate_from_block(allocator, selected, selected_address, rounded);
}

int sysmem_allocator_free(struct sysmem_allocator *allocator, u32 address)
{
    u32 index;

    if (allocator == 0 || (address & (SYSMEM_BLOCK_ALIGNMENT - 1)) != 0)
    {
        return -1;
    }

    for (index = 1; index < allocator->block_count; ++index)
    {
        if (allocator->blocks[index].address == address && allocator->blocks[index].allocated)
        {
            break;
        }
    }

    if (index == allocator->block_count)
    {
        return -1;
    }

    allocator->blocks[index].allocated = 0;

    if (index + 1 < allocator->block_count && !allocator->blocks[index + 1].allocated)
    {
        allocator->blocks[index].size += allocator->blocks[index + 1].size;
        erase_block(allocator, index + 1);
    }

    if (index > 0 && !allocator->blocks[index - 1].allocated)
    {
        allocator->blocks[index - 1].size += allocator->blocks[index].size;
        erase_block(allocator, index);
    }

    return 0;
}

u32 sysmem_allocator_max_free(const struct sysmem_allocator *allocator)
{
    u32 largest = 0;
    u32 index;

    for (index = 0; index < allocator->block_count; ++index)
    {
        if (!allocator->blocks[index].allocated && allocator->blocks[index].size > largest)
        {
            largest = allocator->blocks[index].size;
        }
    }

    return largest;
}

u32 sysmem_allocator_total_free(const struct sysmem_allocator *allocator)
{
    u32 total = 0;
    u32 index;

    for (index = 0; index < allocator->block_count; ++index)
    {
        if (!allocator->blocks[index].allocated)
        {
            total += allocator->blocks[index].size;
        }
    }

    return total;
}

static const struct sysmem_block *find_block(
    const struct sysmem_allocator *allocator, u32 address)
{
    u32 index;

    for (index = 0; index < allocator->block_count; ++index)
    {
        const struct sysmem_block *block = &allocator->blocks[index];

        if (address >= block->address && address - block->address < block->size)
        {
            return block;
        }
    }

    return 0;
}

u32 sysmem_allocator_block_address(const struct sysmem_allocator *allocator,
                                   u32 address)
{
    const struct sysmem_block *block = find_block(allocator, address);

    if (block == 0)
    {
        return IOP_SYSMEM_NO_BLOCK;
    }

    u32 free_flag;

    if (block->allocated)
    {
        free_flag = 0;
    }
    else
    {
        free_flag = IOP_SYSMEM_FREE_FLAG;
    }

    return block->address | free_flag;
}

u32 sysmem_allocator_block_size(const struct sysmem_allocator *allocator,
                                u32 address)
{
    const struct sysmem_block *block = find_block(allocator, address);

    if (block == 0)
    {
        return IOP_SYSMEM_NO_BLOCK;
    }

    u32 free_flag;

    if (block->allocated)
    {
        free_flag = 0;
    }
    else
    {
        free_flag = IOP_SYSMEM_FREE_FLAG;
    }

    return block->size | free_flag;
}
