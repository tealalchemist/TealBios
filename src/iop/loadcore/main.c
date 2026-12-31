// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// LOADCORE links IRX modules. It registers each module's export tables,
// resolves imports against them, and starts the rest of the boot modules listed
// in the reset data from IOPBOOT. It also exports the IOP cache flush calls.

#include <common/bit.h>
#include <common/compiler.h>
#include <common/types.h>
#include <common/log.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sysmem/sysmem.h>
#include <iop/shared/boot_failure.h>

#include <iop/loadcore/core.h>
#include <iop/loadcore/executable.h>

struct loadcore_reset_data
{
    u32 memory_megabytes;
    u32 boot_mode;
    u32 command;
    u32 start_address;
    u32 image_buffer;
    u32 image_buffer_size;
    u32 module_count;
    u32 modules;
};

extern u8 loadcore_text_end[];
extern u8 __iop_module_end[];
extern struct loadcore_library_table *loadcore_get_exports();

struct iop_module_identity _irx_id =
{
    .name = "Module_Manager",
    .version = IOP_MODULE_MAKE_VERSION(1, 3),
};

static struct loadcore_state state;

enum
{
    LOADCORE_MAX_CALLBACKS = 32,
    LOADCORE_CALLBACK_PRIORITIES = 4
};
enum
{
    LOADCORE_MAX_BOOT_MODULES = 64
};

struct loadcore_callback
{
    u32 function_and_priority;
    u32 global_pointer;
};

static struct loadcore_callback *callbacks;
static u32 callback_count;
// Queue links hold one-based indices so zero marks an empty queue.
static u8 callback_heads[LOADCORE_CALLBACK_PRIORITIES];
static u8 callback_tails[LOADCORE_CALLBACK_PRIORITIES];
static u8 callback_links[LOADCORE_MAX_CALLBACKS];
static u32 final_priority_end;
static int callback_queue_open;
extern u32 loadcore_get_global_pointer();
extern u32 loadcore_get_stack_pointer();
extern int loadcore_call_module_entry(u32 function, u32 global_pointer,
                                      const u32 *module_cursor);
extern int loadcore_call_callback(u32 function, u32 global_pointer,
                                  void *init_entry, int delayed);
static int append_callback(u32 function_and_priority, u32 global_pointer)
{
    if (!callback_queue_open || callback_count >= LOADCORE_MAX_CALLBACKS)
    {
        return -1;
    }

    u32 priority = function_and_priority & 3;
    u32 index = callback_count++;
    u8 slot = (u8)(index + 1);

    callbacks[index] = (struct loadcore_callback)
    {
        .function_and_priority = function_and_priority,
        .global_pointer = global_pointer,
    };

    callback_links[index] = 0;
    u8 tail = callback_tails[priority];

    if (tail != 0)
    {
        callback_links[tail - 1] = slot;
    }
    else
    {
        callback_heads[priority] = slot;
    }

    callback_tails[priority] = slot;

    if (priority == LOADCORE_CALLBACK_PRIORITIES - 1)
    {
        final_priority_end = index + 1;
    }

    return 0;
}

static void dispatch_boot_callbacks()
{
    for (u32 priority = 0; priority < LOADCORE_CALLBACK_PRIORITIES; ++priority)
    {
        bool final_priority = priority == LOADCORE_CALLBACK_PRIORITIES - 1;

        if (final_priority)
        {
            callback_queue_open = 0;

            // The last priority-3 callback sees a zero next-record word.
            for (u32 index = final_priority_end; index < callback_count; ++index)
            {
                callbacks[index].function_and_priority = 0;
            }
        }

        while (callback_heads[priority] != 0)
        {
            u32 index = callback_heads[priority] - 1;
            callback_heads[priority] = callback_links[index];

            if (callback_heads[priority] == 0)
            {
                callback_tails[priority] = 0;
            }

            const struct loadcore_callback *entry = &callbacks[index];
            void *argument = callbacks;

            if (final_priority)
            {
                argument = &callbacks[index + 1];
            }

            (void)loadcore_call_callback(entry->function_and_priority & ~3u,
                                         entry->global_pointer, argument, 1);
        }
    }
}

// The loader record carries the entry point, GP, and segment sizes in the
// field layout shared with modules that inspect LOADCORE state.
static void copy_module_information(
    struct iop_module_information *module,
    const struct iop_executable_information *executable)
{
    module->next = 0;

    if (executable->identity != (void *)(uptr)0xffffffff)
    {
        module->name = (char *)executable->identity->name;
        module->version = executable->identity->version;
    }
    else
    {
        module->name = 0;
        module->version = 0;
    }

    module->new_flags = 0;
    module->id = 0;
    module->flags = 0;
    module->entry = (u32)(uptr)executable->entry;
    module->global_pointer = (u32)(uptr)executable->global_pointer;
    module->text_start = (u32)(uptr)executable->text_start;
    module->text_size = executable->text_size;
    module->data_size = executable->data_size;
    module->bss_size = executable->bss_size;
    module->reserved[0] = 0;
    module->reserved[1] = 0;
}

static int start_module(const void *image, const u32 *module_cursor,
                        u32 fixed_address)
{
    struct iop_executable_information executable;
    struct iop_module_information *record;
    void *allocation;
    u32 image_size;
    int result;

    if (loadcore_probe_irx_image(image, &executable, &image_size) < 0)
    {
        return -1;
    }

    log_debug("Module image=%p file=%u memory=%u fixed=%08x", image,
              image_size, executable.memory_size, fixed_address);
    int mode;

    if (fixed_address != 0)
    {
        mode = IOP_ALLOCATE_AT_ADDRESS;
    }
    else
    {
        mode = IOP_ALLOCATE_LOW;
    }

    allocation = iop_allocate_system_memory(
        mode,
        executable.memory_size + sizeof(*record),
        (void *)(uptr)fixed_address);

    if (allocation == 0)
    {
        return -1;
    }

    log_debug("Module allocation=%p size=%u", allocation,
              executable.memory_size + sizeof(*record));
    record = allocation;
    executable.text_start = record + 1;

    if (loadcore_load_irx_image(image, executable.text_start, (u32)(uptr)executable.text_start, &executable) < 0)
    {
        iop_kernel_printf("TealBios LOADCORE load failed\n");
        iop_free_system_memory(allocation);
        return -1;
    }

    if (loadcore_link_imports(&state, executable.text_start, executable.text_size, true) < 0)
    {
        iop_kernel_printf("TealBios LOADCORE link failed\n");
        iop_free_system_memory(allocation);
        return -1;
    }

    copy_module_information(record, &executable);
    iop_flush_instruction_cache();
    result = loadcore_call_module_entry(
        (u32)(uptr)executable.entry,
        (u32)(uptr)executable.global_pointer,
        module_cursor);
    log_debug("Module entry=%p gp=%p result=%08x", executable.entry,
              executable.global_pointer, (u32)result);

    if ((result & 3) != 0)
    {
        loadcore_unlink_imports(&state, executable.text_start,
                                executable.text_size);
        iop_free_system_memory(allocation);
    }
    else
    {
        loadcore_register_module_record(&state, record);
        record->new_flags = IOP_MODULE_STATE_RESIDENT;
    }

    if ((result & ~3) != 0)
    {
        if (append_callback(((u32)result & ~3u) | 2u, (u32)(uptr)executable.global_pointer) < 0)
        {
            return -1;
        }
    }

    return 0;
}

void loadcore_main(const struct loadcore_reset_data *boot_data)
{
    struct loadcore_reset_data reset_snapshot;
    const struct loadcore_reset_data *reset_data = &reset_snapshot;
    struct loadcore_callback *callback_storage;
    char *command_copy = 0;
    u32 *boot_modules;
    u32 *modules;
    struct loadcore_library_table *exports;
    struct iop_module_information *system_memory_module;
    struct iop_module_information *loadcore_module;
    u32 loadcore_allocation;
    u32 loadcore_size;
    u32 memory_size;
    u32 workspace_start;
    u32 workspace_end;
    u32 fixed_address;
    volatile u32 *workspace_cursor;
    u32 boot_mode[2];
    u32 index;

    loadcore_state_initialize(&state);
    log_info("Initialized");
    callback_count = 0;
    final_priority_end = 0;

    for (index = 0; index < LOADCORE_CALLBACK_PRIORITIES; ++index)
    {
        callback_heads[index] = 0;
        callback_tails[index] = 0;
    }

    callback_queue_open = 1;

    if (boot_data == 0)
    {
        goto failed;
    }

    // IOPBOOT's reset block is in allocatable RAM. Keep its metadata on the
    // boot stack before loading modules that can overwrite the original.
    reset_snapshot = *boot_data;
    log_debug("Reset data: modules=%u start=%08x image=%08x/%u mode=%u",
              reset_data->module_count, reset_data->start_address,
              reset_data->image_buffer, reset_data->image_buffer_size,
              reset_data->boot_mode);
    modules = (u32 *)(uptr)reset_data->modules;
    exports = loadcore_get_exports();

    if (modules == 0 || reset_data->module_count < 2 || reset_data->module_count > LOADCORE_MAX_BOOT_MODULES)
    {
        goto failed;
    }

    system_memory_module = (struct iop_module_information *)(uptr)(
        reset_data->start_address - sizeof(*system_memory_module));
    loadcore_module = (struct iop_module_information *)(
        (u8 *)exports - sizeof(*loadcore_module));
    loadcore_register_module_record(&state, system_memory_module);
    system_memory_module->new_flags = IOP_MODULE_STATE_RESIDENT;
    loadcore_register_module_record(&state, loadcore_module);
    loadcore_module->new_flags = IOP_MODULE_STATE_RESIDENT;

    if (loadcore_register_library(&state, (struct loadcore_library_table *)(uptr)reset_data->start_address) < 0)
    {
        goto failed;
    }

    if (loadcore_link_imports(&state, exports, (u32)(loadcore_text_end - (u8 *)exports), true) < 0)
    {
        goto failed;
    }

    if (loadcore_register_library(&state, exports) < 0)
    {
        goto failed;
    }

    loadcore_allocation = ALIGN_DOWN((u32)(uptr)exports - sizeof(struct iop_module_information), 256);
    loadcore_size = ALIGN_UP((u32)(uptr)__iop_module_end - loadcore_allocation, 256);
    log_debug("Reserve self=%08x/%u", loadcore_allocation, loadcore_size);

    if (iop_allocate_system_memory(IOP_ALLOCATE_AT_ADDRESS, loadcore_size, (void *)(uptr)loadcore_allocation) == 0)
    {
        goto failed;
    }

    if (reset_data->image_buffer != 0)
    {
        if (iop_allocate_system_memory(IOP_ALLOCATE_AT_ADDRESS, reset_data->image_buffer_size,
                                       (void *)(uptr)reset_data->image_buffer) == 0)
        {
            goto failed;
        }
    }

    memory_size = iop_query_memory_size();
    workspace_end = loadcore_get_stack_pointer();
    workspace_start = ALIGN_DOWN(workspace_end - 0xe00, 256);
    log_debug("Reserve stack=%08x-%08x memory=%08x", workspace_start,
              workspace_end, memory_size);
    workspace_cursor = (volatile u32 *)(uptr)workspace_start;

    while ((u32)(uptr)workspace_cursor < workspace_end)
    {
        *workspace_cursor = 0x11111111;
        ++workspace_cursor;
    }

    if (workspace_start < memory_size)
    {
        if (iop_allocate_system_memory(IOP_ALLOCATE_AT_ADDRESS, memory_size - workspace_start,
                                       (void *)(uptr)workspace_start) == 0)
        {
            goto failed;
        }
    }

    boot_modules = __builtin_alloca(
        (reset_data->module_count + 1) * sizeof(*boot_modules));
    callback_storage = __builtin_alloca(
        (LOADCORE_MAX_CALLBACKS + 1) * sizeof(*callback_storage));

    for (index = 0; index < reset_data->module_count; ++index)
    {
        boot_modules[index] = modules[index];
    }

    boot_modules[reset_data->module_count] = 0;
    modules = boot_modules;
    callbacks = callback_storage;

    for (index = 0; index <= LOADCORE_MAX_CALLBACKS; ++index)
    {
        callbacks[index].function_and_priority = 0;
        callbacks[index].global_pointer = 0;
    }

    state.public_information.reboot_handlers = callbacks;
    boot_mode[0] = iop_boot_mode_header(IOP_BOOT_MODE_RESET, 0, reset_data->boot_mode);
    (void)loadcore_register_boot_mode(&state, boot_mode);

    if (reset_data->command != 0)
    {
        const char *source = (const char *)(uptr)reset_data->command;
        u32 command_size = 1;

        while (source[command_size - 1] != 0)
        {
            ++command_size;
        }

        command_copy = __builtin_alloca(command_size);

        for (index = 0; index < command_size; ++index)
        {
            command_copy[index] = source[index];
        }

        boot_mode[0] = iop_boot_mode_header(IOP_BOOT_MODE_COMMAND, 1, 0);
        boot_mode[1] = (u32)(uptr)command_copy;
        (void)loadcore_register_boot_mode(&state, boot_mode);
    }

    fixed_address = 0;

    for (index = 2; index < reset_data->module_count; ++index)
    {
        u32 module = modules[index];

        if (module == 0)
        {
            break;
        }

        if ((module & 1) != 0)
        {
            if ((module & 0xf) == 1)
            {
                fixed_address = module >> 2;
            }

            continue;
        }

        log_debug("Starting boot module %u at %08x", index, module);

        if (start_module((const void *)(uptr)module, &modules[index], fixed_address) < 0)
        {
            iop_kernel_printf("TealBios LOADCORE module %u failed\n", index);
            goto failed;
        }

        fixed_address = 0;
    }

    if (reset_data->image_buffer != 0)
    {
        iop_free_system_memory((void *)(uptr)reset_data->image_buffer);
    }

    log_debug("Dispatching %u callbacks", callback_count);
    dispatch_boot_callbacks();
    log_info("Boot callbacks complete");

failed:
    for (;;)
    {
        *(volatile u8 *)IOP_BOOT_FAILURE_MARKER = IOP_BOOT_FAILURE_VALUE;
    }
}

struct iop_loadcore_information *iop_get_loadcore_information()
{
    return &state.public_information;
}

int iop_register_library_entries(void *exports)
{
    return loadcore_register_library(&state, exports);
}

int iop_release_library_entries(void *exports)
{
    return loadcore_release_library(&state, exports);
}

int iop_link_library_entries(void *address, int size)
{
    // FFX would start an IRX with an unlinked ATAD call if runtime linking deferred it.
    int result = loadcore_link_imports(&state, address, (u32)size, false);

    iop_flush_instruction_cache();
    return result;
}

int iop_unlink_library_entries(void *address, int size)
{
    int result = loadcore_unlink_imports(&state, address, (u32)size);

    iop_flush_instruction_cache();
    return result;
}

int iop_register_non_auto_link_entries(void *exports)
{
    struct loadcore_library_table *library = exports;

    library->flags |= 1;
    return loadcore_register_library(&state, library);
}

void *iop_query_library_entry_table(void *request)
{
    return loadcore_query_library(&state, request);
}

int *iop_query_boot_mode(int mode)
{
    return loadcore_query_boot_mode(&state, (u32)mode);
}

void iop_register_boot_mode(u32 *mode)
{
    (void)loadcore_register_boot_mode(&state, mode);
}

// SCPH-39001 LOADCORE uses bit zero of the IRX export
// flags to lock library clients. Preserve other bits in the shared table.
void iop_lock_library_client(void *library)
{
    ((struct loadcore_library_table *)library)->flags |= 1;
}

void iop_unlock_library_client(void *library)
{
    ((struct loadcore_library_table *)library)->flags &= (u16)~1u;
}

void iop_register_module(struct iop_module_information *module)
{
    loadcore_register_module_record(&state, module);
}

void iop_release_module(struct iop_module_information *module)
{
    loadcore_release_module_record(&state, module);
}

struct iop_module_information *iop_search_module_by_address(void *address)
{
    return loadcore_find_module(&state, address);
}

int iop_add_post_boot_callback(int (*callback)(void *, int), int priority,
                               MAYBE_UNUSED void *status)
{
    u32 global_pointer;

    if (callback == 0)
    {
        return -1;
    }

    global_pointer = loadcore_get_global_pointer();

    if (!callback_queue_open)
    {
        u32 init_entry = 1;
        int result = loadcore_call_callback(
            (u32)(uptr)callback, global_pointer, &init_entry, 0);

        if (status != 0)
        {
            *(int *)status = result;
        }

        return 0;
    }

    if (append_callback((u32)(uptr)callback | ((u32)priority & 3), global_pointer) < 0)
    {
        return -1;
    }

    return 1;
}

int iop_probe_executable(void *image,
                         struct iop_executable_information *information)
{
    u32 image_size;

    return loadcore_probe_irx_image(image, information, &image_size);
}

int iop_load_executable(void *image,
                        struct iop_executable_information *information)
{
    struct iop_module_information *record;
    void *destination;
    int result;

    if (information == 0 || information->text_start == 0)
    {
        return -1;
    }

    destination = information->text_start;
    result = loadcore_load_irx_image(image, destination,
                                     (u32)(uptr)destination, information);

    if (result < 0)
    {
        return result;
    }

    record = (struct iop_module_information *)destination - 1;
    copy_module_information(record, information);
    return 0;
}

int iop_return_only()
{
    return 0;
}
