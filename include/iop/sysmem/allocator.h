// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <iop/sysmem/sysmem.h>

enum
{
    SYSMEM_MAX_BLOCKS = 256,
    SYSMEM_BLOCK_ALIGNMENT = 256,
};

struct sysmem_block
{
    u32 address;
    u32 size;
    u32 allocated;
};

struct sysmem_allocator
{
    u32 memory_size;
    u32 block_count;
    struct sysmem_block blocks[SYSMEM_MAX_BLOCKS];
};

int sysmem_allocator_initialize(struct sysmem_allocator *allocator,
                                u32 memory_size, u32 reserved_end);
u32 sysmem_allocator_allocate(struct sysmem_allocator *allocator,
                              u32 mode, u32 size, u32 address);
int sysmem_allocator_free(struct sysmem_allocator *allocator, u32 address);
u32 sysmem_allocator_max_free(const struct sysmem_allocator *allocator);
u32 sysmem_allocator_total_free(const struct sysmem_allocator *allocator);
u32 sysmem_allocator_block_address(const struct sysmem_allocator *allocator,
                                   u32 address);
u32 sysmem_allocator_block_size(const struct sysmem_allocator *allocator,
                                u32 address);
