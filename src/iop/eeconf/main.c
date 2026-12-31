// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// EECONF reads the EE configuration blocks from the CDVD controller at boot and
// publishes them for the EE, then resets board-specific optional hardware. It
// does nothing after an IOP reboot. Its `eeconfig` exports are no-ops.

#include <common/compiler.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sysclib/sysclib.h>
#include <iop/sysmem/sysmem.h>
#include <iop/hw/cdvd.h>
#include <iop/hw/mmio.h>
#include <iop/shared/cdvd_scmd.h>

enum
{
    CONFIG_POINTER = 0xa00003c0,
    CONFIG_BLOCK_SIZE = 15,
    // The buffer holds area 0's four blocks, then area 2's two.
    CONFIG_AREA0_BLOCKS = 4,
    CONFIG_AREA2_BLOCKS = 2,
    CONFIG_AREA2_OFFSET = CONFIG_AREA0_BLOCKS * CONFIG_BLOCK_SIZE,
    CONFIG_OPEN = 0x40,
    CONFIG_READ = 0x41,
    CONFIG_WRITE = 0x42,
    CONFIG_CLOSE = 0x43,
    DRIVE_CONFIG_READY = 0x08,
    IO_POLL_LIMIT = 0x30000,
    IO_RETRY_LIMIT = 0x10000,
};

struct iop_module_identity _irx_id =
{
    .name = "TealBios EECONF",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

static u8 cdvd_read(unsigned offset)
{
    return iop_mmio_read8(IOP_CDVD_BASE + offset);
}

static bool config_command(u8 command, const u8 *input, unsigned size)
{
    for (unsigned attempt = 0; attempt < IO_RETRY_LIMIT; ++attempt)
    {
        u8 status;

        if (cdvd_s_command(command, input, size, &status, 1) && !(status & 9))
        {
            return true;
        }
    }

    return false;
}

static u8 checksum(const u8 *block)
{
    u8 sum = 0;

    for (unsigned index = 0; index < CONFIG_BLOCK_SIZE; ++index)
    {
        sum += block[index];
    }

    return sum;
}

static bool read_config(u8 area, u8 count, u8 *data)
{
    const u8 request[] = {0, area, count};

    if (!config_command(CONFIG_OPEN, request, sizeof(request)))
    {
        return false;
    }

    for (unsigned attempt = 0; count && attempt < IO_RETRY_LIMIT; ++attempt)
    {
        u8 block[CONFIG_BLOCK_SIZE + 1];

        if (!cdvd_s_command(CONFIG_READ, 0, 0, block, sizeof(block)) || checksum(block) != block[CONFIG_BLOCK_SIZE])
        {
            continue;
        }

        memcpy(data, block, CONFIG_BLOCK_SIZE);
        data += CONFIG_BLOCK_SIZE;

        --count;
        attempt = 0;
    }

    const bool closed = config_command(CONFIG_CLOSE, 0, 0);
    return count == 0 && closed;
}

static void clear_drive_config()
{
    u8 previous[CONFIG_BLOCK_SIZE];

    if (!read_config(1, 1, previous))
    {
        return;
    }

    for (unsigned index = 0; index < sizeof(previous); ++index)
    {
        if (previous[index] != 0)
        {
            const u8 request[] = {1, 1, 1};
            const u8 blank[CONFIG_BLOCK_SIZE + 1] = {0};

            if (config_command(CONFIG_OPEN, request, sizeof(request)))
            {
                config_command(CONFIG_WRITE, blank, sizeof(blank));
                config_command(CONFIG_CLOSE, 0, 0);
            }

            return;
        }
    }
}

// Board registers, named by address. BOARD_ID is named by how the code reads it.
#define BOARD_ID ((uptr)0xbf803204u)
#define BOARD_ID_60 0x60
#define BOARD_ID_61 0x61
#define REGISTER_3218 ((uptr)0xbf803218u)
#define REGISTER_146E ((uptr)0xbf80146eu)
#define REGISTER_146E_BITS_4_7 0xf0
#define REGISTER_146E_BITS_4_7_3 0x30
#define REGISTER_B600000A ((uptr)0xb600000au)
#define REGISTER_1470 ((uptr)0xbf801470u)
#define REGISTER_1472 ((uptr)0xbf801472u)

static void reset_optional_hardware()
{
    // The stock module clears a board-specific register on boot mode 4 == 0.
    const u8 board = iop_mmio_read8(BOARD_ID);

    if (board == BOARD_ID_60 || board == BOARD_ID_61)
    {
        iop_mmio_write8(REGISTER_3218, 0);
    }
    else if ((iop_mmio_read8(REGISTER_146E) & REGISTER_146E_BITS_4_7) == REGISTER_146E_BITS_4_7_3)
    {
        iop_mmio_write16(REGISTER_B600000A, 0);
    }
    else
    {
        iop_mmio_write16(REGISTER_1470, 0);
        iop_mmio_write16(REGISTER_1472, 0);
    }
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    const int *boot_mode = iop_query_boot_mode(3);

    if (boot_mode && (boot_mode[1] & 3))
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    iop_mmio_write32(CONFIG_POINTER, 0);
    unsigned polls = IO_POLL_LIMIT;

    while (polls && !(cdvd_read(IOP_CDVD_N_READY_DATA) & DRIVE_CONFIG_READY))
    {
        --polls;
    }

    if (!polls)
    {
        return IOP_MODULE_NON_RESIDENT;
    }

    u8 *config = iop_allocate_system_memory(IOP_ALLOCATE_HIGH, 96, 0);

    if (config)
    {
        if (read_config(0, CONFIG_AREA0_BLOCKS, config)
            && read_config(2, CONFIG_AREA2_BLOCKS, config + CONFIG_AREA2_OFFSET))
        {
            config[15] = (config[15] & ~8u) | ((config[CONFIG_AREA2_OFFSET + 15] >> 3) & 1);
            iop_mmio_write32(CONFIG_POINTER, (uptr)config);
        }
        else
        {
            iop_free_system_memory(config);
        }
    }

    const int *board_mode = iop_query_boot_mode(4);

    if (board_mode && (u16)*board_mode == 0)
    {
        reset_optional_hardware();
    }

    if ((cdvd_read(IOP_CDVD_N_READY_DATA) & 6) == 2)
    {
        clear_drive_config();
    }

    return IOP_MODULE_NON_RESIDENT;
}
