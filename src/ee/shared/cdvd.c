// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/shared/cdvd.h>
#include <ee/shared/memory.h>
#include <ee/hw/addresses.h>

enum
{
    EE_CDVD_TYPE_NO_DISC = 0x00,
    EE_CDVD_TYPE_DETECT = 0x01,
    EE_CDVD_TYPE_DETECT_DUAL_LAYER_DVD = 0x04,
    EE_CDVD_TYPE_PS2_CD = 0x12,
    EE_CDVD_TYPE_PS2_CDDA = 0x13,
    EE_CDVD_TYPE_PS2_DVD = 0x14,
};

bool ee_cdvd_bind(ee_sif_command_context *command,
                  ee_sif_rpc_client *client, u32 attempts)
{
    return ee_sif_rpc_bind(command, client,
                           CDVD_SCMD_SERVICE_ID, attempts);
}

bool ee_cdvd_get_media_state(ee_sif_command_context *command,
                             ee_sif_rpc_client *client,
                             u8 *result_buffer,
                             ee_cdvd_media_state *state,
                             u32 *media_type, u32 attempts)
{
    if (command == nullptr || client == nullptr || result_buffer == nullptr || state == nullptr)
    {
        return false;
    }

    if (media_type == nullptr || ((uptr)result_buffer & 15) != 0)
    {
        return false;
    }

    memset(result_buffer, 0, 16);

    if (!ee_sif_rpc_call(command, client, CDVD_SCMD_GET_DISK_TYPE, nullptr, 0, result_buffer, 4, attempts))
    {
        *state = EE_CDVD_MEDIA_ERROR;
        return false;
    }

    const volatile u32 *uncached = ee_uncached(result_buffer);
    *media_type = uncached[0];
    *state = ee_cdvd_classify_media_type(*media_type);
    return true;
}

ee_cdvd_media_state ee_cdvd_classify_media_type(u32 media_type)
{
    if (media_type == EE_CDVD_TYPE_NO_DISC)
    {
        return EE_CDVD_MEDIA_NONE;
    }

    if (media_type >= EE_CDVD_TYPE_DETECT && media_type <= EE_CDVD_TYPE_DETECT_DUAL_LAYER_DVD)
    {
        return EE_CDVD_MEDIA_DETECTING;
    }

    if (media_type >= EE_CDVD_TYPE_PS2_CD && media_type <= EE_CDVD_TYPE_PS2_DVD)
    {
        return EE_CDVD_MEDIA_READY;
    }

    return EE_CDVD_MEDIA_UNSUPPORTED;
}
