// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

#include <ee/shared/sif_command.h>
#include <ee/shared/sif_rpc.h>
#include <ipc/memory_card.h>

EXTERN_C_BEGIN

enum
{
    EE_MEMORY_CARD_REQUEST_SIZE = 48,
    EE_MEMORY_CARD_RESULT_SIZE = 64,
    EE_MEMORY_CARD_END_PARAMETER_SIZE = 64,
    // Path requests: 20-byte header, then the path.
    EE_MEMORY_CARD_PATH_OFFSET = 20,
    EE_MEMORY_CARD_PATH_SIZE = 1024,
    EE_MEMORY_CARD_DIRECTORY_REQUEST_SIZE = EE_MEMORY_CARD_PATH_OFFSET + EE_MEMORY_CARD_PATH_SIZE,
    EE_MEMORY_CARD_DIRECTORY_ENTRY_SIZE = 64,
    EE_MEMORY_CARD_DIRECTORY_ENTRY_NAME_OFFSET = 32,
    EE_MEMORY_CARD_DIRECTORY_ENTRY_NAME_SIZE = 32,
    EE_MEMORY_CARD_TYPE_PS2 = 2,
};

typedef struct ee_memory_card_versions
{
    u32 server;
    u32 manager;
} ee_memory_card_versions;

enum ee_memory_card_initialize_stage
{
    EE_MEMORY_CARD_INITIALIZE_OK = 0,
    EE_MEMORY_CARD_INITIALIZE_BIND = 1,
    EE_MEMORY_CARD_INITIALIZE_COMMAND_10 = 2,
    EE_MEMORY_CARD_INITIALIZE_COMMAND_7A = 3,
    EE_MEMORY_CARD_INITIALIZE_VERSION_QUERY = 4,
    EE_MEMORY_CARD_INITIALIZE_SERVER_RESULT = 5,
    EE_MEMORY_CARD_INITIALIZE_LEGACY_COMMAND = 6,
};

enum ee_memory_card_async_status
{
    EE_MEMORY_CARD_ASYNC_PENDING = 0,
    EE_MEMORY_CARD_ASYNC_COMPLETE = 1,
    EE_MEMORY_CARD_ASYNC_ERROR = 2,
};

enum ee_memory_card_async_command
{
    EE_MEMORY_CARD_ASYNC_NONE = 0,
    EE_MEMORY_CARD_ASYNC_OPEN = 1,
    EE_MEMORY_CARD_ASYNC_READ = 2,
    EE_MEMORY_CARD_ASYNC_CLOSE = 3,
    EE_MEMORY_CARD_ASYNC_GET_INFO = 4,
};

typedef struct ee_memory_card_async_operation
{
    ee_sif_rpc_operation rpc ALIGN(16);
    enum ee_memory_card_async_command command;
    u8 *result_buffer;
    u8 *end_parameter;
    void *destination;
    s32 result;
    // Set when a GET_INFO operation completes.
    s32 card_type;
    bool active;
} ee_memory_card_async_operation;

bool ee_memory_card_initialize(ee_sif_command_context *command,
                               ee_sif_rpc_client *client,
                               u8 *request_buffer, u8 *result_buffer,
                               ee_memory_card_versions *versions,
                               enum ee_memory_card_initialize_stage *stage,
                               u32 attempts);
bool ee_memory_card_get_info(ee_sif_command_context *command,
                             ee_sif_rpc_client *client,
                             u8 *request_buffer, u8 *result_buffer,
                             u8 *end_parameter, s32 port, s32 slot,
                             s32 *card_type, s32 *free_clusters,
                             s32 *result, u32 attempts);
bool ee_memory_card_get_directory(ee_sif_command_context *command,
                                  ee_sif_rpc_client *client,
                                  u8 *request_buffer, u8 *result_buffer,
                                  const char *path, s32 port, s32 slot,
                                  s32 mode, s32 maximum_entries,
                                  void *entries, s32 *entry_count,
                                  u32 attempts);
bool ee_memory_card_open(ee_sif_command_context *command,
                         ee_sif_rpc_client *client,
                         u8 *request_buffer, u8 *result_buffer,
                         const char *path, s32 port, s32 slot,
                         s32 mode, s32 *descriptor, u32 attempts);
bool ee_memory_card_read(ee_sif_command_context *command,
                         ee_sif_rpc_client *client,
                         u8 *request_buffer, u8 *result_buffer,
                         u8 *end_parameter, s32 descriptor,
                         void *destination, u32 size, s32 *bytes_read,
                         u32 attempts);
bool ee_memory_card_close(ee_sif_command_context *command,
                          ee_sif_rpc_client *client,
                          u8 *request_buffer, u8 *result_buffer,
                          s32 descriptor, s32 *result, u32 attempts);
bool ee_memory_card_open_async(
    ee_sif_command_context *command, ee_sif_rpc_client *client,
    u8 *request_buffer, u8 *result_buffer, const char *path,
    s32 port, s32 slot, s32 mode,
    ee_memory_card_async_operation *operation, u32 attempts);
bool ee_memory_card_read_async(
    ee_sif_command_context *command, ee_sif_rpc_client *client,
    u8 *request_buffer, u8 *result_buffer, u8 *end_parameter,
    s32 descriptor, void *destination, u32 size,
    ee_memory_card_async_operation *operation, u32 attempts);
bool ee_memory_card_close_async(
    ee_sif_command_context *command, ee_sif_rpc_client *client,
    u8 *request_buffer, u8 *result_buffer, s32 descriptor,
    ee_memory_card_async_operation *operation, u32 attempts);
bool ee_memory_card_get_info_async(
    ee_sif_command_context *command, ee_sif_rpc_client *client,
    u8 *request_buffer, u8 *result_buffer, u8 *end_parameter,
    s32 port, s32 slot, ee_memory_card_async_operation *operation, u32 attempts);
enum ee_memory_card_async_status ee_memory_card_poll(
    ee_sif_command_context *command,
    ee_memory_card_async_operation *operation,
    s32 *result);

EXTERN_C_END
