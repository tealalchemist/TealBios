// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <iop/shared/rom_image.h>

enum
{
    UDNL_MAX_IMAGES = 4,
    UDNL_MAX_INCLUDE_DEPTH = 4,
};

struct udnl_image_set
{
    struct udnl_rom_image images[UDNL_MAX_IMAGES];
    u32 count;
};

struct udnl_boot_plan
{
    void *start_address;
    const void *modules[UDNL_MAX_MODULES];
    u32 module_sizes[UDNL_MAX_MODULES];
    u32 module_count;
};

int udnl_build_boot_plan(const struct udnl_image_set *images,
                         struct udnl_boot_plan *plan);
