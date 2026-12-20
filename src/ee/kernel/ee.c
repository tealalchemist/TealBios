// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/compiler.h>
#include <ee/kernel/ee.h>

#include <ee/hw/addresses.h>
#include <ee/hw/dmac.h>
#include <ee/hw/gif.h>
#include <ee/hw/gs.h>
#include <ee/hw/intc.h>
#include <ee/hw/mmio.h>
#include <ee/kernel/crt.h>

void kernel_set_gs_crt(s16 interlace, u16 mode, s16 frame);

void kernel_restart_gs()
{
    static const u8 registers[] =
    {
        GS_REG_PRMODECONT,
        GS_REG_PRMODE,
        GS_REG_RGBAQ,
        GS_REG_ST,
        GS_REG_UV,
        GS_REG_FOG,
        GS_REG_XYOFFSET_1,
        GS_REG_XYOFFSET_2,
        GS_REG_SCANMSK,
        GS_REG_TEX0_1,
        GS_REG_TEX0_2,
        GS_REG_TEX1_1,
        GS_REG_TEX1_2,
        GS_REG_TEX2_1,
        GS_REG_TEX2_2,
        GS_REG_TEXCLUT,
        GS_REG_MIPTBP1_1,
        GS_REG_MIPTBP1_2,
        GS_REG_MIPTBP2_1,
        GS_REG_MIPTBP2_2,
        GS_REG_TEXA,
        GS_REG_CLAMP_1,
        GS_REG_CLAMP_2,
        GS_REG_FOGCOL,
        GS_REG_SCISSOR_1,
        GS_REG_SCISSOR_2,
        GS_REG_TEST_1,
        GS_REG_TEST_2,
        GS_REG_ALPHA_1,
        GS_REG_ALPHA_2,
        GS_REG_PABE,
        GS_REG_DIMX,
        GS_REG_DTHE,
        GS_REG_COLCLAMP,
        GS_REG_FBA_1,
        GS_REG_FBA_2,
        GS_REG_FRAME_1,
        GS_REG_FRAME_2,
        GS_REG_ZBUF_1,
        GS_REG_ZBUF_2,
        GS_REG_BITBLTBUF,
        GS_REG_TRXPOS,
        GS_REG_TRXREG,
        GS_REG_TRXDIR,
    };

    ee_mmio_write32(GIF_CTRL, GIF_CTRL_RESET);
    ee_mmio_write64(GS_CSR, GS_CSR_RESET);
    ee_sync();

    qword packet = gif_tag(ARRAY_SIZE(registers), true, false, 0,
                           GIF_FORMAT_PACKED, 1, GIF_REG_A_D);
    kernel_write_fifo(EE_GIF_FIFO, &packet, 1);

    for (u32 i = 0; i < ARRAY_SIZE(registers); ++i)
    {
        while ((ee_mmio_read32(GIF_STAT) & GIF_STAT_FIFO_COUNT_MASK) >=
               (16u << GIF_STAT_FIFO_COUNT_SHIFT))
        {
        }

        packet = gif_ad(0, registers[i]);
        kernel_write_fifo(EE_GIF_FIFO, &packet, 1);
    }

    while ((ee_mmio_read32(GIF_STAT) & GIF_STAT_FIFO_COUNT_MASK) != 0)
    {
    }

    // Our OSDSYS uses progressive mode
    kernel_set_gs_crt(1, GS_CRT_MODE_REGION_DEFAULT, 1);
}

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
