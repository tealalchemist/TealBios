// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <ee/shared/sif_command.h>
#include <ee/shared/sif_rpc.h>
#include <ipc/cdvd.h>

EXTERN_C_BEGIN

// Disc types reported by the CDVD get-disk-type command.
enum
{
    EE_CDVD_TYPE_NO_DISC = 0x00,
    EE_CDVD_TYPE_DETECT = 0x01,
    EE_CDVD_TYPE_DETECT_DUAL_LAYER_DVD = 0x04,
    EE_CDVD_TYPE_PS1_CD = 0x10,
    EE_CDVD_TYPE_PS1_CDDA = 0x11,
    EE_CDVD_TYPE_PS2_CD = 0x12,
    EE_CDVD_TYPE_PS2_CDDA = 0x13,
    EE_CDVD_TYPE_PS2_DVD = 0x14,
    EE_CDVD_TYPE_AUDIO_CD = 0xfd,
    EE_CDVD_TYPE_VIDEO_DVD = 0xfe,
};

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
