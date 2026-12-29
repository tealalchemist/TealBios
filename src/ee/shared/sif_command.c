// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/compiler.h>
#include <ee/runtime/memory.h>

#include <ee/hw/addresses.h>
#include <ee/kernel/syscall.h>
#include <ee/shared/sif.h>
#include <ee/shared/sif_command.h>
#include <ee/shared/syscall.h>
#include <ipc/sif.h>

enum
{
    EE_DMAC_SIF0 = 5,
};

static ee_sif_command_context *active_context;

static void enable_receive_chain_interrupt()
{
    (void)ee_syscall0(-EE_SYSCALL_SIF_SET_RECEIVE_CHAIN);
}

static s32 handle_sif0(MAYBE_UNUSED s32 channel)
{
    if (active_context != nullptr)
    {
        volatile u8 *receive = ee_uncached(active_context->receive_buffer);
        const u32 packet_size = receive[0];

        if (packet_size >= sizeof(ee_sif_command_header) && packet_size <= sizeof(active_context->packet_buffer))
        {
            for (u32 index = 0; index < packet_size; ++index)
            {
                active_context->packet_buffer[index] = receive[index];
            }

            receive[0] = 0;
            active_context->packet_ready = true;
        }

        enable_receive_chain_interrupt();
    }

    return 0;
}

bool ee_sif_command_initialize(ee_sif_command_context *context,
                               u32 attempts)
{
    if (!ee_sif_command_prepare_receive(context))
    {
        return false;
    }

    while (attempts != 0)
    {
        const u32 flags = (u32)ee_sif_get_register(EE_SIF_REGISTER_SUB_FLAG);

        if ((flags & SIF_STATUS_COMMAND_INITIALIZED) != 0)
        {
            break;
        }

        --attempts;
    }

    if (attempts == 0)
    {
        return false;
    }

    if (!ee_sif_command_arm_receive(context) || !ee_sif_command_publish_state(context))
    {
        return false;
    }

    if (!ee_sif_command_bind_sub_address(context))
    {
        return false;
    }

    if (!ee_sif_command_send_initialize(context, attempts))
    {
        return false;
    }

    return true;
}

bool ee_sif_command_prepare_receive(ee_sif_command_context *context)
{
    if (context == nullptr || active_context != nullptr)
    {
        return false;
    }

    memset(context, 0, sizeof(*context));
    context->handler_id = -1;
    active_context = context;
    context->handler_id = ee_syscall3(EE_SYSCALL_ADD_DMAC_HANDLER,
                                   EE_DMAC_SIF0, (uptr)handle_sif0, 0);

    if (context->handler_id < 0)
    {
        active_context = nullptr;
        return false;
    }

    if (ee_syscall2(EE_SYSCALL_ENABLE_DMAC, EE_DMAC_SIF0, 0) < 0)
    {
        active_context = nullptr;
        return false;
    }

    return true;
}

void ee_sif_command_shutdown(ee_sif_command_context *context)
{
    if (!context || active_context != context)
    {
        return;
    }

    ee_syscall2(EE_SYSCALL_DISABLE_DMAC, EE_DMAC_SIF0, 0);
    ee_syscall2(EE_SYSCALL_REMOVE_DMAC_HANDLER, EE_DMAC_SIF0,
             (uptr)context->handler_id);
    context->initialized = false;
    active_context = nullptr;
}

bool ee_sif_command_arm_receive(ee_sif_command_context *context)
{
    if (context == nullptr || active_context != context)
    {
        return false;
    }

    context->packet_ready = false;
    ee_sif_enable_receive_chain();
    return true;
}

bool ee_sif_command_publish_state(ee_sif_command_context *context)
{
    if (context == nullptr || active_context != context)
    {
        return false;
    }

    context->state.receive_buffer = (u32)(uptr)context->receive_buffer;
    context->state.packet_buffer = (u32)(uptr)ee_uncached(context->packet_buffer);
    context->state.software_registers =
        (u32)(uptr)context->software_registers;
    ee_sif_writeback_data_cache();
    return ee_sif_set_register(EE_SIF_SYSTEM_REGISTER_MAIN_ADDRESS,
                               (s32)(uptr)&context->state) >= 0;
}

bool ee_sif_command_bind_sub_address(ee_sif_command_context *context)
{
    if (context == nullptr || active_context != context)
    {
        return false;
    }

    s32 sub_address = ee_sif_get_register(
        EE_SIF_SYSTEM_REGISTER_SUB_ADDRESS);

    if (sub_address == 0)
    {
        sub_address = ee_sif_get_register(EE_SIF_REGISTER_SUB_ADDRESS);
    }

    if (sub_address == 0)
    {
        return false;
    }

    context->sub_address = (u32)sub_address;
    context->state.sub_address = context->sub_address;
    ee_sif_writeback_data_cache();
    return ee_sif_set_register(EE_SIF_SYSTEM_REGISTER_SUB_ADDRESS,
                               sub_address) >= 0;
}

bool ee_sif_command_send_initialize(ee_sif_command_context *context,
                                    u32 attempts)
{
    if (context == nullptr || active_context != context || context->sub_address == 0)
    {
        return false;
    }

    struct
    {
        ee_sif_command_header header;
        u32 receive_address;
        u8 padding[12];
    } packet ALIGN(16);

    memset(&packet, 0, sizeof(packet));
    packet.header.packet_size_and_data_size = 20;
    packet.header.command_id = SIF_COMMAND_INITIALIZE;
    packet.receive_address = (u32)(uptr)context->receive_buffer;

    if (!ee_sif_send_packet(&packet, context->sub_address, 20, attempts))
    {
        return false;
    }

    context->initialized = true;
    return true;
}

bool ee_sif_command_receive(ee_sif_command_context *context,
                            void *packet, u32 capacity, u32 *size)
{
    if (context == nullptr || packet == nullptr || size == nullptr || !context->initialized || !context->packet_ready)
    {
        return false;
    }

    const u32 packet_size = context->packet_buffer[0];

    if (packet_size < sizeof(ee_sif_command_header))
    {
        context->packet_ready = false;
        return false;
    }

    if (packet_size > sizeof(context->packet_buffer) || packet_size > capacity)
    {
        context->packet_ready = false;
        return false;
    }

    memcpy(packet, context->packet_buffer, packet_size);
    context->packet_buffer[0] = 0;
    context->packet_ready = false;
    *size = packet_size;
    return true;
}

bool ee_sif_command_send(ee_sif_command_context *context,
                         void *packet, u32 size, u32 attempts)
{
    if (context == nullptr || !context->initialized)
    {
        return false;
    }

    return ee_sif_send_packet(packet, context->sub_address, size, attempts);
}
