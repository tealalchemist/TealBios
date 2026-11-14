// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/shared/rom_image.h>

#include <common/bit.h>
#include <common/compiler.h>

static int name_equals(const char stored[UDNL_ROM_NAME_LENGTH],
                       const char *requested)
{
    u32 index;

    for (index = 0; index < UDNL_ROM_NAME_LENGTH; ++index)
    {
        char expected = requested[index];

        if (stored[index] != expected)
        {
            return 0;
        }

        if (expected == 0)
        {
            return 1;
        }
    }

    return requested[UDNL_ROM_NAME_LENGTH] == 0;
}

int udnl_open_rom_image(const void *start_address, u32 size,
                        struct udnl_rom_image *image)
{
    const u8 *start = start_address;
    const u8 *end = start + size;
    const u8 *cursor;
    u32 offset = 0;

    if (start == 0 || image == 0 || size < 32)
    {
        return -1;
    }

    const u32 entry_size = sizeof(struct udnl_rom_directory_entry);

    for (cursor = start; cursor + entry_size <= end; cursor += entry_size, offset += entry_size)
    {
        const struct udnl_rom_directory_entry *entry =
            (const struct udnl_rom_directory_entry *)cursor;

        if (name_equals(entry->name, "RESET") && (offset == 0 || ALIGN_UP(entry->size, 16) == offset))
        {
            const struct udnl_rom_directory_entry *directory = entry;
            const struct udnl_rom_directory_entry *scan = directory;
            u32 data_bytes = 0;
            u32 extended_bytes = 0;
            u32 entry_count = 0;
            u32 extended_data_size = 0;

            if ((const u8 *)(directory + 2) > end || !name_equals(directory[1].name, "ROMDIR"))
            {
                return -1;
            }

            while ((const u8 *)(scan + 1) <= end && scan->name[0] != 0)
            {
                u32 aligned_size = ALIGN_UP(scan->size, 16);

                if (data_bytes > size || scan->size > size - data_bytes)
                {
                    return -1;
                }

                if (entry_count == 2)
                {
                    if (!name_equals(scan->name, "EXTINFO"))
                    {
                        return -1;
                    }

                    extended_data_size = scan->size;
                }

                data_bytes += aligned_size;
                extended_bytes += scan->extended_information_size;
                ++entry_count;
                ++scan;
            }

            if ((const u8 *)(scan + 1) > end || entry_count < 3 || data_bytes > ALIGN_UP(size, 16))
            {
                return -1;
            }

            if ((entry_count + 1) * sizeof(*directory) > directory[1].size)
            {
                return -1;
            }

            if (extended_bytes != extended_data_size)
            {
                return -1;
            }

            if (directory[1].size > (u32)(end - (const u8 *)directory))
            {
                return -1;
            }

            if (extended_bytes > (u32)(end - ((const u8 *)directory + directory[1].size)))
            {
                return -1;
            }

            image->start = start;
            image->end = end;
            image->directory = directory;
            image->directory_end = (const u8 *)scan;
            image->extended_information = (const u8 *)directory
                                        + directory[1].size;
            return 0;
        }
    }

    return -1;
}

int udnl_find_rom_file(const struct udnl_rom_image *image,
                       const char *name, struct udnl_rom_file *file)
{
    const struct udnl_rom_directory_entry *entry;
    u32 data_offset = 0;
    u32 extended_offset = 0;

    if (image == 0 || name == 0 || file == 0)
    {
        return -1;
    }

    entry = image->directory;

    while ((const u8 *)entry < image->directory_end && entry->name[0] != 0)
    {
        if (name_equals(entry->name, name))
        {
            const u8 *data = image->start + data_offset;
            const u8 *extended = image->extended_information
                               + extended_offset;

            if (data > image->end || entry->size > (u32)(image->end - data) || extended > image->end)
            {
                return -1;
            }

            if (entry->extended_information_size > (u32)(image->end - extended))
            {
                return -1;
            }

            file->entry = entry;
            file->data = data;

            if (entry->extended_information_size != 0)
            {
                file->extended_information = extended;
            }
            else
            {
                file->extended_information = 0;
            }

            return 0;
        }

        data_offset += ALIGN_UP(entry->size, 16);
        extended_offset += entry->extended_information_size;
        ++entry;
    }

    return -1;
}
