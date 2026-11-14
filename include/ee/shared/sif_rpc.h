// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <ipc/sif.h>

typedef struct ee_sif_command_context ee_sif_command_context;

EXTERN_C_BEGIN

typedef struct ee_sif_command_header
{
    u32 packet_size_and_data_size;
    u32 destination;
    u32 command_id;
    u32 option;
} ee_sif_command_header;

typedef struct ee_sif_rpc_header
{
    ee_sif_command_header command;
    s32 record_id;
    u32 packet_address;
    s32 rpc_id;
} ee_sif_rpc_header;

typedef struct ee_sif_rpc_bind_packet
{
    ee_sif_rpc_header header;
    u32 client_address;
    s32 server_id;
    u8 reserved[28];
} ee_sif_rpc_bind_packet;

typedef struct ee_sif_rpc_call_packet
{
    ee_sif_rpc_header header;
    u32 client_address;
    s32 function;
    s32 send_size;
    u32 receive_address;
    s32 receive_size;
    s32 receive_mode;
    u32 server_address;
    u8 reserved[8];
} ee_sif_rpc_call_packet;

typedef struct ee_sif_rpc_end_packet
{
    ee_sif_rpc_header header;
    u32 client_address;
    u32 command_id;
    u32 server_address;
    u32 server_buffer;
    u32 server_callback_buffer;
    u8 reserved[16];
} ee_sif_rpc_end_packet;

// Replies to calls carry the client and command; bind replies also carry the
// server's addresses.
enum
{
    EE_SIF_RPC_END_MINIMUM_SIZE = OFFSETOF(ee_sif_rpc_end_packet, server_address),
    EE_SIF_RPC_END_BIND_SIZE = OFFSETOF(ee_sif_rpc_end_packet, reserved),
};

STATIC_ASSERT(sizeof(ee_sif_command_header) == SIF_COMMAND_HEADER_SIZE,
              "SIF command header size changed");
STATIC_ASSERT(sizeof(ee_sif_rpc_header) == 28,
              "SIF RPC header size changed");
STATIC_ASSERT(sizeof(ee_sif_rpc_bind_packet) == 64,
              "SIF bind packet size changed");
STATIC_ASSERT(sizeof(ee_sif_rpc_call_packet) == 64,
              "SIF call packet size changed");
STATIC_ASSERT(sizeof(ee_sif_rpc_end_packet) == 64,
              "SIF end packet size changed");

typedef struct ee_sif_rpc_client
{
    u32 server_id;
    u32 server_address;
    u32 server_buffer;
    u32 server_callback_buffer;
    bool bound;
} ee_sif_rpc_client;

enum ee_sif_rpc_status
{
    EE_SIF_RPC_PENDING = 0,
    EE_SIF_RPC_COMPLETE = 1,
    EE_SIF_RPC_ERROR = 2,
};

typedef struct ee_sif_rpc_operation
{
    ee_sif_rpc_call_packet request;
    ee_sif_rpc_client *client;
    bool active;
} ee_sif_rpc_operation;

bool ee_sif_rpc_bind(ee_sif_command_context *command,
                     ee_sif_rpc_client *client,
                     u32 server_id, u32 attempts);
bool ee_sif_rpc_call(ee_sif_command_context *command,
                     ee_sif_rpc_client *client, s32 function,
                     void *send_buffer, u32 send_size,
                     void *receive_buffer, u32 receive_size,
                     u32 attempts);
bool ee_sif_rpc_call_begin(ee_sif_command_context *command,
                           ee_sif_rpc_client *client, s32 function,
                           void *send_buffer, u32 send_size,
                           void *receive_buffer, u32 receive_size,
                           ee_sif_rpc_operation *operation,
                           u32 attempts);
enum ee_sif_rpc_status ee_sif_rpc_call_poll(
    ee_sif_command_context *command,
    ee_sif_rpc_operation *operation);

// Copies a NUL-terminated path into a request field of field_size bytes.
// Returns false if it does not fit.
static inline bool ee_copy_request_path(u8 *field, const char *path, u32 field_size)
{
    u32 length = 0;

    while (path[length] != '\0' && length < field_size - 1)
    {
        field[length] = (u8)path[length];
        ++length;
    }

    if (path[length] != '\0')
    {
        return false;
    }

    field[length] = 0;
    return true;
}

EXTERN_C_END
