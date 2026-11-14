// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/hw/cdvd.h>
#include <iop/hw/mmio.h>
#include <iop/shared/cdvd_scmd.h>

enum
{
    // Spin count, without delays, for each wait on the drive.
    POLL_LIMIT = 1000000,
};

static u8 read_register(u32 offset)
{
    return iop_mmio_read8(IOP_CDVD_BASE + offset);
}

static void write_register(u32 offset, u8 value)
{
    iop_mmio_write8(IOP_CDVD_BASE + offset, value);
}

static bool wait_until_idle()
{
    for (u32 attempt = 0; attempt < POLL_LIMIT; ++attempt)
    {
        if ((read_register(IOP_CDVD_S_STATUS_DATA) & IOP_CDVD_S_BUSY) == 0)
        {
            return true;
        }
    }

    return false;
}

bool cdvd_s_command(u8 command, const u8 *input, u32 input_size, u8 *output, u32 output_size)
{
    if (!wait_until_idle())
    {
        return false;
    }

    // Discard any response left over from an earlier command.
    for (u32 attempt = 0; (read_register(IOP_CDVD_S_STATUS_DATA) & IOP_CDVD_S_RESPONSE_EMPTY) == 0; ++attempt)
    {
        if (attempt == POLL_LIMIT)
        {
            return false;
        }

        (void)read_register(IOP_CDVD_S_RESPONSE);
    }

    for (u32 index = 0; index < input_size; ++index)
    {
        write_register(IOP_CDVD_S_STATUS_DATA, input[index]);
    }

    write_register(IOP_CDVD_S_COMMAND, command);
    (void)read_register(IOP_CDVD_S_COMMAND);

    if (!wait_until_idle())
    {
        return false;
    }

    for (u32 index = 0; index < output_size; ++index)
    {
        if (read_register(IOP_CDVD_S_STATUS_DATA) & IOP_CDVD_S_RESPONSE_EMPTY)
        {
            return false;
        }

        output[index] = read_register(IOP_CDVD_S_RESPONSE);
    }

    return true;
}
