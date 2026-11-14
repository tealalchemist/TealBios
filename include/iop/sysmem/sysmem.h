// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// iop_query_block_top_address returns the block address with
// IOP_SYSMEM_FREE_FLAG set when the block is free, or IOP_SYSMEM_NO_BLOCK.
enum
{
    IOP_SYSMEM_FREE_FLAG = 0x80000000,
    IOP_SYSMEM_NO_BLOCK = 0xffffffff,
};

// Where iop_allocate_system_memory places a block: the lowest or highest free
// space that fits, or exactly at the given address.
enum
{
    IOP_ALLOCATE_LOW = 0,
    IOP_ALLOCATE_HIGH = 1,
    IOP_ALLOCATE_AT_ADDRESS = 2,
};

extern int iop_kernel_printf(const char *format, ...);
void *iop_allocate_system_memory(int mode, unsigned int size, void *address);
int iop_free_system_memory(void *address);
unsigned int iop_query_memory_size();
void *iop_query_block_top_address(void *address);
int iop_query_block_size(void *address);
