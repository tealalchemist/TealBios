// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/runtime/memory.h>
#include <ee/shared/fileio.h>
#include <ee/hw/addresses.h>
#include <ee/shared/unaligned_read.h>

static s32 read_result(const u8 *buffer)
{
    const volatile s32 *result = ee_uncached(buffer);
    return result[0];
}

bool ee_fileio_open(ee_sif_command_context *command,
                    ee_sif_rpc_client *client,
                    u8 *request_buffer, u8 *result_buffer,
                    const char *path, s32 mode, s32 *descriptor,
                    u32 attempts)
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

    memset(request_buffer, 0, EE_FILEIO_OPEN_BUFFER_SIZE);
    memset(result_buffer, 0, 16);
    *(s32 *)request_buffer = mode;

    if (!ee_copy_request_path(&request_buffer[EE_FILEIO_OPEN_PATH_OFFSET], path, EE_FILEIO_PATH_SIZE))
    {
        return false;
    }

    if (!ee_sif_rpc_call(command, client, FILEIO_COMMAND_OPEN, request_buffer, EE_FILEIO_OPEN_BUFFER_SIZE,
                         result_buffer, 4, attempts))
    {
        return false;
    }

    *descriptor = read_result(result_buffer);
    return true;
}

bool ee_fileio_close(ee_sif_command_context *command,
                     ee_sif_rpc_client *client,
                     u8 *request_buffer, u8 *result_buffer,
                     s32 descriptor, s32 *result, u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || result == nullptr || ((uptr)request_buffer & 15) != 0)
    {
        return false;
    }

    if (((uptr)result_buffer & 15) != 0)
    {
        return false;
    }

    memset(request_buffer, 0, 16);
    memset(result_buffer, 0, 16);
    *(s32 *)request_buffer = descriptor;

    if (!ee_sif_rpc_call(command, client, FILEIO_COMMAND_CLOSE, request_buffer, 4, result_buffer, 4, attempts))
    {
        return false;
    }

    *result = read_result(result_buffer);
    return true;
}

bool ee_fileio_read(ee_sif_command_context *command,
                    ee_sif_rpc_client *client,
                    u8 *request_buffer, u8 *result_buffer,
                    u8 *read_data, s32 descriptor,
                    void *destination, u32 size, s32 *bytes_read,
                    u32 attempts)
{
    if (command == nullptr || client == nullptr || request_buffer == nullptr)
    {
        return false;
    }

    if (result_buffer == nullptr || read_data == nullptr || destination == nullptr)
    {
        return false;
    }

    if (bytes_read == nullptr || ((uptr)request_buffer & 15) != 0)
    {
        return false;
    }

    if (((uptr)result_buffer & 15) != 0 || ((uptr)read_data & 15) != 0)
    {
        return false;
    }

    memset(request_buffer, 0, EE_FILEIO_READ_BUFFER_SIZE);
    memset(result_buffer, 0, 16);
    memset(read_data, 0, EE_FILEIO_READ_DATA_SIZE);
    u32 *request = (u32 *)request_buffer;
    request[0] = (u32)descriptor;
    request[1] = (u32)(uptr)destination;
    request[2] = size;
    request[3] = (u32)(uptr)read_data;

    if (!ee_sif_rpc_call(command, client, FILEIO_COMMAND_READ, request_buffer, EE_FILEIO_READ_BUFFER_SIZE,
                         result_buffer, 4, attempts))
    {
        return false;
    }

    if (!ee_finish_unaligned_read(read_data))
    {
        return false;
    }

    *bytes_read = read_result(result_buffer);
    return true;
}
