// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// UDNL reboots the IOP into a new set of modules. It reads the image file named
// in its first argument, combines its modules with the ROM's, and reboots into
// the result. EELOAD runs it with `rom0:EELOADCNF` before it starts a disc.

#include <common/bit.h>
#include <common/compiler.h>
#include <common/types.h>
#include <iop/intrman/intrman.h>
#include <iop/ioman/ioman.h>
#include <iop/irx/module.h>
#include <iop/sysmem/sysmem.h>

#include <iop/hw/addresses.h>
#include <iop/shared/boot_plan.h>
#include <iop/shared/reset_data.h>

struct iop_module_identity _irx_id =
{
    .name = "TealBios UDNL",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void udnl_boot(struct udnl_reset_block *block,
                      const struct udnl_boot_plan *plan);
extern u8 __iop_module_end[];

static void *reserve_high_memory(u32 size)
{
    // SCPH-39001 UDNL begins searching at its relocated module end.
    // Burnout Revenge regressed after CDSEARCHFILE changed the low-memory
    // layout: its rounded sector read overwrote an adjacent GTFS descriptor.
    // Keep the reboot image above the executing UDNL, as the stock ROM does.
    uptr cursor = (uptr)__iop_module_end;

    for (;;)
    {
        uptr raw_block = (uptr)iop_query_block_top_address((void *)cursor);
        void *block;
        int block_size;
        u32 magnitude;

        if (raw_block == IOP_SYSMEM_NO_BLOCK)
        {
            return 0;
        }

        block = (void *)(raw_block & ~IOP_SYSMEM_FREE_FLAG);
        block_size = iop_query_block_size(block);
        magnitude = (u32)block_size & 0x7fffffff;

        if (block_size < 0 && magnitude >= size)
        {
            return iop_allocate_system_memory(IOP_ALLOCATE_AT_ADDRESS, size, block);
        }

        if (magnitude == 0)
        {
            return 0;
        }

        cursor = ((uptr)block & 0x7fffffff) + magnitude;
    }
}

static int file_size(const char *path)
{
    int descriptor = iop_open(path, IOP_OPEN_READ_ONLY, 0);
    int size;

    if (descriptor < 0)
    {
        return descriptor;
    }

    size = iop_seek(descriptor, 0, IOP_SEEK_END);
    iop_close(descriptor);
    return size;
}

static int read_file(const char *path, void *destination, u32 size)
{
    int descriptor = iop_open(path, IOP_OPEN_READ_ONLY, 0);
    u32 total = 0;

    if (descriptor < 0)
    {
        return descriptor;
    }

    if (iop_seek(descriptor, 0, IOP_SEEK_SET) < 0)
    {
        iop_close(descriptor);
        return -1;
    }

    while (total < size)
    {
        int result = iop_read(descriptor, (u8 *)destination + total,
                              (int)(size - total));

        if (result <= 0)
        {
            iop_close(descriptor);
            return -1;
        }

        total += (u32)result;
    }

    iop_close(descriptor);
    return 0;
}

int _start(int argc, char **argv)
{
    static struct udnl_image_set images;
    static struct udnl_boot_plan plan;
    struct udnl_reset_block *block;
    u8 *external_image = 0;
    u32 external_size = 0;
    u32 storage_size = sizeof(*block);
    u32 protected_start;
    u32 protected_size;

    images.count = 0;

    if (udnl_open_rom_image((const void *)IOP_ROM0_BASE, IOP_ROM0_SIZE, &images.images[0]) < 0)
    {
        iop_kernel_printf("TealBios UDNL: ROM directory unavailable\n");
        return IOP_MODULE_NON_RESIDENT;
    }

    images.count = 1;

    if (argc > 1 && argv[1] != 0)
    {
        int size = file_size(argv[1]);

        if (size <= 0)
        {
            iop_kernel_printf("TealBios UDNL: cannot open %s\n", argv[1]);
            return IOP_MODULE_NON_RESIDENT;
        }

        external_size = (u32)size;
        storage_size += ALIGN_UP(external_size, 16);
    }

    block = reserve_high_memory(storage_size);

    if (block == 0)
    {
        iop_kernel_printf("TealBios UDNL: protected allocation failed\n");
        return IOP_MODULE_NON_RESIDENT;
    }

    if (external_size != 0)
    {
        external_image = (u8 *)block + sizeof(*block);

        if (read_file(argv[1], external_image, external_size) < 0)
        {
            iop_kernel_printf("TealBios UDNL: invalid image %s\n", argv[1]);
            return IOP_MODULE_NON_RESIDENT;
        }

        if (udnl_open_rom_image(external_image, external_size, &images.images[1]) < 0)
        {
            iop_kernel_printf("TealBios UDNL: invalid image %s\n", argv[1]);
            return IOP_MODULE_NON_RESIDENT;
        }

        images.count = 2;
    }

    if (udnl_build_boot_plan(&images, &plan) < 0)
    {
        iop_kernel_printf("TealBios UDNL: boot plan failed\n");
        return IOP_MODULE_NON_RESIDENT;
    }

    if (external_image != 0)
    {
        protected_start = ALIGN_DOWN((u32)(uptr)external_image, 256);
    }
    else
    {
        protected_start = ALIGN_DOWN((u32)(uptr)block, 256);
    }

    protected_size = ((u32)(uptr)block + storage_size) - protected_start;
    protected_size = ALIGN_UP(protected_size, 256);
    udnl_prepare_reset_block(block, &plan, iop_query_memory_size() >> 20,
                             (u32)(uptr)block, protected_start,
                             protected_size);
    iop_kernel_printf("TealBios UDNL: boot plan ready (%u modules)\n",
                      plan.module_count);
    iop_cpu_execute_kernel_mode((void *)udnl_boot, block, &plan);
    return IOP_MODULE_RESIDENT;
}
