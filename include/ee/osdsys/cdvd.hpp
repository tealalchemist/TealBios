// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/shared/cdvd.h>

#include <ee/osdsys/status_feed.hpp>

class Cdvd
{
public:
    bool Initialize(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                    u8* loadfile_buffer);
    bool Stop(ee_sif_command_context& sif);
    void Update(ee_sif_command_context& sif, bool allow_rpc);
    bool IsReady() const;
    bool HasMediaStatus() const;
    bool ReadSettings(ee_sif_command_context& sif, u32& options);
    bool WriteSettings(ee_sif_command_context& sif, u32 options);
    ee_cdvd_media_state GetMediaState() const;
    // The drive's disc type code, or 0xffffffff before the first report.
    u32 GetMediaType() const;

private:
    void SetMedia(u32 type, ee_cdvd_media_state state);

    StatusFeed m_feed;
    ee_sif_rpc_client m_client{};
    alignas(64) u8 m_result_buffer[64]{};
    ee_cdvd_media_state m_media_state{ EE_CDVD_MEDIA_NONE };
    static constexpr u32 unknown_media_type = 0xffffffff;

    u32 m_media_type{ unknown_media_type };
    u32 m_poll_delay{};
    bool m_bound{};
    bool m_module_loaded{};
};
