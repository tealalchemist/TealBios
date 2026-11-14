// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// IOMAN is the IOP file layer. Drivers such as ROMDRV and CDVDMAN register
// devices, and file calls (open, read, seek and the rest) are routed to the
// driver named in the path, such as `rom0:`.

#include <common/compiler.h>
#include <common/types.h>
#include <common/log.h>
#include <iop/intrman/intrman.h>
#include <iop/ioman/ioman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sysclib/sysclib.h>

enum
{
    IOMAN_DEVICE_LIMIT = 16,
    IOMAN_FILE_LIMIT = 16,
    IOMAN_ERROR_BAD_FILE = -9,
    IOMAN_ERROR_NO_DEVICE = -19,
    IOMAN_ERROR_INVALID = -22,
    IOMAN_ERROR_TOO_MANY_FILES = -24,
};

// Device calls that take a path instead of an open file.
enum path_operation
{
    PATH_REMOVE,
    PATH_MAKE_DIRECTORY,
    PATH_REMOVE_DIRECTORY,
    PATH_GET_STATUS,
    PATH_CHANGE_STATUS,
};

static struct iop_device *devices[IOMAN_DEVICE_LIMIT];
static struct iop_file files[IOMAN_FILE_LIMIT];
static struct iop_device reserved_file_marker;

struct iop_module_identity _irx_id =
{
    .name = "TealBios IOMAN",
    .version = 0x0101,
};

extern void *iop_ioman_exports();

static int strings_equal(const char *left, const char *right)
{
    while (*left != 0 && *left == *right)
    {
        ++left;
        ++right;
    }

    return *left == *right;
}

static int tty_initialize(MAYBE_UNUSED struct iop_device *device)
{
    return 0;
}

static int tty_format(MAYBE_UNUSED struct iop_file *file)
{
    return 0;
}

static int tty_open(MAYBE_UNUSED struct iop_file *file, MAYBE_UNUSED const char *name, MAYBE_UNUSED int flags,
                    MAYBE_UNUSED int mode)
{
    return 0;
}

static int tty_close(MAYBE_UNUSED struct iop_file *file)
{
    return 0;
}

static int tty_read(MAYBE_UNUSED struct iop_file *file, MAYBE_UNUSED void *buffer, MAYBE_UNUSED int size)
{
    return 0;
}

static int tty_write(MAYBE_UNUSED struct iop_file *file, const void *buffer, int size)
{
    const char *bytes = buffer;
    char line[128];

    for (int offset = 0; offset < size;)
    {
        int length = 0;

        while (offset < size && length < (int)sizeof(line) - 1)
        {
            const char byte = bytes[offset++];

            if (byte == 0)
            {
                break;
            }

            line[length++] = byte;
        }

        line[length] = 0;

        if (length != 0)
        {
            iop_kernel_printf("%s", line);
        }
    }

    return size;
}

static int tty_seek(MAYBE_UNUSED struct iop_file *file, MAYBE_UNUSED int offset, MAYBE_UNUSED int origin)
{
    return 0;
}

static int tty_other()
{
    return 0;
}

static struct iop_device_operations tty_operations =
{
    .initialize = tty_initialize,
    .deinitialize = tty_initialize,
    .format = tty_format,
    .open = tty_open,
    .close = tty_close,
    .read = tty_read,
    .write = tty_write,
    .seek = tty_seek,
    .control = (void *)tty_other,
    .remove = (void *)tty_other,
    .make_directory = (void *)tty_other,
    .remove_directory = (void *)tty_other,
    .open_directory = (void *)tty_other,
    .close_directory = (void *)tty_other,
    .read_directory = (void *)tty_other,
    .get_status = (void *)tty_other,
    .change_status = (void *)tty_other,
};

static struct iop_device tty_device =
{
    .name = "tty",
    .type = 1,
    .version = 1,
    .description = "CONSOLE",
    .operations = &tty_operations,
};

static struct iop_file *get_file(int descriptor)
{
    if ((u32)descriptor >= IOMAN_FILE_LIMIT || files[descriptor].device == 0)
    {
        return 0;
    }

    if (files[descriptor].device == &reserved_file_marker)
    {
        return 0;
    }

    return &files[descriptor];
}

static struct iop_file *reserve_file()
{
    struct iop_file *file = 0;
    int interrupt_state;
    int index;

    iop_cpu_suspend_interrupts(&interrupt_state);

    for (index = 0; index < IOMAN_FILE_LIMIT; ++index)
    {
        if (files[index].device == 0)
        {
            files[index].device = &reserved_file_marker;
            file = &files[index];
            break;
        }
    }

    iop_cpu_resume_interrupts(interrupt_state);
    return file;
}

static void release_file(struct iop_file *file)
{
    int interrupt_state;
    iop_cpu_suspend_interrupts(&interrupt_state);
    memset(file, 0, sizeof(*file));
    iop_cpu_resume_interrupts(interrupt_state);
}

static const char *find_device(const char *path, int *unit,
                               struct iop_device **device)
{
    const char *colon;
    const char *digits;
    u32 name_length;
    int index;
    int parsed_unit = 0;

    while (*path == ' ')
    {
        ++path;
    }

    colon = path;

    while (*colon != 0 && *colon != ':')
    {
        ++colon;
    }

    if (*colon != ':')
    {
        return 0;
    }

    digits = colon;

    while (digits != path && digits[-1] >= '0' && digits[-1] <= '9')
    {
        --digits;
    }

    for (const char *cursor = digits; cursor != colon; ++cursor)
    {
        parsed_unit = parsed_unit * 10 + (*cursor - '0');
    }

    name_length = (u32)(digits - path);

    for (index = 0; index < IOMAN_DEVICE_LIMIT; ++index)
    {
        const char *name;
        u32 position = 0;

        if (devices[index] == 0 || devices[index]->name == 0)
        {
            continue;
        }

        name = devices[index]->name;

        while (position < name_length && name[position] == path[position])
        {
            ++position;
        }

        if (position == name_length && name[position] == 0)
        {
            *unit = parsed_unit;
            *device = devices[index];
            return colon + 1;
        }
    }

    return 0;
}

int iop_add_driver(struct iop_device *device)
{
    int interrupt_state;
    int index;

    if (device == 0 || device->name == 0 || device->operations == 0)
    {
        return IOMAN_ERROR_INVALID;
    }

    iop_cpu_suspend_interrupts(&interrupt_state);

    for (index = 0; index < IOMAN_DEVICE_LIMIT; ++index)
    {
        if (devices[index] != 0 && strings_equal(devices[index]->name, device->name))
        {
            iop_cpu_resume_interrupts(interrupt_state);
            return -1;
        }
    }

    for (index = 0; index < IOMAN_DEVICE_LIMIT; ++index)
    {
        if (devices[index] == 0)
        {
            devices[index] = device;
            break;
        }
    }

    iop_cpu_resume_interrupts(interrupt_state);

    if (index == IOMAN_DEVICE_LIMIT)
    {
        return -1;
    }

    if (device->operations->initialize(device) < 0)
    {
        devices[index] = 0;
        return -1;
    }

    return 0;
}

int iop_delete_driver(const char *name)
{
    int index;

    for (index = 0; index < IOMAN_DEVICE_LIMIT; ++index)
    {
        if (devices[index] != 0 && strings_equal(devices[index]->name, name))
        {
            int result = devices[index]->operations->deinitialize(
                devices[index]);
            devices[index] = 0;
            return result;
        }
    }

    return -1;
}

int iop_open(const char *path, int flags, int mode)
{
    struct iop_file *file = reserve_file();
    const char *name;
    int result;

    if (file == 0)
    {
        return IOMAN_ERROR_TOO_MANY_FILES;
    }

    name = find_device(path, &file->unit, &file->device);

    if (name == 0)
    {
        release_file(file);
        return IOMAN_ERROR_NO_DEVICE;
    }

    file->mode = flags;
    result = file->device->operations->open(file, name, flags, mode);

    if (result < 0)
    {
        release_file(file);
        return result;
    }

    return (int)(file - files);
}

int iop_close(int descriptor)
{
    struct iop_file *file = get_file(descriptor);
    int result;

    if (file == 0)
    {
        return IOMAN_ERROR_BAD_FILE;
    }

    result = file->device->operations->close(file);
    release_file(file);
    return result;
}

int iop_read(int descriptor, void *destination, int size)
{
    struct iop_file *file = get_file(descriptor);

    if (file == 0 || (file->mode & 1) == 0)
    {
        return IOMAN_ERROR_BAD_FILE;
    }

    return file->device->operations->read(file, destination, size);
}

int iop_write(int descriptor, const void *source, int size)
{
    struct iop_file *file = get_file(descriptor);

    if (file == 0 || (file->mode & 2) == 0)
    {
        return IOMAN_ERROR_BAD_FILE;
    }

    return file->device->operations->write(file, source, size);
}

int iop_seek(int descriptor, int offset, int origin)
{
    struct iop_file *file = get_file(descriptor);

    if (file == 0)
    {
        return IOMAN_ERROR_BAD_FILE;
    }

    if ((u32)origin > 2)
    {
        return IOMAN_ERROR_INVALID;
    }

    return file->device->operations->seek(file, offset, origin);
}

int iop_control(int descriptor, int command, void *argument)
{
    struct iop_file *file = get_file(descriptor);

    if (file == 0)
    {
        return IOMAN_ERROR_BAD_FILE;
    }

    return file->device->operations->control(file, command, argument);
}

static int run_path_operation(const char *path, enum path_operation operation, void *argument, u32 mask)
{
    struct iop_file file;
    const char *name;
    memset(&file, 0, sizeof(file));
    name = find_device(path, &file.unit, &file.device);

    if (name == 0)
    {
        return IOMAN_ERROR_NO_DEVICE;
    }

    switch (operation)
    {
    case PATH_REMOVE:
        return file.device->operations->remove(&file, name);
    case PATH_MAKE_DIRECTORY:
        return file.device->operations->make_directory(&file, name);
    case PATH_REMOVE_DIRECTORY:
        return file.device->operations->remove_directory(&file, name);
    case PATH_GET_STATUS:
        return file.device->operations->get_status(&file, name, argument);
    case PATH_CHANGE_STATUS:
        return file.device->operations->change_status(&file, name, argument, mask);
    }

    return IOMAN_ERROR_INVALID;
}

int iop_remove(const char *path)
{
    return run_path_operation(path, PATH_REMOVE, 0, 0);
}

int iop_make_directory(const char *path)
{
    return run_path_operation(path, PATH_MAKE_DIRECTORY, 0, 0);
}

int iop_remove_directory(const char *path)
{
    return run_path_operation(path, PATH_REMOVE_DIRECTORY, 0, 0);
}

int iop_open_directory(const char *path, MAYBE_UNUSED int mode)
{
    struct iop_file *file = reserve_file();
    const char *name;
    int result;

    if (file == 0)
    {
        return IOMAN_ERROR_TOO_MANY_FILES;
    }

    name = find_device(path, &file->unit, &file->device);

    if (name == 0)
    {
        release_file(file);
        return IOMAN_ERROR_NO_DEVICE;
    }

    result = file->device->operations->open_directory(file, name);

    if (result < 0)
    {
        release_file(file);
        return result;
    }

    return (int)(file - files);
}

int iop_close_directory(int descriptor)
{
    struct iop_file *file = get_file(descriptor);
    int result;

    if (file == 0)
    {
        return IOMAN_ERROR_BAD_FILE;
    }

    result = file->device->operations->close_directory(file);
    release_file(file);
    return result;
}

int iop_read_directory(int descriptor, void *entry)
{
    struct iop_file *file = get_file(descriptor);

    if (file == 0)
    {
        return IOMAN_ERROR_BAD_FILE;
    }

    return file->device->operations->read_directory(file, entry);
}

int iop_get_status(const char *path, void *status)
{
    return run_path_operation(path, PATH_GET_STATUS, status, 0);
}

int iop_change_status(const char *path, void *status, unsigned int mask)
{
    return run_path_operation(path, PATH_CHANGE_STATUS, status, mask);
}

int iop_format_device(const char *path)
{
    struct iop_file file;
    memset(&file, 0, sizeof(file));

    if (find_device(path, &file.unit, &file.device) == 0)
    {
        return IOMAN_ERROR_NO_DEVICE;
    }

    return file.device->operations->format(&file);
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (iop_register_library_entries(iop_ioman_exports()) != 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    memset(devices, 0, sizeof(devices));
    memset(files, 0, sizeof(files));
    iop_add_driver(&tty_device);
    iop_open("tty00:", 3, 0);
    iop_open("tty00:", 2, 0);
    return IOP_MODULE_RESIDENT;
}
