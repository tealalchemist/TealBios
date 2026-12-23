// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// iop_create_heap flags.
enum
{
    IOP_HEAP_GROWABLE = 1,
    IOP_HEAP_HIGH = 2,
};

enum
{
    // The handle passed in is not a heap.
    IOP_HEAP_ERROR_INVALID = -4,
};

void *iop_create_heap(int size, int flags);
void iop_delete_heap(void *heap);
void *iop_allocate_heap_memory(void *heap, usize size);
int iop_free_heap_memory(void *heap, void *memory);
int iop_heap_total_free_size(void *heap);
void iop_prepare_heap(void *memory, int size);
int iop_heap_chunk_free_size(void *memory);
