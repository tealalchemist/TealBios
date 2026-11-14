// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/kernel/sif_dma.h>
#include <ee/hw/addresses.h>
#include <ee/hw/cop0.h>
#include <ee/hw/dmac.h>
#include <ee/hw/mmio.h>

enum
{
    SIF1_STATUS = 1u << 6,
    SIF1_MASK = SIF1_STATUS << 16,
    SIF1_START = EE_DMAC_CHCR_START | EE_DMAC_CHCR_CHAIN_MODE | 0x80,
    TAG_IRQ = 1u << 31
};

struct sif_batch
{
    u32 id;
    u32 start;
    u32 end;
    u32 remaining_tags;
    u32 first_live_tag;
};

extern u8 kernel_sif1_packet[];
static struct sif_batch batches[SIF1_MAX_TAGS] __attribute__((section(".data")));
static u32 head __attribute__((section(".data")));
static u32 tail __attribute__((section(".data")));
static u32 count __attribute__((section(".data")));
static u32 used_tags __attribute__((section(".data")));
static u32 next_slot __attribute__((section(".data")));
static u16 generation __attribute__((section(".data")));
static bool active __attribute__((section(".data")));
static bool forced_interrupt __attribute__((section(".data")));

static u32 next_batch(u32 index)
{
    if (index + 1 == SIF1_MAX_TAGS)
    {
        return 0;
    }

    return index + 1;
}

static void start_at(u32 address)
{
    ee_sync();
    ee_mmio_write32(EE_DMAC_TADR(EE_DMAC_SIF1), address);
    ee_mmio_write32(EE_DMAC_QWC(EE_DMAC_SIF1), 0);
    ee_mmio_write32(EE_DMAC_CHCR(EE_DMAC_SIF1), SIF1_START);
}

static void update_completion_mask()
{
    const u32 mask = ee_mmio_read32(EE_DMAC_STAT) & SIF1_MASK;
    u32 active_count;

    if (active)
    {
        active_count = 1u;
    }
    else
    {
        active_count = 0u;
    }

    const bool pending = count > active_count;

    if (!pending && forced_interrupt)
    {
        ee_mmio_write32(EE_DMAC_STAT, mask | SIF1_STATUS);
        forced_interrupt = false;
    }
    else if (pending && mask == 0)
    {
        forced_interrupt = true;
        ee_mmio_write32(EE_DMAC_STAT, SIF1_MASK);
        ee_cop0_write_status(ee_cop0_read_status() | EE_COP0_STATUS_DMAC_ENABLE);
    }
}

static void reclaim_tags(struct sif_batch *batch, u32 hardware_tag)
{
    // TADR can advance when a tag is fetched. Keep the most recent tag
    // charged to the queue until hardware advances past its successor.
    while (batch->remaining_tags > 1)
    {
        const u32 address = batch->first_live_tag;
        const u32 control = ee_mmio_read32(ee_kseg1(address));
        const u32 type = (control >> 28) & 7;
        u32 qwc;

        if (type == 1)
        {
            qwc = control & 0xffff;
        }
        else
        {
            qwc = 0;
        }

        const u32 next = address + 16 + qwc * 16;

        if (next >= hardware_tag)
        {
            break;
        }

        batch->first_live_tag = next;
        --batch->remaining_tags;
        --used_tags;
    }
}

static void service_queue(bool resume)
{
    const u32 control = ee_mmio_read32(EE_DMAC_CHCR(EE_DMAC_SIF1));

    if ((control & EE_DMAC_CHCR_START) != 0)
    {
        if (active)
        {
            const u32 address = ee_physical(ee_mmio_read32(EE_DMAC_TADR(EE_DMAC_SIF1)));

            if (address <= batches[head].end)
            {
                reclaim_tags(&batches[head], address);
            }
        }

        return;
    }

    if (active)
    {
        const u32 tag = (control >> 28) & 7;
        const u32 next_tag = ee_physical(ee_mmio_read32(EE_DMAC_TADR(EE_DMAC_SIF1)));

        if ((control & TAG_IRQ) != 0 && tag != 0 && tag != 7 && next_tag >= batches[head].start)
        {
            if (next_tag < batches[head].end)
            {
                if (resume)
                {
                    start_at(next_tag);
                }

                return;
            }
        }

        used_tags -= batches[head].remaining_tags;
        head = next_batch(head);
        --count;
        active = false;
    }

    if (count != 0)
    {
        active = true;
        start_at(batches[head].start);
    }

    update_completion_mask();
}

uptr kernel_sif_begin(u32 descriptors, u32 *available)
{
    service_queue(true);
    *available = SIF1_MAX_TAGS - used_tags;

    if (descriptors == 0 || descriptors > *available)
    {
        return 0;
    }

    const u32 base = ee_physical((uptr)kernel_sif1_packet);
    const u32 limit = base + SIF1_BUFFER_BYTES;
    const u32 size = descriptors * SIF1_MAX_DESCRIPTOR_BYTES;
    u32 start = base;

    if (count != 0)
    {
        u32 previous;

        if (tail == 0)
        {
            previous = SIF1_MAX_TAGS - 1;
        }
        else
        {
            previous = tail - 1;
        }

        start = batches[previous].end;
        const u32 oldest = batches[head].start;

        if (start <= oldest)
        {
            if (size > oldest - start)
            {
                return 0;
            }
        }
        else if (size > limit - start)
        {
            if (size > oldest - base)
            {
                return 0;
            }

            start = base;
        }
    }

    return (uptr)(s32)ee_kseg1(start);
}

u32 kernel_sif_commit(uptr start, uptr end, u32 tags)
{
    const u32 id = (u32)generation << 16 | next_slot << 8 | tags;
    next_slot += tags;

    if (next_slot >= SIF1_MAX_TAGS)
    {
        next_slot -= SIF1_MAX_TAGS;
        ++generation;
    }

    batches[tail].id = id;
    batches[tail].start = ee_physical(start);
    batches[tail].end = ee_physical(end);
    batches[tail].remaining_tags = tags;
    batches[tail].first_live_tag = batches[tail].start;
    tail = next_batch(tail);
    ++count;
    used_tags += tags;
    service_queue(false);
    update_completion_mask();
    return id;
}

s32 kernel_sif_dma_status(u32 id)
{
    service_queue(false);
    u32 index = head;

    for (u32 i = 0; i < count; ++i)
    {
        if (id == batches[index].id)
        {
            if (i != 0 || !active)
            {
                return 1;
            }

            if ((ee_mmio_read32(EE_DMAC_CHCR(EE_DMAC_SIF1)) & EE_DMAC_CHCR_START) != 0)
            {
                return 0;
            }

            return -1;
        }

        index = next_batch(index);
    }

    return -1;
}

bool kernel_sif_dma_interrupt()
{
    const bool dispatch = !forced_interrupt;
    service_queue(false);
    return dispatch;
}
