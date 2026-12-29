// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/shared/loadfile.h>
#include <ee/runtime/memory.h>
#include <ee/hw/addresses.h>
#define LOG_COMPONENT "LOADFILE"
#include <common/log.h>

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

    ee_sif_rpc_operation operation ALIGN(16) = {0};
    if (!ee_sif_rpc_call_begin(command, client, LOADFILE_COMMAND_ELF,
                               buffer, EE_LOADFILE_BUFFER_SIZE, buffer, 16,
                               &operation, attempts))
    {
        log_error("ELF RPC submission failed: %s", path);
        return false;
    }

    // SNK vs. Capcom (SLES-53065) loads in 1.74 seconds in PCSX2, while
    // the optimized EELOAD exhausted its polling budget after about 1 second.
    // LOADFILE owns the destination and reply buffers until its RPC ends;
    // a local timeout cannot cancel the outstanding IOP transfers.
    // SCPH-39001 EELOAD also waits synchronously for this RPC using WaitSema.
    enum ee_sif_rpc_status status;
    do
    {
        status = ee_sif_rpc_call_poll(command, &operation);
    } while (status == EE_SIF_RPC_PENDING);

    if (status != EE_SIF_RPC_COMPLETE)
    {
        log_error("ELF RPC failed: %s", path);
        return false;
    }

    const volatile u32 *response = ee_uncached(buffer);
    result->entry = response[0];
    result->global_pointer = response[1];
    if (result->entry == 0)
    {
        log_error("ELF load rejected: %s result=%d", path, (s32)response[3]);
    }
    return result->entry != 0;
}
