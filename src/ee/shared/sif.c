// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/kernel/syscall.h>
#include <ee/shared/sif.h>
#include <ee/shared/syscall.h>
#include <ipc/reboot.h>
#include <ipc/sif.h>

s32 ee_sif_dma_status(s32 transfer_id)
{
    return ee_syscall1(EE_SYSCALL_SIF_DMA_STATUS, (uptr)transfer_id);
}

s32 ee_sif_set_dma(ee_sif_dma_transfer *transfers, s32 count)
{
    return ee_syscall2(EE_SYSCALL_SIF_SET_DMA, (uptr)transfers, (uptr)count);
}

void ee_sif_enable_receive_chain()
{
    (void)ee_syscall0(EE_SYSCALL_SIF_SET_RECEIVE_CHAIN);
}

s32 ee_sif_set_register(u32 register_id, s32 value)
{
    // The stock kernel distinguishes software registers with a signed
    // branch over the full EE GPR, even though register IDs are 32-bit.
    return ee_syscall2(EE_SYSCALL_SIF_SET_REGISTER,
                    (uptr)(s64)(s32)register_id, (uptr)value);
}

s32 ee_sif_get_register(u32 register_id)
{
    return ee_syscall1(EE_SYSCALL_SIF_GET_REGISTER, (uptr)(s64)(s32)register_id);
}

void ee_sif_writeback_data_cache()
{
    (void)ee_syscall1(EE_SYSCALL_FLUSH_CACHE, 0);
}

static bool wait_for_sub_flag(u32 flag, u32 attempts)
{
    while (attempts-- != 0)
    {
        if ((u32)ee_sif_get_register(EE_SIF_REGISTER_SUB_FLAG) & flag)
        {
            return true;
        }
    }

    return false;
}

bool ee_sif_wait_for_boot_complete(u32 attempts)
{
    if (!wait_for_sub_flag(SIF_STATUS_BOOT_COMPLETE, attempts))
    {
        return false;
    }

    ee_sif_set_register(EE_SIF_REGISTER_SUB_FLAG, SIF_STATUS_BOOT_COMPLETE);
    return true;
}

// Writes back the data cache, then queues the transfers, retrying while the
// DMA queue is full. Each try uses one of *attempts. Returns the transfer ID,
// or 0 if it could not be queued.
static s32 queue_transfers(ee_sif_dma_transfer *transfers, s32 count, u32 *attempts)
{
    ee_sif_writeback_data_cache();
    s32 transfer_id = 0;

    while (*attempts != 0 && transfer_id == 0)
    {
        transfer_id = ee_sif_set_dma(transfers, count);
        --*attempts;
    }

    return transfer_id;
}

// Queues the transfers and waits for them to finish. attempts limits only
// the queueing. Once queued, the wait has no limit, because the sources
// belong to DMA until the transfer completes.
static bool send_transfers(ee_sif_dma_transfer *transfers, s32 count, u32 attempts)
{
    const s32 transfer_id = queue_transfers(transfers, count, &attempts);

    if (transfer_id == 0)
    {
        return false;
    }

    while (ee_sif_dma_status(transfer_id) >= 0)
    {
    }

    return true;
}

// EELOAD owns the SIF transport until the new IOP boot finishes.
bool ee_sif_reboot_iop(const char *command, u32 mode, u32 attempts)
{
    static struct sif_reboot_packet packet ALIGN(64);

    if (!command)
    {
        return false;
    }

    u32 length = 0;

    while (length < sizeof(packet.arguments) && command[length])
    {
        ++length;
    }

    if (length == sizeof(packet.arguments))
    {
        return false;
    }

    u32 destination = (u32)ee_sif_get_register(
        EE_SIF_SYSTEM_REGISTER_SUB_ADDRESS);

    if (!destination)
    {
        destination = (u32)ee_sif_get_register(EE_SIF_REGISTER_SUB_ADDRESS);
    }

    if (!destination)
    {
        return false;
    }

    packet.size = sizeof(packet);
    packet.destination = 0;
    packet.command = SIF_COMMAND_REBOOT;
    packet.option = 0;
    packet.argument_length = (s32)length;
    packet.mode = mode;

    for (u32 index = 0; index < sizeof(packet.arguments); ++index)
    {
        if (index < length)
        {
            packet.arguments[index] = command[index];
        }
        else
        {
            packet.arguments[index] = 0;
        }
    }

    ee_sif_dma_transfer transfer ALIGN(16) =
    {
        .source = (u32)(uptr)&packet,
        .destination = destination,
        .size = sizeof(packet),
        .attributes = 0x44,
    };

    // The packet is static, so the reboot doesn't wait for the transfer.
    u32 queue_attempts = attempts;

    if (queue_transfers(&transfer, 1, &queue_attempts) == 0)
    {
        return false;
    }

    ee_sif_set_register(EE_SIF_REGISTER_SUB_FLAG, SIF_STATUS_INITIALIZED);
    ee_sif_set_register(EE_SIF_REGISTER_SUB_FLAG, SIF_STATUS_COMMAND_INITIALIZED);
    ee_sif_set_register(EE_SIF_SYSTEM_REGISTER_RPC_INITIALIZED, 0);
    ee_sif_set_register(EE_SIF_SYSTEM_REGISTER_SUB_ADDRESS, 0);
    return wait_for_sub_flag(SIF_STATUS_INITIALIZED, attempts)
        && ee_sif_wait_for_boot_complete(attempts);
}

bool ee_sif_wait_for_sub_address(u32 *address, u32 attempts)
{
    while (attempts != 0)
    {
        const s32 value = ee_sif_get_register(EE_SIF_REGISTER_SUB_ADDRESS);

        if (value != 0)
        {
            *address = (u32)value;
            return true;
        }

        --attempts;
    }

    return false;
}

bool ee_sif_send_packet(void *packet, u32 destination,
                        u32 size, u32 attempts)
{
    if (packet == nullptr || size == 0 || size > SIF_COMMAND_PACKET_LIMIT || ((uptr)packet & 15) != 0)
    {
        return false;
    }

    ee_sif_dma_transfer transfer ALIGN(16) =
    {
        .source = (u32)(uptr)packet,
        .destination = destination,
        .size = (s32)size,
        .attributes = 0x44,
    };

    return send_transfers(&transfer, 1, attempts);
}

bool ee_sif_send_packet_with_data(void *packet, u32 destination,
                                  u32 packet_size, void *data,
                                  u32 data_destination, u32 data_size,
                                  u32 attempts)
{
    if (packet == nullptr || data == nullptr || packet_size == 0 || packet_size > SIF_COMMAND_PACKET_LIMIT)
    {
        return false;
    }

    if (data_size == 0 || ((uptr)packet & 15) != 0)
    {
        return false;
    }

    ee_sif_dma_transfer transfers[2] ALIGN(16) =
    {
        {
            .source = (u32)(uptr)data,
            .destination = data_destination,
            .size = (s32)data_size,
            .attributes = 0,
        },
        {
            .source = (u32)(uptr)packet,
            .destination = destination,
            .size = (s32)packet_size,
            .attributes = 0x44,
        },
    };

    return send_transfers(transfers, 2, attempts);
}
