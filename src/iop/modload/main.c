// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// MODLOAD loads and starts IRX modules from files after boot, and starts an IOP
// reboot for REBOOT. Its other exports are unsupported.

#include <common/bit.h>
#include <common/compiler.h>
#include <common/types.h>
#include <iop/intrman/intrman.h>
#include <iop/ioman/ioman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sysmem/sysmem.h>
#include <iop/hw/addresses.h>
#include <iop/hw/cache_regs.h>
#include <iop/hw/dmac.h>
#include <iop/hw/mmio.h>

enum
{
    MODLOAD_ERROR = -1,
    MODLOAD_ERROR_IO = -5,
    MODLOAD_ERROR_NO_MEMORY = -12,
    MODLOAD_ERROR_INVALID = -22,
    MODLOAD_ARGUMENT_LIMIT = 256,
    // IOPBOOT receives the reboot command string here.
    MODLOAD_REBOOT_COMMAND_ADDRESS = 0x480,
    MODLOAD_REBOOT_COMMAND_SIZE = 80,
    // The boot ROM prefix searched for the RESET entry's ROMDIR.
    MODLOAD_ROMDIR_SEARCH_SIZE = 0x10000,
};

struct iop_module_identity _irx_id =
{
    .name = "TealBios MODLOAD",
    .version = IOP_MODULE_MAKE_VERSION(2, 9),
};

extern void *iop_modload_exports();
extern int modload_call_entry(u32 entry, u32 global_pointer, int argc,
                              char **argv, struct iop_module_information *module);

static u8 argument_storage[MODLOAD_ARGUMENT_LIMIT];
static char *argument_pointers[MODLOAD_ARGUMENT_LIMIT / 2];

struct romdir_entry
{
    char name[10];
    u16 extended_information_size;
    u32 size;
} __attribute__((packed));

static int entry_is(const struct romdir_entry *entry, const char *name)
{
    u32 index;

    for (index = 0; index < sizeof(entry->name); ++index)
    {
        if (entry->name[index] != name[index])
        {
            return 0;
        }

        if (name[index] == 0)
        {
            return 1;
        }
    }

    return name[index] == 0;
}

static const u8 *find_boot_file(const char *name)
{
    const u8 *start = (const u8 *)IOP_ROM0_BASE;
    const u8 *end = (const u8 *)(IOP_ROM0_BASE + MODLOAD_ROMDIR_SEARCH_SIZE);
    const u8 *cursor;

    for (cursor = start; cursor + 2 * sizeof(struct romdir_entry) <= end; cursor += 16)
    {
        const struct romdir_entry *reset =
            (const struct romdir_entry *)cursor;
        const struct romdir_entry *directory = reset + 1;
        u32 directory_offset = (u32)(cursor - start);
        u32 data_offset = 0;

        if (!entry_is(reset, "RESET") || !entry_is(directory, "ROMDIR")
            || ALIGN_UP(reset->size, 16) != directory_offset)
        {
            continue;
        }

        for (const struct romdir_entry *entry = reset; entry->name[0] != 0; ++entry)
        {
            if (entry_is(entry, name))
            {
                return start + data_offset;
            }

            data_offset += ALIGN_UP(entry->size, 16);
        }

        break;
    }

    return 0;
}

static void store_byte(uptr address, u8 value)
{
    __asm__ volatile("sb %1, 0(%0)" : : "r"(address), "r"(value) : "memory");
}

static void copy_reboot_command(uptr address, const char *command)
{
    u32 index = 0;

    while (command[index] != 0 && index < MODLOAD_REBOOT_COMMAND_SIZE - 1)
    {
        store_byte(address + index, (u8)command[index]);
        ++index;
    }

    store_byte(address + index, 0);
}

static void terminate_resident_libraries()
{
    struct iop_loadcore_information *loadcore;
    struct iop_library_information *library;

    loadcore = iop_get_loadcore_information();

    if (loadcore == 0)
    {
        return;
    }

    library = loadcore->library_tail;

    while (library != 0)
    {
        struct iop_library_information *previous = library->previous;

        if (library->exports[1] != 0 && library->exports[2] != 0)
        {
            int (*exit_callback)(int) = library->exports[2];
            exit_callback(0);
        }

        library = previous;
    }
}

static void restore_boot_hardware(u32 flags)
{
    // Do not depend on private tables embedded in the original RESET image.
    // IOPBOOT's UDNL bootstrap performs the complete processor reset before
    // installing SYSMEM and LOADCORE; this only quiesces the DMA path while
    // control is transferred to it.
    if ((flags & 1) == 0)
    {
        iop_mmio_write32(IOP_DMAC_DPCR, 0);
        iop_mmio_write32(IOP_DMAC_DPCR2, 0);
        iop_mmio_write32(IOP_DMAC_DICR2, 0);
    }

    if ((flags & 2) == 0)
    {
        iop_set_cache_control(IOP_CACHE_CONTROL_TAG | IOP_CACHE_CONTROL_IS0 | IOP_CACHE_CONTROL_IS1);
    }
}

static void execute_iopboot(const char *command, u32 flags)
{
    const void *entry = find_boot_file("IOPBOOT");
    u32 memory_megabytes;
    char *command_copy = 0;
    int boot_flags = IOP_BOOT_REBOOT;

    terminate_resident_libraries();
    restore_boot_hardware(flags);

    if (entry == 0)
    {
        return;
    }

    memory_megabytes = (iop_query_memory_size() + 0x100) >> 20;

    if (command != 0 && command[0] != 0)
    {
        copy_reboot_command(MODLOAD_REBOOT_COMMAND_ADDRESS, command);
        command_copy = (char *)(uptr)MODLOAD_REBOOT_COMMAND_ADDRESS;
        boot_flags = (int)(flags & 0xff00) | IOP_BOOT_REBOOT_COMMAND;
    }

    ((void (*)(u32, int, char *, u32))entry)(
        memory_megabytes, boot_flags, command_copy, 0);
}

int iop_reboot_start(const char *command, u32 flags)
{
    return iop_cpu_execute_kernel_mode(execute_iopboot, command, flags);
}

static u32 string_length(const char *text)
{
    u32 length = 0;

    while (text[length] != 0)
    {
        ++length;
    }

    return length;
}

static int read_file(const char *path, void **image, u32 *size)
{
    int descriptor = iop_open(path, IOP_OPEN_READ_ONLY, 0);
    int end;
    u8 *destination;
    u32 total = 0;

    if (descriptor < 0)
    {
        return descriptor;
    }

    end = iop_seek(descriptor, 0, IOP_SEEK_END);

    if (end <= 0 || iop_seek(descriptor, 0, IOP_SEEK_SET) < 0)
    {
        iop_close(descriptor);
        return MODLOAD_ERROR_IO;
    }

    destination = iop_allocate_system_memory(IOP_ALLOCATE_HIGH, (u32)end, 0);

    if (destination == 0)
    {
        iop_close(descriptor);
        return MODLOAD_ERROR_NO_MEMORY;
    }

    while (total != (u32)end)
    {
        int result = iop_read(descriptor, destination + total,
                              end - (int)total);

        if (result <= 0)
        {
            iop_close(descriptor);
            iop_free_system_memory(destination);
            return MODLOAD_ERROR_IO;
        }

        total += (u32)result;
    }

    iop_close(descriptor);
    *image = destination;
    *size = total;
    return 0;
}

static struct iop_module_information *load_image_at(const char *path,
                                                     void *address,
                                                     int *error)
{
    struct iop_executable_information executable;
    struct iop_module_information *module;
    void *image;
    void *allocation;
    MAYBE_UNUSED u32 image_size;
    int probe;

    *error = read_file(path, &image, &image_size);

    if (*error < 0)
    {
        return 0;
    }

    probe = iop_probe_executable(image, &executable);

    if (probe != IOP_EXECUTABLE_TYPE_IRX)
    {
        iop_free_system_memory(image);
        *error = MODLOAD_ERROR_INVALID;
        return 0;
    }

    int mode;

    if (address != 0)
    {
        mode = IOP_ALLOCATE_AT_ADDRESS;
    }
    else
    {
        // Grandia II needed a contiguous 0x140400-byte stream buffer.
        // The SCPH-39001 MODLOAD comparison identified low placement for
        // resident modules, leaving room for this allocation.
        // Place resident relocatable modules low, leaving the high end
        // available for temporary file images and large contiguous buffers.
        mode = IOP_ALLOCATE_LOW;
    }

    allocation = iop_allocate_system_memory(
        mode,
        executable.memory_size + sizeof(*module), address);

    if (allocation == 0)
    {
        iop_free_system_memory(image);
        *error = MODLOAD_ERROR_NO_MEMORY;
        return 0;
    }

    executable.text_start = (u8 *)allocation + sizeof(*module);

    if (iop_load_executable(image, &executable) < 0)
    {
        iop_free_system_memory(image);
        iop_free_system_memory(allocation);
        *error = MODLOAD_ERROR_INVALID;
        return 0;
    }

    iop_free_system_memory(image);
    module = allocation;

    if (iop_link_library_entries(executable.text_start, (int)executable.text_size) < 0)
    {
        iop_free_system_memory(allocation);
        *error = MODLOAD_ERROR;
        return 0;
    }

    module->new_flags = IOP_MODULE_STATE_LOADED;
    iop_flush_instruction_cache();
    iop_register_module(module);
    *error = 0;
    return module;
}

static struct iop_module_information *load_image(const char *path,
                                                  int *error)
{
    return load_image_at(path, 0, error);
}

static int start_image(struct iop_module_information *module,
                       const char *path, int argument_size,
                       const char *arguments, int *module_result)
{
    int argc = 1;
    u32 path_size = string_length(path) + 1;
    u32 used = 0;
    int result;

    if (argument_size < 0 || path_size + (u32)argument_size > sizeof(argument_storage))
    {
        return MODLOAD_ERROR_INVALID;
    }

    for (u32 index = 0; index < path_size; ++index)
    {
        argument_storage[used++] = (u8)path[index];
    }

    argument_pointers[0] = (char *)argument_storage;

    while (argument_size != 0)
    {
        argument_pointers[argc++] = (char *)&argument_storage[used];

        do
        {
            argument_storage[used++] = (u8)*arguments;
            --argument_size;
        } while (argument_size != 0 && *arguments++ != 0);
    }

    argument_pointers[argc] = 0;
    module->new_flags = IOP_MODULE_STATE_STARTING;
    // Simpsons Road Rage's RADSOUND inherited MODLOAD's GP at startup,
    // and its RPC threads read unrelated memory instead of the DMA state.
    // SCPH-39001 installs the module GP for the entry call and restores it on return.
    result = modload_call_entry(module->entry, module->global_pointer,
                                argc, argument_pointers, module);

    if (module_result != 0)
    {
        *module_result = result;
    }

    switch (result & 3)
    {
    case IOP_MODULE_NON_RESIDENT:
        iop_unlink_library_entries((void *)(uptr)module->text_start,
                                   (int)module->text_size);
        iop_release_module(module);
        iop_free_system_memory(module);
        break;
    case IOP_MODULE_REMOVABLE:
        module->new_flags = IOP_MODULE_STATE_RESIDENT | IOP_MODULE_STATE_REMOVABLE;
        break;
    default:
        module->new_flags = IOP_MODULE_STATE_RESIDENT;
        break;
    }

    return 0;
}

int iop_load_module(const char *path)
{
    int error;
    struct iop_module_information *module = load_image(path, &error);

    if (module == 0)
    {
        return error;
    }

    return module->id;
}

int iop_load_start_module(const char *path, int argument_size,
                          const char *arguments, int *module_result)
{
    int error;
    int id;
    struct iop_module_information *module = load_image(path, &error);

    if (module == 0)
    {
        return error;
    }

    id = module->id;
    error = start_image(module, path, argument_size, arguments,
                        module_result);

    if (error < 0)
    {
        return error;
    }

    return id;
}

int iop_modload_unsupported()
{
    return MODLOAD_ERROR_INVALID;
}

int iop_modload_boot_device_allowed(MAYBE_UNUSED const char *path)
{
    return 0;
}

static int reboot_post_boot(MAYBE_UNUSED void *unused, MAYBE_UNUSED int delayed)
{
    int *boot_mode = iop_query_boot_mode(IOP_BOOT_MODE_COMMAND);
    char path[64];
    char arguments[128];
    const char *source;
    u32 path_length = 0;
    u32 argument_length = 0;
    int module_result;
    int error;
    struct iop_module_information *module;

    if (boot_mode == 0 || boot_mode[1] == 0)
    {
        return 0;
    }

    source = (const char *)(uptr)(u32)boot_mode[1];

    while (*source == ' ' || *source == '\t' || *source == '\n')
    {
        ++source;
    }

    while (*source > ' ' && path_length + 1 < sizeof(path))
    {
        path[path_length++] = *source++;
    }

    path[path_length] = 0;

    while (*source != 0 && argument_length + 1 < sizeof(arguments))
    {
        while (*source == ' ' || *source == '\t' || *source == '\n')
        {
            ++source;
        }

        if (*source == 0)
        {
            break;
        }

        while (*source > ' ' && argument_length + 1 < sizeof(arguments))
        {
            arguments[argument_length++] = *source++;
        }

        arguments[argument_length++] = 0;
    }

    if (path_length == 0)
    {
        return 0;
    }

    module = load_image_at(path, (void *)(uptr)0x00100000, &error);

    if (module == 0 || start_image(module, path, (int)argument_length, arguments, &module_result) < 0)
    {
        iop_kernel_printf("TealBios MODLOAD post-boot load failed\n");
    }

    return 0;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    int *boot_mode;

    if (iop_register_library_entries(iop_modload_exports()) < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    boot_mode = iop_query_boot_mode(IOP_BOOT_MODE_RESET);

    if (boot_mode != 0 && (iop_boot_mode_value((u32)boot_mode[0]) & IOP_BOOT_TYPE_MASK) == IOP_BOOT_REBOOT_COMMAND)
    {
        iop_add_post_boot_callback(reboot_post_boot, 1, 0);
    }

    return IOP_MODULE_RESIDENT;
}
