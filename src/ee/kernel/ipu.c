// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/compiler.h>
#include <ee/kernel/ee.h>

#include <ee/hw/dmac.h>
#include <ee/hw/intc.h>
#include <ee/hw/mmio.h>

enum
{
    IPU_CMD = 0x10002000,
    IPU_CTRL = 0x10002010,
    IPU_INPUT_FIFO = 0x10007010,
    IPU_CTRL_RESET = 1u << 30,
    IPU_CTRL_BUSY = 1u << 31,
    IPU_IDLE_POLL_LIMIT = 65536,
    IPU_CMD_BCLR = 0,
    IPU_CMD_SETIQ_INTRA = 0x50000000,
    IPU_CMD_SETIQ_NON_INTRA = 0x58000000,
    IPU_CMD_SETVQ = 0x60000000,
    IPU_CMD_SETTH = 0x90000000,
};

static bool wait_idle()
{
    for (u32 attempt = 0; attempt < IPU_IDLE_POLL_LIMIT; ++attempt)
    {
        if ((ee_mmio_read32(IPU_CTRL) & IPU_CTRL_BUSY) == 0)
        {
            return true;
        }
    }

    return false;
}

static bool send_command(u32 value)
{
    ee_mmio_write32(IPU_CMD, value);
    return wait_idle();
}

bool kernel_reset_ipu()
{
    // ITU-T H.262, section 7.4.2: default matrices in zigzag order.
    alignas(16) static const u8 quantization[8][16] =
    {
        {8, 16, 16, 19, 16, 19, 22, 22, 22, 22, 22, 22, 26, 24, 26, 27},
        {27, 27, 26, 26, 26, 26, 27, 27, 27, 29, 29, 29, 34, 34, 34, 29},
        {29, 29, 27, 27, 29, 29, 32, 32, 34, 34, 37, 38, 37, 35, 35, 34},
        {35, 38, 38, 40, 40, 40, 48, 48, 46, 46, 56, 56, 58, 69, 69, 83},
        {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},
        {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},
        {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16},
        {16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16}
    };

    ee_mmio_write32(EE_DMAC_CHCR(EE_DMAC_TO_IPU), EE_DMAC_CHCR_DIRECTION_TO_DEVICE);
    ee_mmio_write32(IPU_CTRL, IPU_CTRL_RESET);

    if (!wait_idle() || !send_command(IPU_CMD_BCLR))
    {
        return false;
    }

    kernel_write_fifo(IPU_INPUT_FIFO, quantization, sizeof(quantization) / 16);

    if (!send_command(IPU_CMD_SETIQ_INTRA) || !send_command(IPU_CMD_SETIQ_NON_INTRA))
    {
        return false;
    }

    alignas(16) u16 palette[16];

    for (u32 index = 0; index < ARRAY_SIZE(palette); ++index)
    {
        const u16 gray = (index << 1) | (index >> 3);
        palette[index] = gray | (gray << 5) | (gray << 10);
    }

    kernel_write_fifo(IPU_INPUT_FIFO, palette, sizeof(palette) / 16);

    if (!send_command(IPU_CMD_SETVQ) || !send_command(IPU_CMD_SETTH))
    {
        return false;
    }

    ee_mmio_write32(IPU_CTRL, IPU_CTRL_RESET);

    if (!wait_idle() || !send_command(IPU_CMD_BCLR))
    {
        return false;
    }

    kernel_reset_interrupts(EE_INTC_IPU);
    return true;
}
