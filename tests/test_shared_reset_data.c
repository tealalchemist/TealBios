// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <stdio.h>

#include <iop/loadcore/loadcore.h>
#include <iop/shared/reset_data.h>

int main()
{
    struct udnl_boot_plan plan = {0};
    struct udnl_reset_block block;

    plan.start_address = (void *)(uptr)0x800;
    plan.module_count = 3;
    plan.modules[0] = (const void *)(uptr)0xbfc10000;
    plan.modules[1] = (const void *)(uptr)0xbfc12000;
    plan.modules[2] = (const void *)(uptr)0x00104000;
    udnl_prepare_reset_block(&block, &plan, 2, 0x001f0000,
                             0x001f0420, 0x8000);
    if (sizeof(block.data) != 0x20 || block.data.memory_megabytes != 2)
    {
        return 1;
    }

    if (block.data.boot_mode != IOP_BOOT_COLD || block.data.start_address != 0x800)
    {
        return 1;
    }

    if (block.data.modules != 0x001f0020 || block.data.image_buffer != 0x001f0420)
    {
        return 1;
    }

    if (block.data.image_buffer_size != 0x8000 || block.data.module_count != 3)
    {
        return 1;
    }

    if (block.modules[0] != 0xbfc10000 || block.modules[1] != 0xbfc12000)
    {
        return 1;
    }

    if (block.modules[2] != 0x00104000 || block.modules[3] != 0)
    {
        return 1;
    }

    puts("UDNL reset block: ABI layout validated");
    return 0;
}
