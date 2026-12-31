// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// ROMDRV is the read-only IOMAN driver for ROM volumes (`rom0:` and up to three
// more). It finds files through each image's ROMDIR, supports eight open files,
// and exports calls to register and unregister ROM images. Calls that would
// modify a volume are rejected or ignored, as in the original driver.

#include <common/compiler.h>
#include <iop/intrman/intrman.h>
#include <iop/ioman/ioman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/hw/addresses.h>
#include <iop/sysclib/sysclib.h>

#define ROM_VOLUME_COUNT 4
#define ROM_HANDLE_COUNT 8
#define ROM_ALIGNMENT 16
// The boot ROM prefix searched for volume 0's ROMDIR.
#define ROM0_SEARCH_SIZE 0x40000

enum
{
    ROM_ERROR_NO_ENTRY = -2,
    ROM_ERROR_IO = -5,
    ROM_ERROR_NO_DEVICE = -6,
    ROM_ERROR_BAD_FILE = -9,
    ROM_ERROR_NO_MEMORY = -12,
    ROM_ERROR_ACCESS = -13,
    ROM_ERROR_INVALID = -22,
    ROM_ERROR_ALREADY_REGISTERED = -160,
    ROM_ERROR_NOT_REGISTERED = -161,
    ROM_ERROR_INVALID_IMAGE = -162
};

struct romdir_entry
{
    char name[10];
    unsigned short extinfo_size;
    unsigned int size;
} __attribute__((packed));

struct rom_volume
{
    const unsigned char *base;
    const struct romdir_entry *directory;
};

struct rom_handle
{
    const struct romdir_entry *entry;
    const unsigned char *data;
    unsigned int position;
};

static struct rom_volume volumes[ROM_VOLUME_COUNT];
static struct rom_handle handles[ROM_HANDLE_COUNT];

struct iop_module_identity _irx_id =
{
    .name = "TealBios ROMDRV",
    .version = IOP_MODULE_MAKE_VERSION(1, 0),
};

extern void *iop_romdrv_exports();

static unsigned int align16(unsigned int value)
{
    return (value + ROM_ALIGNMENT - 1) & ~(ROM_ALIGNMENT - 1);
}

static int entry_is(const struct romdir_entry *entry, const char *name)
{
    unsigned int index;

    for (index = 0; index < sizeof(entry->name); ++index)
    {
        char expected = name[index];

        if (entry->name[index] != expected)
        {
            return 0;
        }

        if (expected == 0)
        {
            return 1;
        }
    }

    return name[sizeof(entry->name)] == 0;
}

static int find_rom(const unsigned char *start, const unsigned char *end,
                    struct rom_volume *volume)
{
    const unsigned char *cursor;

    for (cursor = start; cursor + 2 * sizeof(struct romdir_entry) <= end; cursor += ROM_ALIGNMENT)
    {
        const struct romdir_entry *reset = (const struct romdir_entry *)cursor;
        const struct romdir_entry *directory = reset + 1;
        unsigned int offset = (unsigned int)(cursor - start);

        if (entry_is(reset, "RESET") && entry_is(directory, "ROMDIR") && align16(reset->size) == offset)
        {
            volume->base = start;
            volume->directory = reset;
            return 1;
        }
    }

    volume->base = 0;
    volume->directory = 0;
    return 0;
}

static const struct romdir_entry *find_entry(const struct rom_volume *volume,
                                              const char *name,
                                              const unsigned char **data)
{
    const struct romdir_entry *entry = volume->directory;
    unsigned int offset = 0;

    while (*name == '/')
    {
        ++name;
    }

    while (entry->name[0] != 0)
    {
        if (entry_is(entry, name))
        {
            *data = volume->base + offset;
            return entry;
        }

        offset += align16(entry->size);
        ++entry;
    }

    return 0;
}

static int no_operation()
{
    return 0;
}

static int rom_open(struct iop_file *file, const char *name, int flags, MAYBE_UNUSED int mode)
{
    const struct romdir_entry *entry;
    const unsigned char *data;
    struct rom_handle *handle = 0;
    int interrupt_state;
    int index;

    if ((unsigned int)file->unit >= ROM_VOLUME_COUNT || volumes[file->unit].base == 0)
    {
        return ROM_ERROR_NO_DEVICE;
    }

    if (flags != IOP_OPEN_READ_ONLY)
    {
        return ROM_ERROR_ACCESS;
    }

    entry = find_entry(&volumes[file->unit], name, &data);

    if (entry == 0)
    {
        return ROM_ERROR_NO_ENTRY;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    for (index = 0; index < ROM_HANDLE_COUNT; ++index)
    {
        if (handles[index].entry == 0)
        {
            handle = &handles[index];
            handle->entry = entry;
            handle->data = data;
            handle->position = 0;
            break;
        }
    }

    iop_cpu_resume_interrupts(interrupt_state);

    if (handle == 0)
    {
        return ROM_ERROR_NO_MEMORY;
    }

    file->private_data = handle;
    return 0;
}

static int rom_close(struct iop_file *file)
{
    struct rom_handle *handle = file->private_data;
    int interrupt_state;

    if (handle < handles || handle >= handles + ROM_HANDLE_COUNT || handle->entry == 0)
    {
        return ROM_ERROR_BAD_FILE;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);
    memset(handle, 0, sizeof(*handle));
    iop_cpu_resume_interrupts(interrupt_state);
    file->private_data = 0;
    return 0;
}

static int rom_read(struct iop_file *file, void *buffer, int size)
{
    struct rom_handle *handle = file->private_data;
    unsigned int remaining;

    if (handle < handles || handle >= handles + ROM_HANDLE_COUNT || handle->entry == 0)
    {
        return ROM_ERROR_BAD_FILE;
    }

    if (size < 0)
    {
        return ROM_ERROR_INVALID;
    }

    remaining = handle->entry->size - handle->position;

    if ((unsigned int)size > remaining)
    {
        size = (int)remaining;
    }

    memcpy(buffer, handle->data + handle->position, (unsigned int)size);
    handle->position += (unsigned int)size;
    return size;
}

static int rom_write(MAYBE_UNUSED struct iop_file *file, MAYBE_UNUSED const void *buffer, MAYBE_UNUSED int size)
{
    return ROM_ERROR_IO;
}

static int rom_seek(struct iop_file *file, int offset, int origin)
{
    struct rom_handle *handle = file->private_data;
    long position;

    if (handle < handles || handle >= handles + ROM_HANDLE_COUNT || handle->entry == 0)
    {
        return ROM_ERROR_BAD_FILE;
    }

    switch (origin)
    {
    case IOP_SEEK_SET:
        position = offset;
        break;
    case IOP_SEEK_CURRENT:
        position = (long)handle->position + offset;
        break;
    case IOP_SEEK_END:
        position = (long)handle->entry->size + offset;
        break;
    default:
        return ROM_ERROR_INVALID;
    }

    if (position < 0)
    {
        return ROM_ERROR_INVALID;
    }

    if ((unsigned long)position > handle->entry->size)
    {
        position = handle->entry->size;
    }

    handle->position = (unsigned int)position;
    return (int)handle->position;
}

static struct iop_device_operations rom_operations =
{
    .initialize = (void *)no_operation,
    .deinitialize = (void *)no_operation,
    .format = (void *)no_operation,
    .open = rom_open,
    .close = rom_close,
    .read = rom_read,
    .write = rom_write,
    .seek = rom_seek,
    .control = (void *)no_operation,
    .remove = (void *)no_operation,
    .make_directory = (void *)no_operation,
    .remove_directory = (void *)no_operation,
    .open_directory = (void *)no_operation,
    .close_directory = (void *)no_operation,
    .read_directory = (void *)no_operation,
    .get_status = (void *)no_operation,
    .change_status = (void *)no_operation,
};

static struct iop_device rom_device =
{
    .name = "rom",
    .type = IOP_DEVICE_FILESYSTEM,
    .version = 1,
    .description = "TealBios ROM",
    .operations = &rom_operations,
};

int romdrv_initialize()
{
    memset(volumes, 0, sizeof(volumes));
    memset(handles, 0, sizeof(handles));
    find_rom((const unsigned char *)IOP_ROM0_BASE,
             (const unsigned char *)(IOP_ROM0_BASE + ROM0_SEARCH_SIZE), &volumes[0]);
    return 0;
}

int romdrv_register_volume(int unit, const void *address)
{
    int interrupt_state;
    int found;

    if ((unsigned int)unit >= ROM_VOLUME_COUNT)
    {
        return ROM_ERROR_ALREADY_REGISTERED;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    if (volumes[unit].base != 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return ROM_ERROR_ALREADY_REGISTERED;
    }

    found = find_rom(address, (const unsigned char *)address + 0x8000, &volumes[unit]);
    iop_cpu_resume_interrupts(interrupt_state);

    if (found)
    {
        return 0;
    }

    return ROM_ERROR_INVALID_IMAGE;
}

int romdrv_unregister_volume(int unit)
{
    int interrupt_state;

    if ((unsigned int)unit >= ROM_VOLUME_COUNT)
    {
        return ROM_ERROR_NOT_REGISTERED;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    if (volumes[unit].base == 0)
    {
        iop_cpu_resume_interrupts(interrupt_state);
        return ROM_ERROR_NOT_REGISTERED;
    }

    memset(&volumes[unit], 0, sizeof(volumes[unit]));
    iop_cpu_resume_interrupts(interrupt_state);
    return 0;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (iop_register_library_entries(iop_romdrv_exports()) != 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    romdrv_initialize();
    iop_delete_driver("rom");

    if (iop_add_driver(&rom_device) < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    return IOP_MODULE_RESIDENT;
}
