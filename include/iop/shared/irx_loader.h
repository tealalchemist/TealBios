// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// Identity value for a module without an identity record.
enum
{
    IRX_NO_IDENTITY = 0xffffffff,
};

struct udnl_irx_information
{
    u32 entry;
    u32 global_pointer;
    u32 identity;
    u32 text_size;
    u32 data_size;
    u32 bss_size;
    u32 memory_size;
};

int udnl_probe_irx(const void *image, u32 image_size,
                   struct udnl_irx_information *information);
int udnl_load_irx(const void *image, u32 image_size, void *destination,
                  u32 load_address,
                  struct udnl_irx_information *information);
