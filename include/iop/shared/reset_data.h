// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <iop/shared/boot_plan.h>

struct udnl_reset_data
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

struct udnl_reset_block
{
    struct udnl_reset_data data;
    u32 modules[UDNL_MAX_MODULES];
};

void udnl_prepare_reset_block(struct udnl_reset_block *block,
                              const struct udnl_boot_plan *plan,
                              u32 memory_megabytes, u32 block_address,
                              u32 image_buffer, u32 image_buffer_size);
