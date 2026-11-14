// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <ee/shared/sif_command.h>
#include <ee/shared/sif_rpc.h>
#include <ipc/cdvd.h>

EXTERN_C_BEGIN

typedef enum ee_cdvd_media_state
{
    EE_CDVD_MEDIA_ERROR,
    EE_CDVD_MEDIA_NONE,
    EE_CDVD_MEDIA_DETECTING,
    EE_CDVD_MEDIA_READY,
    EE_CDVD_MEDIA_UNSUPPORTED,
} ee_cdvd_media_state;

ee_cdvd_media_state ee_cdvd_classify_media_type(u32 media_type);

bool ee_cdvd_bind(ee_sif_command_context *command,
                  ee_sif_rpc_client *client, u32 attempts);
bool ee_cdvd_get_media_state(ee_sif_command_context *command,
                             ee_sif_rpc_client *client,
                             u8 *result_buffer,
                             ee_cdvd_media_state *state,
                             u32 *media_type, u32 attempts);

EXTERN_C_END
