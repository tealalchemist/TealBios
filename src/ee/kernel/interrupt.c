// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/types.h>
#include <ee/hw/addresses.h>
#include <ee/hw/cop0.h>
#include <ee/hw/intc.h>
#include <ee/hw/mmio.h>

enum
{
    INTC_CHANNELS = 15, DMAC_SOURCES = 16, INTERRUPT_HANDLERS = 128
};

struct interrupt_handler
{
    u32 entry;
    u32 gp;
    u32 enabled;
    u32 next;
    u32 argument;
};

extern struct interrupt_handler kernel_interrupt_handlers[INTERRUPT_HANDLERS + 1];
extern u32 kernel_intc_heads[INTC_CHANNELS];
extern u32 kernel_dmac_heads[DMAC_SOURCES];
extern u32 kernel_intc_entries[INTC_CHANNELS + 1];
extern u32 kernel_dmac_entries[DMAC_SOURCES];
extern s32 kernel_call_interrupt(u32 entry, u32 channel, u32 gp, u32 argument, u32 epc);

static u32 sif_interrupt_handlers[16] __attribute__((section(".data")));

s32 kernel_sif_interrupt_add(u32 interrupt, u32 entry)
{
    if (interrupt >= 16 || sif_interrupt_handlers[interrupt] != 0)
    {
        return -1;
    }

    sif_interrupt_handlers[interrupt] = entry;

    const u32 sbus_mask = EE_INTC_SBUS;

    if ((ee_mmio_read32(EE_INTC_MASK) & sbus_mask) == 0)
    {
        ee_mmio_write32(EE_INTC_MASK, sbus_mask);
    }

    ee_cop0_write_status(ee_cop0_read_status() | EE_COP0_STATUS_INTC_ENABLE);
    return (s32)interrupt;
}

s32 kernel_sif_interrupt_remove(u32 interrupt)
{
    if (interrupt >= 16)
    {
        return -1;
    }

    sif_interrupt_handlers[interrupt] = 0;
    return (s32)interrupt;
}

void kernel_sif_interrupt_dispatch(u32 epc, u32 gp)
{
    const uptr flags = EE_SIF_BASE + 0x30;
    u32 pending = ee_mmio_read32(flags);
    u32 previous;

    do
    {
        previous = pending;
        pending = ee_mmio_read32(flags);
    } while (pending != previous);

    for (u32 interrupt = 16; interrupt-- > 0;)
    {
        const u32 bit = 1u << interrupt;
        const u32 entry = sif_interrupt_handlers[interrupt];

        if ((pending & bit) != 0 && entry != 0)
        {
            ee_mmio_write32(flags, bit);
            kernel_call_interrupt(entry, interrupt, gp, 0, epc);
        }
    }
}

static s32 add_handler(u32 *head, u32 entry, s32 next, u32 argument, u32 gp)
{
    if (entry == 0 || next < -1)
    {
        return -1;
    }

    u32 *link = head;

    if (next == -1)
    {
        while (*link != 0)
        {
            link = &kernel_interrupt_handlers[*link].next;
        }
    }
    else if (next > 0)
    {
        while (*link != 0 && *link != (u32)next)
        {
            link = &kernel_interrupt_handlers[*link].next;
        }

        if (*link == 0)
        {
            return -1;
        }
    }

    for (u32 id = 1; id <= INTERRUPT_HANDLERS; ++id)
    {
        struct interrupt_handler *handler = &kernel_interrupt_handlers[id];

        if (handler->entry == 0)
        {
            handler->entry = entry;
            handler->gp = gp;
            handler->argument = argument;
            handler->enabled = 1;
            handler->next = *link;
            *link = id;
            return (s32)id;
        }
    }

    return -1;
}

static s32 remove_handler(u32 *head, u32 id)
{
    if (id == 0 || id > INTERRUPT_HANDLERS)
    {
        return -1;
    }

    u32 *link = head;

    while (*link != 0 && *link != id)
    {
        link = &kernel_interrupt_handlers[*link].next;
    }

    if (*link == 0)
    {
        return -1;
    }

    struct interrupt_handler *handler = &kernel_interrupt_handlers[id];
    *link = handler->next;
    handler->enabled = 0;
    handler->entry = 0;

    // SCPH-39001 returns the number of handlers left on the channel.
    // Silent Hill 2 uses it to decide whether to re-enable VBlank after
    // removing its cutscene handler.
    s32 remaining = 0;
    for (u32 next = *head; next != 0; next = kernel_interrupt_handlers[next].next)
    {
        ++remaining;
    }
    return remaining;
}

s32 kernel_interrupt_set_enabled(u32 id, u32 enabled)
{
    if (id == 0 || id > INTERRUPT_HANDLERS || kernel_interrupt_handlers[id].entry == 0)
    {
        return -1;
    }

    kernel_interrupt_handlers[id].enabled = enabled;
    return (s32)id;
}

u32 kernel_interrupt_handler_count()
{
    u32 count = 0;

    for (u32 id = 1; id <= INTERRUPT_HANDLERS; ++id)
    {
        count += kernel_interrupt_handlers[id].entry != 0;
    }

    return count;
}

static void dispatch_handlers(u32 id, u32 channel, u32 epc)
{
    while (id != 0)
    {
        const struct interrupt_handler *handler = &kernel_interrupt_handlers[id];
        id = handler->next;

        if (handler->enabled && kernel_call_interrupt(handler->entry, channel, handler->gp, handler->argument, epc) < 0)
        {
            break;
        }
    }
}

s32 kernel_intc_add(u32 channel, u32 entry, s32 next, u32 argument, u32 gp)
{
    if (channel >= INTC_CHANNELS)
    {
        return -1;
    }

    return add_handler(&kernel_intc_heads[channel], entry, next, argument, gp);
}

s32 kernel_intc_remove(u32 channel, u32 id)
{
    if (channel >= INTC_CHANNELS)
    {
        return -1;
    }

    return remove_handler(&kernel_intc_heads[channel], id);
}

void kernel_intc_dispatch(u32 channel, u32 epc)
{
    dispatch_handlers(kernel_intc_heads[channel], channel, epc);
}

s32 kernel_dmac_add(u32 channel, u32 entry, s32 next, u32 argument, u32 gp)
{
    if (channel >= DMAC_SOURCES)
    {
        return -1;
    }

    return add_handler(&kernel_dmac_heads[channel], entry, next, argument, gp);
}

s32 kernel_dmac_remove(u32 channel, u32 id)
{
    if (channel >= DMAC_SOURCES)
    {
        return -1;
    }

    return remove_handler(&kernel_dmac_heads[channel], id);
}

void kernel_dmac_dispatch(u32 channel, u32 epc)
{
    dispatch_handlers(kernel_dmac_heads[channel], channel, epc);
}

void kernel_interrupt_reset()
{
    for (u32 id = 1; id <= INTERRUPT_HANDLERS; ++id)
    {
        kernel_interrupt_handlers[id].entry = 0;
    }

    for (u32 channel = 0; channel < INTC_CHANNELS; ++channel)
    {
        kernel_intc_heads[channel] = 0;

        // The SBus dispatcher carries the SIF connection across exec.
        if (channel != 1)
        {
            kernel_intc_entries[channel] = 0;
        }
    }

    for (u32 channel = 0; channel < DMAC_SOURCES; ++channel)
    {
        kernel_dmac_heads[channel] = 0;
        kernel_dmac_entries[channel] = 0;
    }
}
