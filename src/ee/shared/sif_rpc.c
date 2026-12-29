// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/runtime/memory.h>
#include <ee/shared/sif.h>
#include <ee/shared/sif_command.h>
#include <ee/shared/sif_rpc.h>

static u32 next_rpc_id = 1;

bool ee_sif_rpc_bind(ee_sif_command_context *command,
                     ee_sif_rpc_client *client,
                     u32 server_id, u32 attempts)
{
    if (command == nullptr || client == nullptr || !command->initialized)
    {
        return false;
    }

    memset(client, 0, sizeof(*client));
    client->server_id = server_id;

    ee_sif_rpc_bind_packet request ALIGN(16);
    memset(&request, 0, sizeof(request));
    request.header.command.packet_size_and_data_size = sizeof(request);
    request.header.command.command_id = SIF_COMMAND_RPC_BIND;
    request.header.record_id = 1;
    request.header.packet_address = (u32)(uptr)&request;
    request.header.rpc_id = 1;
    request.client_address = (u32)(uptr)client;
    request.server_id = (s32)server_id;

    if (!ee_sif_command_send(command, &request, sizeof(request), attempts))
    {
        return false;
    }

    while (attempts != 0)
    {
        ee_sif_rpc_end_packet response ALIGN(16);
        u32 response_size = 0;

        if (ee_sif_command_receive(command, &response, sizeof(response), &response_size))
        {
            const bool end_packet = response.header.command.command_id == SIF_COMMAND_RPC_END;

            if (response_size >= EE_SIF_RPC_END_BIND_SIZE && end_packet)
            {
                if (response.client_address == (u32)(uptr)client)
                {
                    if (response.command_id == SIF_COMMAND_RPC_BIND)
                    {
                        client->server_address = response.server_address;
                        client->server_buffer = response.server_buffer;
                        client->server_callback_buffer =
                            response.server_callback_buffer;
                        client->bound = response.server_address != 0;

                        if (client->bound)
                        {
                            return true;
                        }

                        if (!ee_sif_command_send(command, &request, sizeof(request), attempts))
                        {
                            return false;
                        }
                    }
                }
            }
        }

        --attempts;
    }

    return false;
}

bool ee_sif_rpc_call(ee_sif_command_context *command,
                     ee_sif_rpc_client *client, s32 function,
                     void *send_buffer, u32 send_size,
                     void *receive_buffer, u32 receive_size,
                     u32 attempts)
{
    ee_sif_rpc_operation operation ALIGN(16) = {0};
    bool succeeded = ee_sif_rpc_call_begin(
        command, client, function, send_buffer, send_size, receive_buffer, receive_size, &operation,
        attempts);

    if (!succeeded)
    {
        return false;
    }

    while (attempts != 0)
    {
        const enum ee_sif_rpc_status status =
            ee_sif_rpc_call_poll(command, &operation);

        if (status == EE_SIF_RPC_COMPLETE)
        {
            return true;
        }

        if (status == EE_SIF_RPC_ERROR)
        {
            return false;
        }

        --attempts;
    }

    operation.active = false;
    return false;
}

bool ee_sif_rpc_call_begin(ee_sif_command_context *command,
                           ee_sif_rpc_client *client, s32 function,
                           void *send_buffer, u32 send_size,
                           void *receive_buffer, u32 receive_size,
                           ee_sif_rpc_operation *operation,
                           u32 attempts)
{
    if (command == nullptr || client == nullptr || !client->bound || operation == nullptr)
    {
        return false;
    }

    if (operation->active || ((uptr)operation & 15) != 0)
    {
        return false;
    }

    if (send_size != 0 && send_buffer == nullptr)
    {
        return false;
    }

    memset(operation, 0, sizeof(*operation));
    ee_sif_rpc_call_packet *request = &operation->request;
    request->header.command.packet_size_and_data_size = sizeof(*request);
    request->header.command.command_id = SIF_COMMAND_RPC_CALL;
    request->header.record_id = 2;
    request->header.packet_address = (u32)(uptr)request;
    request->header.rpc_id = (s32)next_rpc_id;

    if (++next_rpc_id == 0)
    {
        next_rpc_id = 1;
    }

    request->client_address = (u32)(uptr)client;
    request->function = function;
    request->send_size = (s32)send_size;
    request->receive_address = (u32)(uptr)receive_buffer;
    request->receive_size = (s32)receive_size;
    request->receive_mode = 1;
    request->server_address = client->server_address;
    operation->client = client;

    bool sent;

    if (send_size == 0)
    {
        sent = ee_sif_command_send(command, request, sizeof(*request), attempts);
    }
    else
    {
        sent = ee_sif_send_packet_with_data(
            request, command->sub_address, sizeof(*request),
            send_buffer, client->server_buffer, send_size, attempts);
    }

    if (!sent)
    {
        return false;
    }

    operation->active = true;
    return true;
}

enum ee_sif_rpc_status ee_sif_rpc_call_poll(
    ee_sif_command_context *command,
    ee_sif_rpc_operation *operation)
{
    if (command == nullptr || operation == nullptr || !operation->active || operation->client == nullptr)
    {
        return EE_SIF_RPC_ERROR;
    }

    ee_sif_rpc_end_packet response ALIGN(16);
    u32 response_size = 0;

    if (!ee_sif_command_receive(command, &response, sizeof(response), &response_size))
    {
        return EE_SIF_RPC_PENDING;
    }

    if (response_size < EE_SIF_RPC_END_MINIMUM_SIZE || response.header.command.command_id != SIF_COMMAND_RPC_END)
    {
        return EE_SIF_RPC_PENDING;
    }

    if (response.client_address != (u32)(uptr)operation->client)
    {
        return EE_SIF_RPC_PENDING;
    }

    if (response.command_id != SIF_COMMAND_RPC_CALL)
    {
        return EE_SIF_RPC_PENDING;
    }

    // Older servers leave rpc_id zero in END packets.
    if (response.header.rpc_id != 0 && response.header.rpc_id != operation->request.header.rpc_id)
    {
        return EE_SIF_RPC_PENDING;
    }

    operation->active = false;
    return EE_SIF_RPC_COMPLETE;
}
