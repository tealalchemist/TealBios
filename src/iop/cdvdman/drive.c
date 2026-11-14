// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <iop/cdvdman/cdvdman.h>
#include <common/log.h>
#include <iop/sysclib/sysclib.h>
#include <iop/threadman/thbase.h>
#include <iop/hw/cdvd.h>
#include <iop/hw/dmac.h>
#include <iop/hw/mmio.h>

#include <iop/cdvdman/drive.h>
#include <iop/shared/cdvd_scmd.h>

enum
{
    // Each poll waits one of the timeout's milliseconds.
    CDVD_POLL_INTERVAL_US = 1000,
    CDVD_READY = 2,
    CDVD_NOT_READY = 6,
    CDVD_READ_TIMEOUT_MS = 5000,
    CDVD_READ_BURST_WORDS = 32,
    CDVD_ERROR_READ_TIMEOUT = 0x30,
};

static u8 last_read_error;

static u8 read_register(u32 offset)
{
    return iop_mmio_read8(IOP_CDVD_BASE + offset);
}

static void write_register(u32 offset, u8 value)
{
    iop_mmio_write8(IOP_CDVD_BASE + offset, value);
}

int iop_cdvd_get_disk_type()
{
    return read_register(IOP_CDVD_DISC_TYPE);
}

int iop_cdvd_status()
{
    return read_register(IOP_CDVD_DRIVE_STATUS);
}

int iop_cdvd_disk_ready(int mode)
{
    for (u32 elapsed = 0; ; ++elapsed)
    {
        if ((read_register(IOP_CDVD_N_READY_DATA) & IOP_CDVD_N_READY_MASK) == IOP_CDVD_N_READY)
        {
            return CDVD_READY;
        }

        if (mode != 0 || elapsed == CDVD_READ_TIMEOUT_MS)
        {
            break;
        }

        iop_delay_thread(CDVD_POLL_INTERVAL_US);
    }

    return CDVD_NOT_READY;
}

int iop_cdvd_read_clock(struct iop_cdvd_clock *clock)
{
    struct iop_cdvd_clock response;

    if (!clock || !cdvd_s_command(IOP_CDVD_SCMD_READ_CLOCK, 0, 0, (u8 *)&response, sizeof(response)))
    {
        return 0;
    }

    memcpy(clock, &response, sizeof(response));

    return 1;
}

int iop_cdvd_get_error()
{
    return last_read_error;
}

int iop_cdvd_break()
{
    last_read_error = 0;
    write_register(IOP_CDVD_BREAK, 1);
    return 1;
}

int iop_cdvd_tray_request(int request, u32 *changed)
{
    u8 result;

    if (request == 2)
    {
        static u8 previous_open;
        u8 open = read_register(IOP_CDVD_TRAY_STATUS) & 1;

        if (!changed)
        {
            return 0;
        }

        *changed = open != previous_open;
        previous_open = open;
        (void)cdvd_s_command(5, 0, 0, &result, 1);
        return 1;
    }

    if (request != 0 && request != 1)
    {
        return 0;
    }

    u8 parameter = (u8)request;
    return cdvd_s_command(6, &parameter, 1, &result, 1) && result == 0;
}

static void send_n_word(u32 value)
{
    for (u32 byte = 0; byte < sizeof(value); ++byte)
    {
        write_register(IOP_CDVD_N_READY_DATA, (u8)(value >> (8 * byte)));
    }
}

// The exact match at the function exit with SCPH-39001 CDVDMAN
// is the compiler's MIPS register restore and return sequence.
int cdvd_read_sectors(u32 sector, u32 count, void *destination)
{
    const u8 completion = IOP_CDVD_IRQ_DATA_READY
                        | IOP_CDVD_IRQ_COMMAND_COMPLETE;
    u32 bursts = count * CDVD_SECTOR_SIZE / (CDVD_READ_BURST_WORDS * 4);

    if (!destination || ((uptr)destination & 3) != 0 || count == 0 || count > CDVD_READ_MAX_SECTORS)
    {
        return 0;
    }

    if (iop_cdvd_disk_ready(0) != CDVD_READY)
    {
        log_error("Read LBA=%u count=%u: drive not ready (%02x)",
                  sector, count, read_register(IOP_CDVD_N_READY_DATA));
        last_read_error = CDVD_ERROR_READ_TIMEOUT;
        return 0;
    }

    last_read_error = 0;

    write_register(IOP_CDVD_INTERRUPT_STATUS, completion);
    write_register(IOP_CDVD_N_MODE, 0x80);
    iop_mmio_write32(IOP_DMAC_CDVD_CHCR, 0);
    iop_mmio_write32(IOP_DMAC_CDVD_MADR, (u32)(uptr)destination & 0x00ffffff);
    iop_mmio_write32(IOP_DMAC_CDVD_BCR, (bursts << 16) | CDVD_READ_BURST_WORDS);
    iop_mmio_write32_sync(IOP_DMAC_CDVD_CHCR, IOP_DMAC_CHCR_START | IOP_DMAC_CHCR_BIT30 | IOP_DMAC_CHCR_MODE_SLICE);

    send_n_word(sector);
    send_n_word(count);
    write_register(IOP_CDVD_N_READY_DATA, 0x10);
    write_register(IOP_CDVD_N_READY_DATA, 0x83);
    write_register(IOP_CDVD_N_READY_DATA, 0);
    write_register(IOP_CDVD_N_COMMAND, IOP_CDVD_NCMD_READ);
    (void)read_register(IOP_CDVD_N_COMMAND);

    for (u32 elapsed = 0; elapsed < CDVD_READ_TIMEOUT_MS; ++elapsed)
    {
        u8 status = read_register(IOP_CDVD_INTERRUPT_STATUS);

        if (status & IOP_CDVD_IRQ_COMMAND_COMPLETE)
        {
            u8 error = read_register(IOP_CDVD_N_ERROR);

            if (error != 0 || !(iop_mmio_read32(IOP_DMAC_CDVD_CHCR) & IOP_DMAC_CHCR_START))
            {
                write_register(IOP_CDVD_INTERRUPT_STATUS, status & completion);
                last_read_error = error;

                if (error == 0)
                {
                    return 1;
                }

                log_error("Read LBA=%u count=%u: drive error %02x irq=%02x",
                          sector, count, error, status);
                iop_mmio_write32(IOP_DMAC_CDVD_CHCR, 0);
                return 0;
            }
        }

        iop_delay_thread(CDVD_POLL_INTERVAL_US);
    }

    log_error("Read LBA=%u count=%u timed out: irq=%02x ready=%02x dma=%08x",
              sector, count, read_register(IOP_CDVD_INTERRUPT_STATUS),
              read_register(IOP_CDVD_N_READY_DATA),
              iop_mmio_read32(IOP_DMAC_CDVD_CHCR));
    iop_mmio_write32(IOP_DMAC_CDVD_CHCR, 0);
    write_register(IOP_CDVD_BREAK, 1);
    last_read_error = CDVD_ERROR_READ_TIMEOUT;
    return 0;
}
