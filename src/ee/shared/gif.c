// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/hw/gif.h>
#include <ee/hw/mmio.h>
#include <ee/shared/gif.h>

enum
{
    GIF_FIFO_CAPACITY = 16
};

static inline void gif_fifo_write(const qword *value)
{
    uptr fifo = EE_GIF_FIFO;
    __asm__ volatile(".set push\n\t"
                     ".set noreorder\n\t"
                     ".set nomacro\n\t"
                     "lq $8, 0(%0)\n\t"
                     "sq $8, 0(%1)\n\t"
                     ".set pop"
                     :: "r"(value), "r"(fifo) : "$8", "memory");
}

void gif_path3_reset()
{
    ee_mmio_write32(GIF_CTRL, GIF_CTRL_RESET);
    ee_mmio_write32(GIF_CTRL, 0);
}

void gif_path3_wait_idle()
{
    const u32 busy = GIF_STAT_ACTIVE_PATH_MASK | GIF_STAT_FIFO_COUNT_MASK;

    while ((ee_mmio_read32(GIF_STAT) & busy) != 0)
    {
    }
}

void gif_path3_submit(const qword *packet, usize count)
{
    const u32 fifo_full = GIF_FIFO_CAPACITY << GIF_STAT_FIFO_COUNT_SHIFT;

    for (usize index = 0; index < count; ++index)
    {
        while ((ee_mmio_read32(GIF_STAT) & GIF_STAT_FIFO_COUNT_MASK) == fifo_full)
        {
        }

        gif_fifo_write(&packet[index]);
    }
}
