// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// SYSMEM manages IOP main memory. IOPBOOT starts it first, and every other
// module allocates through its `sysmem` exports, which also provide Kprintf.

#include <common/bit.h>
#include <common/compiler.h>
#include <common/types.h>
#include <iop/irx/module.h>

#include <iop/sysmem/allocator.h>

typedef __builtin_va_list sysmem_va_list;
typedef int (*sysmem_print_handler)(void *context, const char *format,
                                    sysmem_va_list arguments);

struct sysmem_internals
{
    u32 memory_size;
    void *allocation_list;
    void *interrupt_callbacks;
    u32 allocation_count;
    void *update_cursor;
};

struct sysmem_state
{
    struct sysmem_internals internals;
    struct sysmem_allocator allocator;
    sysmem_print_handler print_handler;
    void *print_context;
};

struct iop_module_identity _irx_id =
{
    .name = "System_Memory_Manager",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

static struct sysmem_state state;
extern u8 __iop_module_end[];

int _start(u32 memory_size)
{
    u32 capped_size;

    if (memory_size > 0x7fff00)
    {
        capped_size = 0x7fff00;
    }
    else
    {
        capped_size = memory_size;
    }

    u32 map_address = ALIGN_UP((u32)(uptr)__iop_module_end, 4);
    u32 reserved_end = ALIGN_UP(map_address + sysmem_allocator_storage_size(capped_size), 256);
    int first_free = sysmem_allocator_initialize(&state.allocator,
                                                 capped_size, reserved_end, (u32 *)(uptr)map_address);

    if (first_free < 0)
    {
        return 0;
    }

    state.internals.memory_size = state.allocator.memory_size;
    state.internals.allocation_list = &state.allocator;
    state.internals.interrupt_callbacks = 0;
    state.internals.allocation_count = state.allocator.block_count;
    state.internals.update_cursor = 0;
    state.print_handler = 0;
    state.print_context = 0;
    return first_free;
}

int sysmem_reinitialize()
{
    return _start(state.internals.memory_size);
}

struct sysmem_internals *iop_get_sysmem_internal_data()
{
    return &state.internals;
}

void *iop_allocate_system_memory(int mode, u32 size, void *address)
{
    u32 result = sysmem_allocator_allocate(&state.allocator, (u32)mode, size,
                                           (u32)(uptr)address);
    state.internals.allocation_count = state.allocator.block_count;
    state.internals.update_cursor =
        (void *)((uptr)state.internals.update_cursor + 1);

    if (result != 0)
    {
        return (void *)(uptr)result;
    }

    return 0;
}

int iop_free_system_memory(void *address)
{
    int result = sysmem_allocator_free(&state.allocator,
                                       (u32)(uptr)address);

    if (result == 0)
    {
        state.internals.allocation_count = state.allocator.block_count;
        state.internals.update_cursor =
            (void *)((uptr)state.internals.update_cursor + 1);
    }

    return result;
}

u32 iop_query_memory_size()
{
    return state.internals.memory_size;
}

u32 iop_query_max_free_memory()
{
    return sysmem_allocator_max_free(&state.allocator);
}

u32 iop_query_total_free_memory()
{
    return sysmem_allocator_total_free(&state.allocator);
}

void *iop_query_block_top_address(void *address)
{
    return (void *)(uptr)sysmem_allocator_block_address(
        &state.allocator, (u32)(uptr)address);
}

int iop_query_block_size(void *address)
{
    return (int)sysmem_allocator_block_size(&state.allocator,
                                            (u32)(uptr)address);
}

int iop_kernel_printf(const char *format, ...)
{
    sysmem_va_list arguments;
    int result;

    if (state.print_handler == 0)
    {
        return 0;
    }

    __builtin_va_start(arguments, format);
    result = state.print_handler(state.print_context, format, arguments);
    __builtin_va_end(arguments);
    return result;
}

void iop_kernel_printf_set(sysmem_print_handler handler, void *context)
{
    state.print_handler = handler;
    state.print_context = context;
}
