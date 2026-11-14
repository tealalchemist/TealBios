// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

#include <ee/shared/sif_command.h>
#include <ee/shared/sif_rpc.h>
#include <ipc/fileio.h>
#include <ipc/unaligned_read.h>

EXTERN_C_BEGIN

enum
{
    EE_FILEIO_OPEN_READ = 1,
    EE_FILEIO_OPEN_BUFFER_SIZE = 272,
    // Open request: mode, then the path.
    EE_FILEIO_OPEN_PATH_OFFSET = 4,
    EE_FILEIO_PATH_SIZE = 256,
    EE_FILEIO_READ_BUFFER_SIZE = 16,
    EE_FILEIO_READ_DATA_SIZE = sizeof(struct unaligned_read_data),
};

bool ee_fileio_open(ee_sif_command_context *command,
                    ee_sif_rpc_client *client,
                    u8 *request_buffer, u8 *result_buffer,
                    const char *path, s32 mode, s32 *descriptor,
                    u32 attempts);
bool ee_fileio_close(ee_sif_command_context *command,
                     ee_sif_rpc_client *client,
                     u8 *request_buffer, u8 *result_buffer,
                     s32 descriptor, s32 *result, u32 attempts);
bool ee_fileio_read(ee_sif_command_context *command,
                    ee_sif_rpc_client *client,
                    u8 *request_buffer, u8 *result_buffer,
                    u8 *read_data, s32 descriptor,
                    void *destination, u32 size, s32 *bytes_read,
                    u32 attempts);

EXTERN_C_END
