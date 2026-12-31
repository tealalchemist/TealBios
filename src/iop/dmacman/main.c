// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// DMACMAN exports per-channel access to the IOP DMA controller: memory
// addresses, block and channel control, priorities and enables.

#include <common/compiler.h>
#include <common/log.h>
#include <iop/dmacman/dmacman.h>
#include <iop/intrman/intrman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/hw/dmac.h>
#include <iop/hw/mmio.h>

// Each bank assigns one 16-byte MMIO window to a DMA channel.
#define DMA_FIRST_BANK ((uptr)0xbf801080u)
#define DMA_SECOND_BANK ((uptr)0xbf801500u)
#define DMA_ADDRESS_MASK 0x00ffffffu

// Per-channel registers past the second bank, named by use.
#define DMA_SIF0_AUXILIARY ((uptr)0xbf801560u)
#define DMA_SIF1_AUXILIARY ((uptr)0xbf801564u)
#define DMA_SPU_AUXILIARY ((uptr)0xbf801568u)

// DPCR slot 7 holds the CPU's priority and DPCR2 slot 6 the USB's.
#define DPCR_CPU_SLOT 7
#define DPCR2_USB_SLOT 6

// Reset values: every channel slot at the lowest priority and disabled.
#define DPCR_RESET 0x07777777u
#define DPCR3_RESET 0x00000777u

struct iop_module_identity _irx_id =
{
    .name = "TealBios DMACMAN",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};
extern void *iop_dmacman_exports();

static uptr channel_base(u32 channel)
{
    if (channel < IOP_DMA_SPU2)
    {
        return DMA_FIRST_BANK + channel * 16;
    }

    return DMA_SECOND_BANK + (channel - IOP_DMA_SPU2) * 16;
}

#define CHANNEL_ACCESSORS(field, offset) \
    void iop_dma_set_##field(u32 channel, u32 value) \
    { \
        if (channel < IOP_DMAC_CHANNEL_COUNT) \
        { \
            iop_mmio_write32(channel_base(channel) + offset, value); \
        } \
    } \
    u32 iop_dma_get_##field(u32 channel) \
    { \
        if (channel >= IOP_DMAC_CHANNEL_COUNT) \
        { \
            return 0; \
        } \
        \
        return iop_mmio_read32(channel_base(channel) + offset); \
    }

CHANNEL_ACCESSORS(memory_address, 0)
CHANNEL_ACCESSORS(block_control, 4)
CHANNEL_ACCESSORS(channel_control, 8)

static bool channel_has_tag(u32 channel)
{
    return channel == IOP_DMA_SPU || channel == IOP_DMA_SIF0;
}

void iop_dma_set_tag_address(u32 channel, u32 value)
{
    if (channel_has_tag(channel))
    {
        iop_mmio_write32(channel_base(channel) + 12, value);
    }
}

u32 iop_dma_get_tag_address(u32 channel)
{
    if (channel_has_tag(channel))
    {
        return iop_mmio_read32(channel_base(channel) + 12);
    }

    return 0;
}

static uptr channel_auxiliary(u32 channel)
{
    switch (channel)
    {
    case IOP_DMA_SPU:
        return DMA_SPU_AUXILIARY;
    case IOP_DMA_SIF0:
        return DMA_SIF0_AUXILIARY;
    case IOP_DMA_SIF1:
        return DMA_SIF1_AUXILIARY;
    default:
        return 0;
    }
}

void iop_dma_set_channel_auxiliary(u32 channel, u32 value)
{
    uptr address = channel_auxiliary(channel);

    if (address)
    {
        iop_mmio_write32(address, value);
    }
}

u32 iop_dma_get_channel_auxiliary(u32 channel)
{
    uptr address = channel_auxiliary(channel);

    if (address)
    {
        return iop_mmio_read32(address);
    }

    return 0;
}

#define CONTROL_ACCESSORS(field, address) \
    void iop_dma_set_##field(u32 value) \
    { \
        iop_mmio_write32(address, value); \
    } \
    u32 iop_dma_get_##field() \
    { \
        return iop_mmio_read32(address); \
    }

CONTROL_ACCESSORS(priority_control, IOP_DMAC_DPCR)
CONTROL_ACCESSORS(priority_control2, IOP_DMAC_DPCR2)
CONTROL_ACCESSORS(priority_control3, IOP_DMAC_DPCR3)
CONTROL_ACCESSORS(interrupt_control, IOP_DMAC_DICR)
CONTROL_ACCESSORS(interrupt_control2, IOP_DMAC_DICR2)
CONTROL_ACCESSORS(register_157c, IOP_DMAC_INTERRUPT_ENABLE)
CONTROL_ACCESSORS(register_1578, IOP_DMAC_ENABLE)

static void program_transfer(u32 channel, u32 block, u32 control)
{
    uptr base = channel_base(channel);
    iop_mmio_write32(base + 4, block);
    iop_mmio_write32(base + 8, control);
}

int iop_dma_set_slice(u32 channel, void *address, u32 size, u32 count, int direction)
{
    if (channel >= IOP_DMAC_CHANNEL_COUNT || channel == IOP_DMA_OTC)
    {
        return 0;
    }

    u32 block = (count << 16) | (size & 0xffff);
    u32 control = IOP_DMAC_CHCR_MODE_SLICE | ((u32)direction & IOP_DMAC_CHCR_FROM_RAM);

    if (direction == 0)
    {
        control |= IOP_DMAC_CHCR_BIT30;
    }

    iop_dma_set_memory_address(channel, (u32)(uptr)address & DMA_ADDRESS_MASK);
    program_transfer(channel, block, control);
    return 1;
}

int iop_dma_set_chained_spu_sif0(u32 channel, u32 size, u32 tag)
{
    if (!channel_has_tag(channel))
    {
        return 0;
    }

    program_transfer(channel, size & 0xffff, IOP_DMAC_CHCR_MODE_CHAIN | IOP_DMAC_CHCR_FROM_RAM);
    iop_dma_set_tag_address(channel, tag & DMA_ADDRESS_MASK);
    return 1;
}

int iop_dma_set_sif0(u32 channel, u32 size, u32 tag)
{
    if (channel != IOP_DMA_SIF0)
    {
        return 0;
    }

    program_transfer(channel, size & 0xffff,
                     IOP_DMAC_CHCR_MODE_CHAIN | IOP_DMAC_CHCR_BIT8 | IOP_DMAC_CHCR_FROM_RAM);
    iop_dma_set_tag_address(channel, tag & DMA_ADDRESS_MASK);
    return 1;
}

int iop_dma_set_sif1(u32 channel, u32 size)
{
    if (channel != IOP_DMA_SIF1)
    {
        return 0;
    }

    program_transfer(channel, size & 0xffff,
                     IOP_DMAC_CHCR_BIT30 | IOP_DMAC_CHCR_BIT8 | IOP_DMAC_CHCR_MODE_SLICE);
    return 1;
}

void iop_dma_start(u32 channel)
{
    if (channel < IOP_DMAC_CHANNEL_COUNT)
    {
        uptr address = channel_base(channel) + 8;
        iop_mmio_write32(address, iop_mmio_read32(address) | IOP_DMAC_CHCR_START);
    }
}

static void update_priority_field(u32 channel, u32 clear, u32 set)
{
    uptr address;
    unsigned slot;

    if (channel < IOP_DMA_SPU2 || channel == IOP_DMA_CPU)
    {
        address = IOP_DMAC_DPCR;

        if (channel == IOP_DMA_CPU)
        {
            slot = DPCR_CPU_SLOT;
        }
        else
        {
            slot = channel;
        }
    }
    else if (channel < IOP_DMA_FDMA0 || channel == IOP_DMA_USB)
    {
        address = IOP_DMAC_DPCR2;

        if (channel == IOP_DMA_USB)
        {
            slot = DPCR2_USB_SLOT;
        }
        else
        {
            slot = channel - IOP_DMA_SPU2;
        }
    }
    else if (channel <= IOP_DMA_FDMA2)
    {
        address = IOP_DMAC_DPCR3;
        slot = channel - IOP_DMA_FDMA0;
    }
    else
    {
        return;
    }

    unsigned shift = slot * IOP_DMAC_DPCR_SLOT_BITS;
    int saved;
    iop_cpu_suspend_interrupts(&saved);
    u32 value = iop_mmio_read32(address);
    iop_mmio_write32(address, (value & ~(clear << shift)) | (set << shift));
    iop_cpu_resume_interrupts(saved);
}

void iop_dma_set_priority(u32 channel, u32 priority)
{
    update_priority_field(channel, IOP_DMAC_DPCR_PRIORITY, priority & IOP_DMAC_DPCR_PRIORITY);
}

void iop_dma_enable_channel(u32 channel)
{
    if (channel != IOP_DMA_CPU)
    {
        update_priority_field(channel, IOP_DMAC_DPCR_ENABLE, IOP_DMAC_DPCR_ENABLE);
    }
}

void iop_dma_disable_channel(u32 channel)
{
    if (channel != IOP_DMA_CPU)
    {
        update_priority_field(channel, IOP_DMAC_DPCR_ENABLE, 0);
    }
}

int dmacman_deinit()
{
    int saved;
    iop_cpu_suspend_interrupts(&saved);
    iop_mmio_write32(IOP_DMAC_ENABLE, 0);

    for (unsigned channel = 0; channel < IOP_DMAC_CHANNEL_COUNT; ++channel)
    {
        uptr control = channel_base(channel) + 8;
        iop_mmio_write32(control, iop_mmio_read32(control) & ~IOP_DMAC_CHCR_START);
    }

    iop_cpu_resume_interrupts(saved);
    return 1;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    if (iop_register_library_entries(iop_dmacman_exports()) != 0)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    int saved;
    iop_cpu_suspend_interrupts(&saved);
    iop_mmio_write32(IOP_DMAC_DPCR, DPCR_RESET);
    iop_mmio_write32(IOP_DMAC_DPCR2, DPCR_RESET);
    iop_mmio_write32(IOP_DMAC_DPCR3, DPCR3_RESET);

    for (unsigned channel = 0; channel < IOP_DMAC_CHANNEL_COUNT; ++channel)
    {
        iop_mmio_write32(channel_base(channel), 0);
        program_transfer(channel, 0, 0);
    }

    iop_dma_set_tag_address(IOP_DMA_SPU, 0);
    iop_dma_set_tag_address(IOP_DMA_SIF0, 0);
    iop_dma_set_channel_auxiliary(IOP_DMA_SPU, 0);
    iop_dma_set_channel_auxiliary(IOP_DMA_SIF0, 0);
    iop_dma_set_channel_auxiliary(IOP_DMA_SIF1, 0);
    iop_mmio_write32(IOP_DMAC_ENABLE, 1);
    iop_cpu_resume_interrupts(saved);
    log_info("DMA controller initialized");
    return IOP_MODULE_RESIDENT;
}
