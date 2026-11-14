// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/shared/reset_data.h>

#include <iop/loadcore/loadcore.h>

void udnl_prepare_reset_block(struct udnl_reset_block *block,
                              const struct udnl_boot_plan *plan,
                              u32 memory_megabytes, u32 block_address,
                              u32 image_buffer, u32 image_buffer_size)
{
    u32 index;

    block->data.memory_megabytes = memory_megabytes;
    block->data.boot_mode = IOP_BOOT_COLD;
    block->data.command = 0;
    block->data.start_address = (u32)(uptr)plan->start_address;
    block->data.image_buffer = image_buffer;
    block->data.image_buffer_size = image_buffer_size;
    block->data.module_count = plan->module_count;
    block->data.modules = block_address + sizeof(block->data);

    for (index = 0; index < UDNL_MAX_MODULES; ++index)
    {
        if (index < plan->module_count)
        {
            block->modules[index] = (u32)(uptr)plan->modules[index];
        }
        else
        {
            block->modules[index] = 0;
        }
    }
}
