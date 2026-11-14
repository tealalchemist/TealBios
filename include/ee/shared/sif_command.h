// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

#include <ee/shared/sif_rpc.h>

EXTERN_C_BEGIN

typedef struct ee_sif_command_state
{
    u32 receive_buffer;
    u32 packet_buffer;
    u32 sub_address;
    u32 system_handlers;
    u32 system_handler_count;
    u32 handlers;
    u32 handler_count;
    u32 software_registers;
} ee_sif_command_state;

typedef struct ee_sif_command_context
{
    u8 receive_buffer[128] ALIGN(64);
    u8 packet_buffer[128] ALIGN(64);
    u32 software_registers[32];
    ee_sif_command_state state;
    u32 sub_address;
    s32 handler_id;
    volatile bool packet_ready;
    bool initialized;
} ee_sif_command_context;

STATIC_ASSERT(sizeof(ee_sif_command_state) == 32,
              "SIF command state size changed");

bool ee_sif_command_initialize(ee_sif_command_context *context,
                               u32 attempts);
void ee_sif_command_shutdown(ee_sif_command_context *context);
bool ee_sif_command_prepare_receive(ee_sif_command_context *context);
bool ee_sif_command_arm_receive(ee_sif_command_context *context);
bool ee_sif_command_publish_state(ee_sif_command_context *context);
bool ee_sif_command_bind_sub_address(ee_sif_command_context *context);
bool ee_sif_command_send_initialize(ee_sif_command_context *context,
                                    u32 attempts);
bool ee_sif_command_receive(ee_sif_command_context *context,
                            void *packet, u32 capacity, u32 *size);
bool ee_sif_command_send(ee_sif_command_context *context,
                         void *packet, u32 size, u32 attempts);

EXTERN_C_END
