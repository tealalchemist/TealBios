// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

enum
{
    UDNL_ROM_NAME_LENGTH = 10,
    UDNL_MAX_MODULES = 256,
};

struct udnl_rom_directory_entry
{
    char name[UDNL_ROM_NAME_LENGTH];
    u16 extended_information_size;
    u32 size;
} __attribute__((packed));

struct udnl_rom_image
{
    const u8 *start;
    const u8 *end;
    const struct udnl_rom_directory_entry *directory;
    const u8 *directory_end;
    const u8 *extended_information;
};

struct udnl_rom_file
{
    const struct udnl_rom_directory_entry *entry;
    const u8 *data;
    const u8 *extended_information;
};

int udnl_open_rom_image(const void *start, u32 size,
                        struct udnl_rom_image *image);
int udnl_find_rom_file(const struct udnl_rom_image *image,
                       const char *name, struct udnl_rom_file *file);
