// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/shared/memory.h>
#include <ee/shared/memory_card.h>
#include <ee/hw/addresses.h>
#include <ee/shared/unaligned_read.h>
#include <ipc/unaligned_read.h>

STATIC_ASSERT(EE_MEMORY_CARD_END_PARAMETER_SIZE >= sizeof(struct unaligned_read_data),
              "memory card end parameter too small");

static const volatile s32 *uncached_result(const u8 *buffer)
{
    return ee_uncached(buffer);
}

bool ee_memory_card_initialize(ee_sif_command_context *command,
                               ee_sif_rpc_client *client,
                               u8 *request_buffer, u8 *result_buffer,
                               ee_memory_card_versions *versions,
                               enum ee_memory_card_initialize_stage *stage,
                               u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || versions == nullptr || stage == nullptr)
    {
        return false;
    }

    if (((uptr)request_buffer & 15) != 0 || ((uptr)result_buffer & 15) != 0)
    {
        return false;
    }

    *stage = EE_MEMORY_CARD_INITIALIZE_BIND;

    if (!ee_sif_rpc_bind(command, client, MCSERV_SERVICE_ID, attempts))
    {
        return false;
    }

    memset(request_buffer, 0, EE_MEMORY_CARD_REQUEST_SIZE);
    memset(result_buffer, 0, EE_MEMORY_CARD_RESULT_SIZE);
    *(s32 *)request_buffer = -1;
    *stage = EE_MEMORY_CARD_INITIALIZE_COMMAND_10;

    if (!ee_sif_rpc_call(command, client, MCSERV_COMMAND_INITIALIZE, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE,
                         result_buffer, 4, attempts))
    {
        return false;
    }

    memset(result_buffer, 0, EE_MEMORY_CARD_RESULT_SIZE);
    *stage = EE_MEMORY_CARD_INITIALIZE_COMMAND_7A;
    bool succeeded = ee_sif_rpc_call(
        command, client, MCSERV_COMMAND_INITIALIZE_7A, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE, result_buffer, 4,
        attempts);

    if (!succeeded)
    {
        return false;
    }

    memset(result_buffer, 0, EE_MEMORY_CARD_RESULT_SIZE);
    *stage = EE_MEMORY_CARD_INITIALIZE_VERSION_QUERY;
    succeeded = ee_sif_rpc_call(
        command, client, MCSERV_COMMAND_VERSION, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE, result_buffer, 12,
        attempts);

    if (!succeeded)
    {
        return false;
    }

    const volatile s32 *result = uncached_result(result_buffer);

    if (result[0] == -5)
    {
        memset(request_buffer, 0, EE_MEMORY_CARD_REQUEST_SIZE);
        memset(result_buffer, 0, EE_MEMORY_CARD_RESULT_SIZE);
        ((s32 *)request_buffer)[4] = -217;
        *stage = EE_MEMORY_CARD_INITIALIZE_LEGACY_COMMAND;
        succeeded = ee_sif_rpc_call(
            command, client, MCSERV_COMMAND_LEGACY_INITIALIZE, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE,
            result_buffer, 4, attempts);

        if (!succeeded)
        {
            return false;
        }

        result = uncached_result(result_buffer);

        if (result[0] < 0)
        {
            *stage = EE_MEMORY_CARD_INITIALIZE_SERVER_RESULT;
            return false;
        }

        versions->server = 0;
        versions->manager = 0;
        *stage = EE_MEMORY_CARD_INITIALIZE_OK;
        return true;
    }

    if (result[0] < 0)
    {
        *stage = EE_MEMORY_CARD_INITIALIZE_SERVER_RESULT;
        return false;
    }

    versions->server = (u32)result[1];
    versions->manager = (u32)result[2];
    *stage = EE_MEMORY_CARD_INITIALIZE_OK;
    return true;
}

// Request builders. Each clears the request and result buffers first.

// Port, slot and mode, then the path. Returns false if the path is too long.
static bool build_path_request(u8 *request_buffer, u8 *result_buffer, const char *path,
                               s32 port, s32 slot, s32 mode)
{
    memset(request_buffer, 0, EE_MEMORY_CARD_DIRECTORY_REQUEST_SIZE);
    memset(result_buffer, 0, EE_MEMORY_CARD_RESULT_SIZE);
    u32 *request = (u32 *)request_buffer;
    request[0] = (u32)port;
    request[1] = (u32)slot;
    request[2] = (u32)mode;
    return ee_copy_request_path(&request_buffer[EE_MEMORY_CARD_PATH_OFFSET], path, EE_MEMORY_CARD_PATH_SIZE);
}

static void build_read_request(u8 *request_buffer, u8 *result_buffer, u8 *end_parameter,
                               s32 descriptor, void *destination, u32 size)
{
    memset(request_buffer, 0, EE_MEMORY_CARD_REQUEST_SIZE);
    memset(result_buffer, 0, EE_MEMORY_CARD_RESULT_SIZE);
    memset(end_parameter, 0, EE_MEMORY_CARD_END_PARAMETER_SIZE);
    u32 *request = (u32 *)request_buffer;
    request[0] = (u32)descriptor;
    request[3] = size;
    request[6] = (u32)(uptr)destination;
    request[7] = (u32)(uptr)end_parameter;
}

static void build_close_request(u8 *request_buffer, u8 *result_buffer, s32 descriptor)
{
    memset(request_buffer, 0, EE_MEMORY_CARD_REQUEST_SIZE);
    memset(result_buffer, 0, EE_MEMORY_CARD_RESULT_SIZE);
    *(s32 *)request_buffer = descriptor;
}

static void build_get_info_request(u8 *request_buffer, u8 *result_buffer, u8 *end_parameter,
                                   s32 port, s32 slot)
{
    memset(request_buffer, 0, EE_MEMORY_CARD_REQUEST_SIZE);
    memset(result_buffer, 0, EE_MEMORY_CARD_RESULT_SIZE);
    memset(end_parameter, 0, EE_MEMORY_CARD_END_PARAMETER_SIZE);
    u32 *request = (u32 *)request_buffer;
    request[1] = (u32)port;
    request[2] = (u32)slot;
    request[3] = 1;
    request[4] = 1;
    request[7] = (u32)(uptr)end_parameter;
}

bool ee_memory_card_get_info(ee_sif_command_context *command,
                             ee_sif_rpc_client *client,
                             u8 *request_buffer, u8 *result_buffer,
                             u8 *end_parameter, s32 port, s32 slot,
                             s32 *card_type, s32 *free_clusters,
                             s32 *operation_result, u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || end_parameter == nullptr || card_type == nullptr)
    {
        return false;
    }

    if (free_clusters == nullptr || operation_result == nullptr)
    {
        return false;
    }

    if (((uptr)request_buffer & 15) != 0 || ((uptr)result_buffer & 15) != 0)
    {
        return false;
    }

    if (((uptr)end_parameter & 63) != 0)
    {
        return false;
    }

    build_get_info_request(request_buffer, result_buffer, end_parameter, port, slot);

    bool succeeded = ee_sif_rpc_call(
        command, client, MCSERV_COMMAND_GET_INFO, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE, result_buffer, 4,
        attempts);

    if (!succeeded)
    {
        return false;
    }

    const volatile s32 *response = uncached_result(result_buffer);
    const volatile s32 *card_info = ee_uncached(end_parameter);
    *operation_result = response[0];
    *card_type = card_info[0];
    *free_clusters = card_info[1];
    return true;
}

bool ee_memory_card_get_directory(ee_sif_command_context *command,
                                  ee_sif_rpc_client *client,
                                  u8 *request_buffer, u8 *result_buffer,
                                  const char *path, s32 port, s32 slot,
                                  s32 mode, s32 maximum_entries,
                                  void *entries, s32 *entry_count,
                                  u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || path == nullptr || entries == nullptr)
    {
        return false;
    }

    if (entry_count == nullptr || maximum_entries <= 0 || ((uptr)request_buffer & 15) != 0)
    {
        return false;
    }

    if (((uptr)result_buffer & 15) != 0 || ((uptr)entries & 63) != 0)
    {
        return false;
    }

    if (!build_path_request(request_buffer, result_buffer, path, port, slot, mode))
    {
        return false;
    }

    u32 *request = (u32 *)request_buffer;
    request[3] = (u32)maximum_entries;
    request[4] = (u32)(uptr)entries;

    bool succeeded = ee_sif_rpc_call(
        command, client, MCSERV_COMMAND_GET_DIRECTORY, request_buffer, EE_MEMORY_CARD_DIRECTORY_REQUEST_SIZE,
        result_buffer, 4, attempts);

    if (!succeeded)
    {
        return false;
    }

    const volatile s32 *response = uncached_result(result_buffer);
    *entry_count = response[0];
    return true;
}

bool ee_memory_card_open(ee_sif_command_context *command,
                         ee_sif_rpc_client *client,
                         u8 *request_buffer, u8 *result_buffer,
                         const char *path, s32 port, s32 slot,
                         s32 mode, s32 *descriptor, u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || path == nullptr || descriptor == nullptr)
    {
        return false;
    }

    if (((uptr)request_buffer & 15) != 0 || ((uptr)result_buffer & 15) != 0)
    {
        return false;
    }

    if (!build_path_request(request_buffer, result_buffer, path, port, slot, mode))
    {
        return false;
    }

    bool succeeded = ee_sif_rpc_call(
        command, client, MCSERV_COMMAND_OPEN, request_buffer, EE_MEMORY_CARD_DIRECTORY_REQUEST_SIZE, result_buffer,
        4, attempts);

    if (!succeeded)
    {
        return false;
    }

    *descriptor = uncached_result(result_buffer)[0];
    return true;
}

bool ee_memory_card_read(ee_sif_command_context *command,
                         ee_sif_rpc_client *client,
                         u8 *request_buffer, u8 *result_buffer,
                         u8 *end_parameter, s32 descriptor,
                         void *destination, u32 size, s32 *bytes_read,
                         u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || end_parameter == nullptr || destination == nullptr)
    {
        return false;
    }

    if (bytes_read == nullptr || ((uptr)request_buffer & 15) != 0)
    {
        return false;
    }

    if (((uptr)result_buffer & 15) != 0 || ((uptr)end_parameter & 63) != 0)
    {
        return false;
    }

    build_read_request(request_buffer, result_buffer, end_parameter, descriptor, destination, size);

    bool succeeded = ee_sif_rpc_call(
        command, client, MCSERV_COMMAND_READ, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE, result_buffer, 4,
        attempts);

    if (!succeeded)
    {
        return false;
    }

    if (!ee_finish_unaligned_read(end_parameter))
    {
        return false;
    }

    *bytes_read = uncached_result(result_buffer)[0];
    return true;
}

bool ee_memory_card_close(ee_sif_command_context *command,
                          ee_sif_rpc_client *client,
                          u8 *request_buffer, u8 *result_buffer,
                          s32 descriptor, s32 *operation_result,
                          u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || operation_result == nullptr)
    {
        return false;
    }

    if (((uptr)request_buffer & 15) != 0 || ((uptr)result_buffer & 15) != 0)
    {
        return false;
    }

    build_close_request(request_buffer, result_buffer, descriptor);
    bool succeeded = ee_sif_rpc_call(
        command, client, MCSERV_COMMAND_CLOSE, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE, result_buffer, 4,
        attempts);

    if (!succeeded)
    {
        return false;
    }

    *operation_result = uncached_result(result_buffer)[0];
    return true;
}

bool ee_memory_card_open_async(
    ee_sif_command_context *command, ee_sif_rpc_client *client,
    u8 *request_buffer, u8 *result_buffer, const char *path,
    s32 port, s32 slot, s32 mode,
    ee_memory_card_async_operation *operation, u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || path == nullptr || operation == nullptr || operation->active)
    {
        return false;
    }

    if (((uptr)request_buffer & 15) != 0 || ((uptr)result_buffer & 15) != 0)
    {
        return false;
    }

    if (((uptr)operation & 15) != 0)
    {
        return false;
    }

    if (!build_path_request(request_buffer, result_buffer, path, port, slot, mode))
    {
        return false;
    }

    memset(operation, 0, sizeof(*operation));
    operation->command = EE_MEMORY_CARD_ASYNC_OPEN;
    operation->result_buffer = result_buffer;
    bool succeeded = ee_sif_rpc_call_begin(
        command, client, MCSERV_COMMAND_OPEN, request_buffer, EE_MEMORY_CARD_DIRECTORY_REQUEST_SIZE, result_buffer,
        4, &operation->rpc, attempts);

    if (!succeeded)
    {
        return false;
    }

    operation->active = true;
    return true;
}

bool ee_memory_card_read_async(
    ee_sif_command_context *command, ee_sif_rpc_client *client,
    u8 *request_buffer, u8 *result_buffer, u8 *end_parameter,
    s32 descriptor, void *destination, u32 size,
    ee_memory_card_async_operation *operation, u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || end_parameter == nullptr || destination == nullptr)
    {
        return false;
    }

    if (operation == nullptr || operation->active || ((uptr)request_buffer & 15) != 0)
    {
        return false;
    }

    if (((uptr)result_buffer & 15) != 0 || ((uptr)end_parameter & 63) != 0)
    {
        return false;
    }

    if (((uptr)operation & 15) != 0)
    {
        return false;
    }

    build_read_request(request_buffer, result_buffer, end_parameter, descriptor, destination, size);

    memset(operation, 0, sizeof(*operation));
    operation->command = EE_MEMORY_CARD_ASYNC_READ;
    operation->result_buffer = result_buffer;
    operation->end_parameter = end_parameter;
    operation->destination = destination;
    bool succeeded = ee_sif_rpc_call_begin(
        command, client, MCSERV_COMMAND_READ, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE, result_buffer, 4,
        &operation->rpc, attempts);

    if (!succeeded)
    {
        return false;
    }

    operation->active = true;
    return true;
}

bool ee_memory_card_close_async(
    ee_sif_command_context *command, ee_sif_rpc_client *client,
    u8 *request_buffer, u8 *result_buffer, s32 descriptor,
    ee_memory_card_async_operation *operation, u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || operation == nullptr || operation->active)
    {
        return false;
    }

    if (((uptr)request_buffer & 15) != 0 || ((uptr)result_buffer & 15) != 0)
    {
        return false;
    }

    if (((uptr)operation & 15) != 0)
    {
        return false;
    }

    build_close_request(request_buffer, result_buffer, descriptor);
    memset(operation, 0, sizeof(*operation));
    operation->command = EE_MEMORY_CARD_ASYNC_CLOSE;
    operation->result_buffer = result_buffer;
    bool succeeded = ee_sif_rpc_call_begin(
        command, client, MCSERV_COMMAND_CLOSE, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE, result_buffer, 4,
        &operation->rpc, attempts);

    if (!succeeded)
    {
        return false;
    }

    operation->active = true;
    return true;
}

bool ee_memory_card_get_info_async(
    ee_sif_command_context *command, ee_sif_rpc_client *client,
    u8 *request_buffer, u8 *result_buffer, u8 *end_parameter,
    s32 port, s32 slot, ee_memory_card_async_operation *operation, u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || end_parameter == nullptr || operation == nullptr || operation->active)
    {
        return false;
    }

    if (((uptr)request_buffer & 15) != 0 || ((uptr)result_buffer & 15) != 0)
    {
        return false;
    }

    if (((uptr)end_parameter & 63) != 0 || ((uptr)operation & 15) != 0)
    {
        return false;
    }

    build_get_info_request(request_buffer, result_buffer, end_parameter, port, slot);
    memset(operation, 0, sizeof(*operation));
    operation->command = EE_MEMORY_CARD_ASYNC_GET_INFO;
    operation->result_buffer = result_buffer;
    operation->end_parameter = end_parameter;
    bool succeeded = ee_sif_rpc_call_begin(
        command, client, MCSERV_COMMAND_GET_INFO, request_buffer, EE_MEMORY_CARD_REQUEST_SIZE, result_buffer, 4,
        &operation->rpc, attempts);

    if (!succeeded)
    {
        return false;
    }

    operation->active = true;
    return true;
}

enum ee_memory_card_async_status ee_memory_card_poll(
    ee_sif_command_context *command,
    ee_memory_card_async_operation *operation,
    s32 *result)
{
    if (command == nullptr || operation == nullptr || result == nullptr || !operation->active)
    {
        return EE_MEMORY_CARD_ASYNC_ERROR;
    }

    const enum ee_sif_rpc_status rpc_status =
        ee_sif_rpc_call_poll(command, &operation->rpc);

    if (rpc_status == EE_SIF_RPC_PENDING)
    {
        return EE_MEMORY_CARD_ASYNC_PENDING;
    }

    if (rpc_status == EE_SIF_RPC_ERROR)
    {
        operation->active = false;
        return EE_MEMORY_CARD_ASYNC_ERROR;
    }

    if (operation->command == EE_MEMORY_CARD_ASYNC_READ)
    {
        if (!ee_finish_unaligned_read(operation->end_parameter))
        {
            operation->active = false;
            return EE_MEMORY_CARD_ASYNC_ERROR;
        }
    }

    if (operation->command == EE_MEMORY_CARD_ASYNC_GET_INFO)
    {
        operation->card_type = ((const volatile s32 *)ee_uncached(operation->end_parameter))[0];
    }

    operation->result = uncached_result(operation->result_buffer)[0];
    *result = operation->result;
    operation->active = false;
    operation->command = EE_MEMORY_CARD_ASYNC_NONE;
    return EE_MEMORY_CARD_ASYNC_COMPLETE;
}
