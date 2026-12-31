// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// HEAPLIB creates heaps in memory from SYSMEM and allocates within them.
// THREADMAN uses it.

#include <common/compiler.h>
#include <common/log.h>
#include <common/types.h>
#include <iop/heaplib/heaplib.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sysmem/sysmem.h>

enum
{
    HEAP_ALIGNMENT = 8,
    BLOCK_ALLOCATED = 1,
    BLOCK_MAGIC = 0x48424c4b,
    MINIMUM_BLOCK_SIZE = 24,
};

struct heap_block
{
    u32 size_and_flags;
    u32 previous_size;
    u32 magic;
    u32 reserved;
};

struct heap_arena
{
    struct heap_arena *next;
    struct heap_arena *previous;
    u32 size;
    u32 owned;
};

struct heap
{
    uptr magic;
    u32 growth_and_mode;
    struct heap_arena arenas;
};

struct iop_module_identity _irx_id =
{
    .name = "Heap_lib",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void *iop_heaplib_exports();

static usize align_up(usize value, usize alignment)
{
    return (value + alignment - 1) & ~(alignment - 1);
}

static int valid_heap(const struct heap *heap)
{
    return heap != 0 && heap->magic == (uptr)heap + 1;
}

static usize block_size(const struct heap_block *block)
{
    return block->size_and_flags & ~(u32)(HEAP_ALIGNMENT - 1);
}

static int block_is_allocated(const struct heap_block *block)
{
    return (block->size_and_flags & BLOCK_ALLOCATED) != 0;
}

static u8 *arena_end(struct heap_arena *arena)
{
    return (u8 *)arena + arena->size;
}

static struct heap_block *first_block(struct heap_arena *arena)
{
    return (struct heap_block *)(arena + 1);
}

static struct heap_block *next_block(struct heap_arena *arena,
                                     struct heap_block *block)
{
    u8 *next = (u8 *)block + block_size(block);

    if (next < arena_end(arena))
    {
        return (struct heap_block *)next;
    }

    return 0;
}

static int valid_arena(struct heap_arena *arena)
{
    if (arena == 0 || arena->size < sizeof(*arena) + MINIMUM_BLOCK_SIZE)
    {
        return 0;
    }

    struct heap_block *block = first_block(arena);
    usize previous = 0;

    while ((u8 *)block < arena_end(arena))
    {
        usize size = block_size(block);

        if (block->magic != BLOCK_MAGIC || block->previous_size != previous || size < sizeof(*block))
        {
            return 0;
        }

        if ((size & (HEAP_ALIGNMENT - 1)) != 0 || (u8 *)block + size > arena_end(arena))
        {
            return 0;
        }

        previous = size;
        block = (struct heap_block *)((u8 *)block + size);
    }

    return (u8 *)block == arena_end(arena);
}

void iop_prepare_heap(void *memory, int size)
{
    struct heap_arena *arena = memory;

    if (arena == 0 || size < (int)(sizeof(*arena) + MINIMUM_BLOCK_SIZE))
    {
        return;
    }

    usize usable = (usize)size & ~(usize)(HEAP_ALIGNMENT - 1);
    arena->next = arena;
    arena->previous = arena;
    arena->size = (u32)usable;
    arena->owned = 0;
    struct heap_block *block = first_block(arena);
    block->size_and_flags = (u32)(usable - sizeof(*arena));
    block->previous_size = 0;
    block->magic = BLOCK_MAGIC;
    block->reserved = 0;
}

static void insert_arena(struct heap *heap, struct heap_arena *arena)
{
    struct heap_arena *tail = heap->arenas.previous;
    arena->next = &heap->arenas;
    arena->previous = tail;
    tail->next = arena;
    heap->arenas.previous = arena;
}

static void remove_arena(struct heap_arena *arena)
{
    arena->previous->next = arena->next;
    arena->next->previous = arena->previous;
}

static void *allocate_from_arena(struct heap_arena *arena, usize requested)
{
    if (!valid_arena(arena))
    {
        return 0;
    }

    usize needed = align_up(requested, HEAP_ALIGNMENT) + sizeof(struct heap_block);

    if (needed < MINIMUM_BLOCK_SIZE)
    {
        needed = MINIMUM_BLOCK_SIZE;
    }

    for (struct heap_block *block = first_block(arena); block != 0; block = next_block(arena, block))
    {
        usize size = block_size(block);

        if (block_is_allocated(block) || size < needed)
        {
            continue;
        }

        usize remainder = size - needed;

        if (remainder >= MINIMUM_BLOCK_SIZE)
        {
            struct heap_block *split = (struct heap_block *)((u8 *)block + needed);
            split->size_and_flags = (u32)remainder;
            split->previous_size = (u32)needed;
            split->magic = BLOCK_MAGIC;
            split->reserved = 0;
            struct heap_block *after = next_block(arena, split);

            if (after != 0)
            {
                after->previous_size = (u32)remainder;
            }

            size = needed;
        }

        block->size_and_flags = (u32)size | BLOCK_ALLOCATED;
        return block + 1;
    }

    return 0;
}

static int arena_contains(struct heap_arena *arena, const void *memory)
{
    return (const u8 *)memory > (const u8 *)(arena + 1) &&
           (const u8 *)memory < arena_end(arena);
}

static int free_from_arena(struct heap_arena *arena, void *memory)
{
    if (!valid_arena(arena) || memory == 0 || !arena_contains(arena, memory))
    {
        return -1;
    }

    struct heap_block *block = (struct heap_block *)memory - 1;

    if (block->magic != BLOCK_MAGIC || !block_is_allocated(block) || (u8 *)block + sizeof(*block) != (u8 *)memory)
    {
        return -1;
    }

    usize size = block_size(block);
    block->size_and_flags = (u32)size;
    struct heap_block *next = next_block(arena, block);

    if (next != 0 && !block_is_allocated(next))
    {
        size += block_size(next);
        block->size_and_flags = (u32)size;
        struct heap_block *after = next_block(arena, block);

        if (after != 0)
        {
            after->previous_size = (u32)size;
        }
    }

    if (block->previous_size != 0)
    {
        struct heap_block *previous =
            (struct heap_block *)((u8 *)block - block->previous_size);

        if (previous->magic != BLOCK_MAGIC)
        {
            return -1;
        }

        if (!block_is_allocated(previous))
        {
            usize combined = block_size(previous) + block_size(block);
            previous->size_and_flags = (u32)combined;
            struct heap_block *after = next_block(arena, previous);

            if (after != 0)
            {
                after->previous_size = (u32)combined;
            }
        }
    }

    return 0;
}

static int arena_is_empty(struct heap_arena *arena)
{
    struct heap_block *block = first_block(arena);
    return valid_arena(arena) && !block_is_allocated(block) &&
           next_block(arena, block) == 0;
}

int iop_heap_arena_empty(void *memory)
{
    return arena_is_empty(memory);
}

static int arena_total_free(struct heap_arena *arena)
{
    if (!valid_arena(arena))
    {
        return -1;
    }

    usize total = 0;

    for (struct heap_block *block = first_block(arena); block != 0; block = next_block(arena, block))
    {
        if (!block_is_allocated(block))
        {
            total += block_size(block) - sizeof(*block);
        }
    }

    return (int)total;
}

int iop_heap_chunk_free_size(void *memory)
{
    return arena_total_free(memory);
}

void *iop_allocate_prepared_heap_memory(void *memory, usize size)
{
    return allocate_from_arena(memory, size);
}

int iop_free_prepared_heap_memory(void *arena, void *memory)
{
    return free_from_arena(arena, memory);
}

void *iop_create_heap(int size, int flags)
{
    int requested;

    if (size > 0)
    {
        requested = size;
    }
    else
    {
        requested = 0;
    }

    size = (int)align_up((usize)(requested), 4);

    if (size < (int)(sizeof(struct heap) + MINIMUM_BLOCK_SIZE))
    {
        return 0;
    }

    int mode;

    if ((flags & IOP_HEAP_HIGH) != 0)
    {
        mode = IOP_ALLOCATE_HIGH;
    }
    else
    {
        mode = IOP_ALLOCATE_LOW;
    }

    struct heap *heap = iop_allocate_system_memory(mode, (u32)size, 0);

    if (heap == 0)
    {
        return 0;
    }

    heap->magic = (uptr)heap + 1;

    if ((flags & IOP_HEAP_GROWABLE) != 0)
    {
        heap->growth_and_mode = (u32)size;
    }
    else
    {
        heap->growth_and_mode = 0;
    }

    heap->growth_and_mode |= (u32)((flags >> 1) & 1);
    iop_prepare_heap(&heap->arenas, size - (int)((u8 *)&heap->arenas - (u8 *)heap));
    heap->arenas.owned = 0;
    log_debug("created heap=%p size=%d flags=%x", heap, size, flags);
    return heap;
}

void iop_delete_heap(void *handle)
{
    struct heap *heap = handle;

    if (!valid_heap(heap))
    {
        return;
    }

    struct heap_arena *arena = heap->arenas.next;

    while (arena != &heap->arenas)
    {
        struct heap_arena *next = arena->next;
        iop_free_system_memory(arena);
        arena = next;
    }

    heap->magic = 0;
    iop_free_system_memory(heap);
}

void *iop_allocate_heap_memory(void *handle, usize size)
{
    struct heap *heap = handle;

    if (!valid_heap(heap))
    {
        return 0;
    }

    struct heap_arena *arena = &heap->arenas;

    do
    {
        void *memory = allocate_from_arena(arena, size);

        if (memory != 0)
        {
            return memory;
        }

        arena = arena->next;
    } while (arena != &heap->arenas);

    u32 configured = heap->growth_and_mode & ~3u;

    if (configured == 0)
    {
        return 0;
    }

    usize required = align_up(size, HEAP_ALIGNMENT) +
                     sizeof(struct heap_arena) + sizeof(struct heap_block);
    usize growth = configured / 2;

    if (growth < required)
    {
        growth = required;
    }

    growth = align_up(growth, HEAP_ALIGNMENT);
    arena = iop_allocate_system_memory((int)(heap->growth_and_mode & 1),
                                       (u32)growth, 0);

    if (arena == 0)
    {
        return 0;
    }

    iop_prepare_heap(arena, (int)growth);
    arena->owned = 1;
    insert_arena(heap, arena);
    return allocate_from_arena(arena, size);
}

int iop_free_heap_memory(void *handle, void *memory)
{
    struct heap *heap = handle;

    if (!valid_heap(heap))
    {
        return IOP_HEAP_ERROR_INVALID;
    }

    struct heap_arena *arena = &heap->arenas;

    do
    {
        if (arena_contains(arena, memory))
        {
            int result = free_from_arena(arena, memory);

            if (result != 0)
            {
                return result;
            }

            if (arena->owned && arena_is_empty(arena))
            {
                remove_arena(arena);
                iop_free_system_memory(arena);
            }

            return 0;
        }

        arena = arena->next;
    } while (arena != &heap->arenas);

    return -1;
}

int iop_heap_total_free_size(void *handle)
{
    struct heap *heap = handle;

    if (!valid_heap(heap))
    {
        return IOP_HEAP_ERROR_INVALID;
    }

    int total = 0;
    struct heap_arena *arena = &heap->arenas;

    do
    {
        int free_size = arena_total_free(arena);

        if (free_size < 0)
        {
            return free_size;
        }

        total += free_size;
        arena = arena->next;
    } while (arena != &heap->arenas);

    return total;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    int result = iop_register_library_entries(iop_heaplib_exports());

    if (result != 0)
    {
        log_error("failed to register exports: %d", result);
        return IOP_MODULE_NON_RESIDENT;
    }

    log_info("heap allocator ready");
    return IOP_MODULE_RESIDENT;
}
