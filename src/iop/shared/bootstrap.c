// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/types.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/hw/dmac.h>
#include <iop/hw/mmio.h>

#include <iop/shared/boot_failure.h>
#include <iop/shared/boot_plan.h>
#include <iop/shared/irx_loader.h>
#include <iop/shared/reset_data.h>

extern void udnl_reset_processor_state();

static void write_module_record(u32 address,
                                const struct udnl_irx_information *module)
{
    struct iop_module_information *record =
        (struct iop_module_information *)(uptr)address;
    const struct iop_module_identity *identity;

    if (module->identity != IRX_NO_IDENTITY)
    {
        identity = (const struct iop_module_identity *)(uptr)module->identity;
    }
    else
    {
        identity = 0;
    }

    record->next = 0;

    if (identity != 0)
    {
        record->name = (char *)identity->name;
        record->version = identity->version;
    }
    else
    {
        record->name = 0;
        record->version = 0;
    }

    record->new_flags = 0;
    record->id = 0;
    record->flags = 0;
    record->entry = module->entry;
    record->global_pointer = module->global_pointer;
    record->text_start = address + sizeof(*record);
    record->text_size = module->text_size;
    record->data_size = module->data_size;
    record->bss_size = module->bss_size;
    record->reserved[0] = 0;
    record->reserved[1] = 0;
}

void udnl_boot(struct udnl_reset_block *block,
               const struct udnl_boot_plan *plan)
{
    struct udnl_irx_information system_memory;
    struct udnl_irx_information loadcore;
    u32 system_record = block->data.start_address;
    u32 system_text = system_record + sizeof(struct iop_module_information);
    u32 loadcore_record;
    u32 loadcore_text;
    void *free_memory;
    void *(*initialize_memory)(u32);
    void (*initialize_loadcore)(struct udnl_reset_data *);
    int result;

    iop_mmio_write32(IOP_DMAC_DPCR, 0);
    iop_mmio_write32(IOP_DMAC_DPCR2, 0);
    iop_mmio_write32(IOP_DMAC_DICR2, 0);
    result = udnl_load_irx(plan->modules[0], plan->module_sizes[0],
                           (void *)(uptr)system_text, system_text, &system_memory);

    if (result < 0)
    {
        goto failed;
    }

    write_module_record(system_record, &system_memory);
    udnl_reset_processor_state();
    initialize_memory = (void *(*)(u32))(uptr)system_memory.entry;
    free_memory = initialize_memory(block->data.memory_megabytes << 20);
    loadcore_record = (u32)(uptr)free_memory;
    loadcore_text = loadcore_record + sizeof(struct iop_module_information);
    result = udnl_load_irx(plan->modules[1], plan->module_sizes[1],
                           (void *)(uptr)loadcore_text, loadcore_text, &loadcore);

    if (result < 0)
    {
        goto failed;
    }

    write_module_record(loadcore_record, &loadcore);
    udnl_reset_processor_state();
    block->data.start_address = system_text;
    initialize_loadcore =
        (void (*)(struct udnl_reset_data *))(uptr)loadcore.entry;
    initialize_loadcore(&block->data);

failed:
    for (;;)
    {
        *(volatile u8 *)IOP_BOOT_FAILURE_MARKER = IOP_BOOT_FAILURE_VALUE;
    }
}
