// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/compiler.h>
#include <ee/kernel/ee.h>

#include <ee/hw/addresses.h>
#include <ee/hw/dmac.h>
#include <ee/hw/gif.h>
#include <ee/hw/intc.h>
#include <ee/hw/mmio.h>

void kernel_reset_interrupts(u32 keep)
{
    const uptr stat = ee_kseg1(EE_INTC_STAT);
    const uptr mask = ee_kseg1(EE_INTC_MASK);
    const u32 clear = EE_INTC_LINES & ~keep;
    ee_mmio_write32(stat, ee_mmio_read32(stat) & clear);
    ee_mmio_write32(mask, ee_mmio_read32(mask) & clear);
}

void kernel_write_fifo(uptr fifo, const void *data, u32 count)
{
    const u8 *bytes = data;

    for (u32 i = 0; i < count; ++i)
    {
        __asm__ volatile(".set push\n\t"
                         ".set noreorder\n\t"
                         ".set nomacro\n\t"
                         "lq $8, 0(%0)\n\t"
                         "sq $8, 0(%1)\n\t"
                         ".set pop"
                         :: "r"(bytes + i * 16), "r"(fifo) : "$8", "memory");
    }
}

static void reset_dma()
{
    // Keep the SIF channels and their interrupt enables live.
    const uptr channels[] =
    {
        EE_DMAC_VIF0, EE_DMAC_VIF1, EE_DMAC_GIF, EE_DMAC_FROM_IPU,
        EE_DMAC_TO_IPU, EE_DMAC_FROM_SPR, EE_DMAC_TO_SPR
    };

    const u32 reset_channels = 1u << EE_DMAC_CHANNEL_VIF0 | 1u << EE_DMAC_CHANNEL_VIF1 | 1u << EE_DMAC_CHANNEL_GIF
                             | 1u << EE_DMAC_CHANNEL_FROM_IPU | 1u << EE_DMAC_CHANNEL_TO_IPU
                             | 1u << EE_DMAC_CHANNEL_FROM_SPR | 1u << EE_DMAC_CHANNEL_TO_SPR;

    for (u32 i = 0; i < ARRAY_SIZE(channels); ++i)
    {
        const uptr channel = ee_kseg1(channels[i]);
        ee_mmio_write32(EE_DMAC_SADR(channel), 0);
        ee_mmio_write32(EE_DMAC_CHCR(channel), 0);
        ee_mmio_write32(EE_DMAC_TADR(channel), 0);
        ee_mmio_write32(EE_DMAC_MADR(channel), 0);
        ee_mmio_write32(EE_DMAC_ASR1(channel), 0);
        ee_mmio_write32(EE_DMAC_ASR0(channel), 0);
    }

    // Clear the channels' status and the error bits, then mask the channels
    // and the stall and MFIFO interrupts.
    ee_mmio_write32(EE_DMAC_STAT, reset_channels | EE_DMAC_STAT_STALL | EE_DMAC_STAT_MFIFO_EMPTY
                                      | EE_DMAC_STAT_BUS_ERROR);
    const u32 enabled = ee_mmio_read32(EE_DMAC_STAT) & (~0u << EE_DMAC_STAT_MASK_SHIFT);
    ee_mmio_write32(EE_DMAC_STAT,
                    enabled & ((reset_channels | EE_DMAC_STAT_STALL | EE_DMAC_STAT_MFIFO_EMPTY)
                               << EE_DMAC_STAT_MASK_SHIFT));
    ee_mmio_write32(EE_DMAC_CTRL, EE_DMAC_CTRL_ENABLE);
    const u32 priorities = ee_mmio_read32(EE_DMAC_PCR);
    ee_mmio_write32(EE_DMAC_PCR, priorities & ~reset_channels);
    ee_mmio_write32(EE_DMAC_SQWC, 0);
    ee_mmio_write32(EE_DMAC_RBSR, 0);
    ee_mmio_write32(EE_DMAC_RBOR, 0);
}

static void reset_gif()
{
    ee_mmio_write32(GIF_CTRL, 1);
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "sync\n\t"
                     "sq $zero, 0(%0)\n\t"
                     ".set pop"
                     :: "r"(EE_GIF_FIFO) : "memory");
}

s32 kernel_reset_ee(u32 mask)
{
    if ((mask & EE_RESET_DMAC) != 0)
    {
        reset_dma();
    }

    if ((mask & EE_RESET_VU1) != 0)
    {
        kernel_reset_vu1();
    }

    if ((mask & EE_RESET_VIF1) != 0)
    {
        kernel_reset_vif1();
    }

    if ((mask & EE_RESET_GIF) != 0)
    {
        reset_gif();
    }

    if ((mask & EE_RESET_VU0) != 0)
    {
        kernel_reset_vu0();
    }

    if ((mask & EE_RESET_VIF1) != 0)
    {
        kernel_reset_vif0();
    }

    const bool complete = (mask & EE_RESET_IPU) == 0 || kernel_reset_ipu();
    kernel_reset_interrupts(EE_INTC_VBLANK_START | EE_INTC_VBLANK_END);

    if (complete)
    {
        return 0;
    }

    return -1;
}
