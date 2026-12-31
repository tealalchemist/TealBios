// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// CDVDMAN drives the CD/DVD drive: disc type and status, the tray, the clock,
// and DMA sector reads. It also registers the `cdrom` IOMAN device.

#include <common/compiler.h>
#include <common/types.h>
#include <iop/cdvdman/cdvdman.h>
#include <iop/dmacman/dmacman.h>
#include <iop/ioman/ioman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/threadman/thsemap.h>

#include <iop/cdvdman/drive.h>

enum
{
    MAX_FILES = 8,
};

// ISO 9660 layout. The primary volume descriptor holds the root directory's
// record; each directory record locates one file or directory.
enum
{
    ISO_VOLUME_DESCRIPTOR_SECTOR = 16,
    ISO_DESCRIPTOR_TYPE = 0,
    ISO_DESCRIPTOR_IDENTIFIER = 1,
    ISO_DESCRIPTOR_VERSION = 6,
    ISO_DESCRIPTOR_ROOT_RECORD = 156,
    ISO_DESCRIPTOR_PRIMARY = 1,
    ISO_DESCRIPTOR_CURRENT_VERSION = 1,

    ISO_RECORD_LENGTH = 0,
    ISO_RECORD_EXTENDED_LENGTH = 1,
    // Both-endian fields; TealBios reads the little-endian half.
    ISO_RECORD_SECTOR = 2,
    ISO_RECORD_SIZE = 10,
    ISO_RECORD_YEAR = 18,
    ISO_RECORD_MONTH = 19,
    ISO_RECORD_DAY = 20,
    ISO_RECORD_HOUR = 21,
    ISO_RECORD_MINUTE = 22,
    ISO_RECORD_SECOND = 23,
    ISO_RECORD_FLAGS = 25,
    ISO_RECORD_NAME_LENGTH = 32,
    ISO_RECORD_NAME = 33,
    // A record with a one-byte name.
    ISO_RECORD_MINIMUM_LENGTH = 34,
    ISO_YEAR_BASE = 1900,

    ISO_DIRECTORY = 2,
    ISO_MULTI_EXTENT = 0x80,
};

static const char iso_identifier[] = "CD001";

struct iso_extent
{
    u32 sector;
    u32 size;
    u8 flags;
};

struct cdrom_handle
{
    struct iso_extent extent;
    u32 position;
    bool used;
};

struct iop_module_identity _irx_id =
{
    .name = "TealBios CDVDMAN",
    .version = IOP_CDVDMAN_MODULE_VERSION,
};
extern void *iop_cdvdman_exports();

static int filesystem_lock;
static struct cdrom_handle handles[MAX_FILES];
static u8 sector_buffer[CDVD_SECTOR_SIZE] __attribute__((aligned(16)));

static u32 read_le32(const u8 *data)
{
    return (u32)data[0] | ((u32)data[1] << 8)
        | ((u32)data[2] << 16) | ((u32)data[3] << 24);
}

static struct iso_extent read_extent(const u8 *record)
{
    return (struct iso_extent)
    {
        .sector = read_le32(record + ISO_RECORD_SECTOR) + record[ISO_RECORD_EXTENDED_LENGTH],
        .size = read_le32(record + ISO_RECORD_SIZE),
        .flags = record[ISO_RECORD_FLAGS],
    };
}

static bool separator(char character)
{
    return character == '/' || character == '\\';
}

static u8 uppercase(u8 character)
{
    if (character >= 'a' && character <= 'z')
    {
        return character - ('a' - 'A');
    }

    return character;
}

static bool name_matches(const u8 *name, u32 size,
                         const char *component, u32 length)
{
    // Scarface (SLUS-21111) requests SLUS_211.11; in SYSTEM.CNF.
    // Its ISO directory entry is SLUS_211.11;1.
    if (length > 1 && component[length - 1] == ';')
    {
        --length;
    }

    bool explicit_version = false;

    for (u32 index = 0; index < length; ++index)
    {
        if (index >= size || uppercase(name[index]) != uppercase((u8)component[index]))
        {
            return false;
        }

        explicit_version |= component[index] == ';';
    }

    return length == size ||
           (!explicit_version && length < size && name[length] == ';');
}

static int find_child(struct iso_extent directory, const char *name,
                      u32 length, struct iso_extent *child,
                      struct iop_cdvd_file *file)
{
    for (u32 offset = 0; offset < directory.size;)
    {
        if (!cdvd_read_sectors(directory.sector + offset / CDVD_SECTOR_SIZE, 1, sector_buffer))
        {
            return IOMAN_ERROR_IO;
        }

        u32 remaining = directory.size - offset;
        u32 limit;

        if (remaining < CDVD_SECTOR_SIZE)
        {
            limit = remaining;
        }
        else
        {
            limit = CDVD_SECTOR_SIZE;
        }

        for (u32 cursor = 0; cursor < limit;)
        {
            const u8 *record = sector_buffer + cursor;
            u32 size = record[ISO_RECORD_LENGTH];

            if (size == 0)
            {
                break;
            }

            const u32 name_size = record[ISO_RECORD_NAME_LENGTH];
            const bool record_valid = size >= ISO_RECORD_MINIMUM_LENGTH && size <= limit - cursor
                                      && name_size <= size - ISO_RECORD_NAME;

            if (!record_valid)
            {
                return IOMAN_ERROR_IO;
            }

            if (name_matches(record + ISO_RECORD_NAME, name_size, name, length))
            {
                *child = read_extent(record);

                if (child->flags & ISO_MULTI_EXTENT)
                {
                    return IOMAN_ERROR_IO;
                }

                if (file != 0 && !(child->flags & ISO_DIRECTORY))
                {
                    file->sector = child->sector;
                    file->size = child->size;

                    // Copy the name, cut to fit with room for its terminator.
                    u32 name_length = name_size;

                    if (name_length > sizeof(file->name) - 1)
                    {
                        name_length = sizeof(file->name) - 1;
                    }

                    for (u32 index = 0; index < sizeof(file->name); ++index)
                    {
                        file->name[index] = '\0';

                        if (index < name_length)
                        {
                            file->name[index] = (char)record[ISO_RECORD_NAME + index];
                        }
                    }

                    // SCPH-39001's ordinal 10 returns a 32-byte record.
                    // Its date stores minute before second and a full LE year.
                    u32 year = ISO_YEAR_BASE + record[ISO_RECORD_YEAR];
                    file->date[0] = 0;
                    file->date[1] = record[ISO_RECORD_MINUTE];
                    file->date[2] = record[ISO_RECORD_SECOND];
                    file->date[3] = record[ISO_RECORD_HOUR];
                    file->date[4] = record[ISO_RECORD_DAY];
                    file->date[5] = record[ISO_RECORD_MONTH];
                    file->date[6] = (u8)year;
                    file->date[7] = (u8)(year >> 8);
                }

                return 0;
            }

            cursor += size;
        }

        offset += limit;
    }

    return IOMAN_ERROR_NO_ENTRY;
}

static int find_file(const char *path, struct iso_extent *extent,
                     struct iop_cdvd_file *file)
{
    if (!cdvd_read_sectors(ISO_VOLUME_DESCRIPTOR_SECTOR, 1, sector_buffer))
    {
        return IOMAN_ERROR_IO;
    }

    for (u32 index = 0; index < sizeof(iso_identifier) - 1; ++index)
    {
        if (sector_buffer[ISO_DESCRIPTOR_IDENTIFIER + index] != (u8)iso_identifier[index])
        {
            return IOMAN_ERROR_IO;
        }
    }

    const u8 *root = sector_buffer + ISO_DESCRIPTOR_ROOT_RECORD;
    const bool primary = sector_buffer[ISO_DESCRIPTOR_TYPE] == ISO_DESCRIPTOR_PRIMARY
                         && sector_buffer[ISO_DESCRIPTOR_VERSION] == ISO_DESCRIPTOR_CURRENT_VERSION;

    if (!primary || root[ISO_RECORD_LENGTH] < ISO_RECORD_MINIMUM_LENGTH)
    {
        return IOMAN_ERROR_IO;
    }

    *extent = read_extent(root);

    while (separator(*path))
    {
        ++path;
    }

    while (*path)
    {
        const char *start = path;

        while (*path && !separator(*path))
        {
            ++path;
        }

        if (!(extent->flags & ISO_DIRECTORY))
        {
            return IOMAN_ERROR_NO_ENTRY;
        }

        int result = find_child(*extent, start, (u32)(path - start), extent, file);

        if (result < 0)
        {
            return result;
        }

        while (separator(*path))
        {
            ++path;
        }
    }

    if ((extent->flags & ISO_DIRECTORY) || extent->size > 0x7fffffff)
    {
        return IOMAN_ERROR_INVALID;
    }

    return 0;
}

int iop_cdvd_search_file(struct iop_cdvd_file *file, const char *path)
{
    const bool valid_path = file != 0 && path != 0 && *path == '\\';

    if (!valid_path || iop_wait_semaphore(filesystem_lock) < 0)
    {
        return 0;
    }

    struct iso_extent extent;
    struct iop_cdvd_file found;
    const int result = find_file(path, &extent, &found);
    iop_signal_semaphore(filesystem_lock);

    if (result < 0)
    {
        return 0;
    }

    *file = found;
    return 1;
}

static int cdrom_open(struct iop_file *file, const char *name,
                      int flags, MAYBE_UNUSED int mode)
{
    if (file->unit != 0 || (flags & IOP_OPEN_ACCESS_MASK) != IOP_OPEN_READ_ONLY)
    {
        return IOMAN_ERROR_INVALID;
    }

    if (iop_wait_semaphore(filesystem_lock) < 0)
    {
        return IOMAN_ERROR_IO;
    }

    int result = IOMAN_ERROR_TOO_MANY_FILES;

    for (u32 index = 0; index < MAX_FILES; ++index)
    {
        struct cdrom_handle *handle = &handles[index];

        if (handle->used)
        {
            continue;
        }

        result = find_file(name, &handle->extent, 0);

        if (result == 0)
        {
            handle->used = true;
            handle->position = 0;
            file->private_data = handle;
        }

        break;
    }

    iop_signal_semaphore(filesystem_lock);
    return result;
}

static int cdrom_close(struct iop_file *file)
{
    struct cdrom_handle *handle = file->private_data;

    if (iop_wait_semaphore(filesystem_lock) < 0)
    {
        return IOMAN_ERROR_IO;
    }

    handle->used = false;
    file->private_data = 0;
    iop_signal_semaphore(filesystem_lock);
    return 0;
}

static int cdrom_read(struct iop_file *file, void *buffer, int size)
{
    struct cdrom_handle *handle = file->private_data;
    u8 *output = buffer;

    if (size < 0 || (size != 0 && !buffer))
    {
        return IOMAN_ERROR_INVALID;
    }

    if (iop_wait_semaphore(filesystem_lock) < 0)
    {
        return IOMAN_ERROR_IO;
    }

    u32 remaining;

    if (handle->position < handle->extent.size)
    {
        remaining = handle->extent.size - handle->position;
    }
    else
    {
        remaining = 0;
    }

    if (remaining > (u32)size)
    {
        remaining = (u32)size;
    }

    int total = 0;

    while (remaining != 0)
    {
        u32 within = handle->position % CDVD_SECTOR_SIZE;
        u32 sector = handle->extent.sector + handle->position / CDVD_SECTOR_SIZE;

        if (within == 0 && ((uptr)output & 3) == 0 && remaining >= CDVD_SECTOR_SIZE)
        {
            u32 count = remaining / CDVD_SECTOR_SIZE;

            if (count > CDVD_READ_MAX_SECTORS)
            {
                count = CDVD_READ_MAX_SECTORS;
            }

            if (!cdvd_read_sectors(sector, count, output))
            {
                if (total == 0)
                {
                    total = IOMAN_ERROR_IO;
                }

                break;
            }

            u32 bytes = count * CDVD_SECTOR_SIZE;
            output += bytes;
            handle->position += bytes;
            remaining -= bytes;
            total += (int)bytes;
            continue;
        }

        if (!cdvd_read_sectors(sector, 1, sector_buffer))
        {
            if (total == 0)
            {
                total = IOMAN_ERROR_IO;
            }

            break;
        }

        u32 chunk = CDVD_SECTOR_SIZE - within;

        if (chunk > remaining)
        {
            chunk = remaining;
        }

        for (u32 index = 0; index < chunk; ++index)
        {
            output[index] = sector_buffer[within + index];
        }

        output += chunk;
        handle->position += chunk;
        remaining -= chunk;
        total += (int)chunk;
    }

    iop_signal_semaphore(filesystem_lock);
    return total;
}

static int cdrom_seek(struct iop_file *file, int offset, int origin)
{
    struct cdrom_handle *handle = file->private_data;

    if (iop_wait_semaphore(filesystem_lock) < 0)
    {
        return IOMAN_ERROR_IO;
    }

    s64 position = offset;

    switch (origin)
    {
    case IOP_SEEK_SET:
        break;
    case IOP_SEEK_CURRENT:
        position += handle->position;
        break;
    case IOP_SEEK_END:
        position += handle->extent.size;
        break;
    default:
        position = -1;
        break;
    }

    int result = IOMAN_ERROR_INVALID;

    if (position >= 0 && position <= 0x7fffffff)
    {
        handle->position = (u32)position;
        result = (int)position;
    }

    iop_signal_semaphore(filesystem_lock);
    return result;
}

static int cdrom_lifecycle(MAYBE_UNUSED struct iop_device *device)
{
    return 0;
}

static struct iop_device_operations cdrom_operations =
{
    .initialize = cdrom_lifecycle,
    .deinitialize = cdrom_lifecycle,
    .open = cdrom_open,
    .close = cdrom_close,
    .read = cdrom_read,
    .seek = cdrom_seek,
};

static struct iop_device cdrom_device =
{
    .name = "cdrom",
    .type = IOP_DEVICE_FILESYSTEM,
    .version = 1,
    .description = "Read-only optical disc filesystem",
    .operations = &cdrom_operations,
};

int iop_cdvd_init(int mode)
{
    return mode >= 0 && mode <= 2;
}

int iop_cdvd_read(u32 sector, u32 count, void *destination,
                  const struct iop_cdvd_read_mode *mode)
{
    if (mode && mode->sector_format != 0)
    {
        return 0;
    }

    if (iop_wait_semaphore(filesystem_lock) < 0)
    {
        return 0;
    }

    int result = cdvd_read_sectors(sector, count, destination);
    iop_signal_semaphore(filesystem_lock);
    return result;
}

int iop_cdvd_sync(MAYBE_UNUSED int mode)
{
    // The drive waits for both read completion and DMA before returning.
    return 0;
}

int cdvdman_unsupported()
{
    return 0;
}

int cdvdman_deinit()
{
    iop_delete_driver(cdrom_device.name);
    iop_dma_disable_channel(IOP_DMA_CDVD);
    iop_delete_semaphore(filesystem_lock);
    return 0;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    struct iop_semaphore_parameters mutex =
    {
        .initial_count = 1,
        .maximum_count = 1,
    };

    filesystem_lock = iop_create_semaphore(&mutex);

    if (filesystem_lock < 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    iop_dma_set_priority(IOP_DMA_CDVD, 3);
    iop_dma_enable_channel(IOP_DMA_CDVD);

    if (iop_add_driver(&cdrom_device) >= 0)
    {
        if (iop_register_library_entries(iop_cdvdman_exports()) == 0)
        {
            return IOP_MODULE_RESIDENT;
        }

        iop_delete_driver(cdrom_device.name);
    }

    iop_dma_disable_channel(IOP_DMA_CDVD);
    iop_delete_semaphore(filesystem_lock);
    return IOP_MODULE_NON_RESIDENT;
}
