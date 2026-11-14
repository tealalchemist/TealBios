// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

#include <ee/shared/sif_command.h>
#include <ee/shared/sif_rpc.h>
#include <ipc/loadfile.h>

EXTERN_C_BEGIN

enum
{
    EE_LOADFILE_BUFFER_SIZE = 512,
    // Request: 8-byte header, the path, then the argument string.
    EE_LOADFILE_PATH_OFFSET = 8,
    EE_LOADFILE_PATH_SIZE = 252,
    EE_LOADFILE_ARGUMENTS_OFFSET = EE_LOADFILE_PATH_OFFSET + EE_LOADFILE_PATH_SIZE,
};

typedef struct ee_loadfile_elf_result
{
    u32 entry;
    u32 global_pointer;
} ee_loadfile_elf_result;

bool ee_loadfile_load_module(ee_sif_command_context *command,
                             ee_sif_rpc_client *client,
                             u8 *buffer, const char *path,
                             s32 *module_id, s32 *module_result,
                             u32 attempts);
bool ee_loadfile_load_elf(ee_sif_command_context *command,
                          ee_sif_rpc_client *client,
                          u8 *buffer, const char *path,
                          ee_loadfile_elf_result *result,
                          u32 attempts);

EXTERN_C_END
