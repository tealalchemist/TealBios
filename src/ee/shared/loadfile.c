// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/shared/loadfile.h>
#include <ee/shared/memory.h>
#include <ee/hw/addresses.h>

bool ee_loadfile_load_module(ee_sif_command_context *command,
                             ee_sif_rpc_client *client,
                             u8 *buffer, const char *path,
                             s32 *module_id, s32 *module_result,
                             u32 attempts)
{
    if (command == nullptr || client == nullptr || buffer == nullptr || path == nullptr)
    {
        return false;
    }

    if (module_id == nullptr || module_result == nullptr || ((uptr)buffer & 63) != 0)
    {
        return false;
    }

    memset(buffer, 0, EE_LOADFILE_BUFFER_SIZE);

    if (!ee_copy_request_path(&buffer[EE_LOADFILE_PATH_OFFSET], path, EE_LOADFILE_PATH_SIZE))
    {
        return false;
    }

    if (!ee_sif_rpc_call(command, client, LOADFILE_COMMAND_MODULE, buffer, EE_LOADFILE_BUFFER_SIZE, buffer, 8,
                         attempts))
    {
        return false;
    }

    volatile s32 *result = ee_uncached(buffer);
    *module_id = result[0];
    *module_result = result[1];
    return true;
}

bool ee_loadfile_load_elf(ee_sif_command_context *command,
                          ee_sif_rpc_client *client,
                          u8 *buffer, const char *path,
                          ee_loadfile_elf_result *result,
                          u32 attempts)
{
    if (command == nullptr || client == nullptr || buffer == nullptr || path == nullptr)
    {
        return false;
    }

    if (result == nullptr || ((uptr)buffer & 63) != 0)
    {
        return false;
    }

    memset(buffer, 0, EE_LOADFILE_BUFFER_SIZE);

    if (!ee_copy_request_path(&buffer[EE_LOADFILE_PATH_OFFSET], path, EE_LOADFILE_PATH_SIZE))
    {
        return false;
    }
    buffer[EE_LOADFILE_ARGUMENTS_OFFSET] = 'a';
    buffer[EE_LOADFILE_ARGUMENTS_OFFSET + 1] = 'l';
    buffer[EE_LOADFILE_ARGUMENTS_OFFSET + 2] = 'l';
    buffer[EE_LOADFILE_ARGUMENTS_OFFSET + 3] = 0;

    if (!ee_sif_rpc_call(command, client, LOADFILE_COMMAND_ELF, buffer, EE_LOADFILE_BUFFER_SIZE, buffer, 16, attempts))
    {
        return false;
    }

    const volatile u32 *response = ee_uncached(buffer);
    result->entry = response[0];
    result->global_pointer = response[1];
    return result->entry != 0;
}
