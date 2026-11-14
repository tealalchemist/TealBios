// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// IOPBOOT is the first IOP program after RESET. It reads IOPBTCONF from the
// ROM, plans where each boot module goes, and hands that plan to LOADCORE
// through the reset data.

#include <common/compiler.h>
#include <common/types.h>

#include <iop/hw/addresses.h>
#include <iop/shared/boot_failure.h>
#include <iop/shared/boot_plan.h>
#include <iop/shared/reset_data.h>

enum
{
    IOPBOOT_RESET_BLOCK = 0x00020000,
};

extern void udnl_boot(struct udnl_reset_block *block,
                      const struct udnl_boot_plan *plan);

void iopboot_main(u32 memory_megabytes, u32 boot_mode, char *command,
                  MAYBE_UNUSED u32 unused)
{
    struct udnl_image_set images;
    struct udnl_boot_plan plan;
    struct udnl_reset_block *block =
        (struct udnl_reset_block *)(uptr)IOPBOOT_RESET_BLOCK;
    u32 index;

    images.count = 0;

    if (udnl_open_rom_image((const void *)IOP_ROM0_BASE, IOP_ROM0_SIZE, &images.images[0]) < 0)
    {
        goto failed;
    }

    images.count = 1;

    if (udnl_build_boot_plan(&images, &plan) < 0)
    {
        goto failed;
    }

    if (memory_megabytes < 2)
    {
        block->data.memory_megabytes = 2;
    }
    else
    {
        block->data.memory_megabytes = memory_megabytes;
    }

    block->data.boot_mode = boot_mode;
    block->data.command = (u32)(uptr)command;
    block->data.start_address = (u32)(uptr)plan.start_address;
    block->data.image_buffer = 0;
    block->data.image_buffer_size = 0;
    block->data.module_count = plan.module_count;
    block->data.modules = IOPBOOT_RESET_BLOCK + sizeof(block->data);

    for (index = 0; index < UDNL_MAX_MODULES; ++index)
    {
        if (index < plan.module_count)
        {
            block->modules[index] = (u32)(uptr)plan.modules[index];
        }
        else
        {
            block->modules[index] = 0;
        }
    }

    udnl_boot(block, &plan);

failed:
    for (;;)
    {
        *(volatile u8 *)IOP_BOOT_FAILURE_MARKER = IOP_BOOT_FAILURE_VALUE;
    }
}
