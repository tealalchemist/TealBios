// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/osdsys/status_feed.hpp>

class IntroAudio
{
public:
    void Initialize(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                    u8* loadfile_buffer);
    void Advance(ee_sif_command_context& sif, bool allow_rpc, u32 fade_frames);
    bool PlayMenuSound(ee_sif_command_context& sif, u32 sound);
    void UpdateAmbience(ee_sif_command_context& sif, bool menu_visible);
    bool Stop(ee_sif_command_context& sif);

private:
    bool SendCommand(ee_sif_command_context& sif, u32 command, u32 value);

    StatusFeed m_control;
    u32 m_frame{};
    u32 m_next_frame{};
    u32 m_ambience_gap{360};
    u32 m_chime_gap{15};
    u32 m_chime_random{149};
    bool m_ambience_started{};
    u32 m_ambience_random{217};
    bool m_active{};
    bool m_bound{};
};
