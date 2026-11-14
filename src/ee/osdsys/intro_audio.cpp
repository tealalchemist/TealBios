// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/intro_audio.hpp>

#include <common/log.h>
#include <ipc/osd_audio.h>

#include <ee/osdsys/iop_module.hpp>

void IntroAudio::Initialize(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                            u8* loadfile_buffer)
{
    bool ready = LoadIopModule(sif, loadfile, loadfile_buffer, "rom0:OSDAUDIO");

    if (ready)
    {
        ready = m_control.Bind(sif, OSD_AUDIO_SERVICE);
    }

    if (ready)
    {
        m_active = true;
        m_bound = true;
    }
    else
    {
        log_warning("Startup audio unavailable");
    }
}

void IntroAudio::Advance(ee_sif_command_context& sif, bool allow_rpc, u32 fade_frames)
{
    const u32 frame = m_frame++;

    if (!m_active || !allow_rpc || (fade_frames == 0 && frame < m_next_frame))
    {
        return;
    }

    u32 result;
    s32 function = OSD_AUDIO_FADE;

    if (fade_frames == 0)
    {
        function = OSD_AUDIO_ADVANCE;
    }

    const u32 request = frame | (fade_frames << 16);

    if (!m_control.Call(sif, function, request, result) || result == 0)
    {
        log_warning("Startup audio update failed");
        Stop(sif);
        return;
    }

    if (result == OSD_AUDIO_DONE)
    {
        m_active = false;
    }
    else
    {
        m_next_frame = result - 1;
    }
}

bool IntroAudio::SendCommand(ee_sif_command_context& sif, u32 command, u32 value)
{
    if (!m_bound)
    {
        return false;
    }

    alignas(16) ee_sif_command_header packet{};
    packet.packet_size_and_data_size = sizeof(packet);
    packet.command_id = command;
    packet.option = value;

    // No reply competes with the memory card loader's outstanding RPC.
    if (!ee_sif_command_send(&sif, &packet, sizeof(packet), 1000000))
    {
        log_warning("Menu sound command could not be sent");
        return false;
    }

    return true;
}

bool IntroAudio::PlayMenuSound(ee_sif_command_context& sif, u32 sound)
{
    return SendCommand(sif, OSD_AUDIO_MENU_COMMAND, sound);
}

void IntroAudio::UpdateAmbience(ee_sif_command_context& sif, bool menu_visible)
{
    if (!m_bound || m_active)
    {
        return;
    }

    if (!menu_visible)
    {
        if (m_ambience_started && SendCommand(sif, OSD_AUDIO_AMBIENCE_COMMAND, 0))
        {
            m_ambience_started = false;
        }

        m_ambience_gap = 360;
        m_chime_gap = 15;
        return;
    }

    if (m_chime_gap > 0)
    {
        --m_chime_gap;
    }
    else
    {
        m_chime_random = m_chime_random * 1664525 + 1013904223;
        const u32 level = 10 + (m_chime_random >> 24) % 24;
        const u32 pitch = ((m_chime_random >> 20) & OSD_AUDIO_CHIME_PITCH_MASK) << OSD_AUDIO_CHIME_PITCH_SHIFT;

        if (SendCommand(sif, OSD_AUDIO_AMBIENCE_COMMAND, OSD_AUDIO_AMBIENCE_CHIME | pitch | level))
        {
            m_ambience_started = true;
            m_chime_gap = 12 + (m_chime_random >> 8) % 20;
        }
    }

    if (m_ambience_gap > 0)
    {
        --m_ambience_gap;
        return;
    }

    m_ambience_random = m_ambience_random * 1664525 + 1013904223;
    const u32 level = 160 + (m_ambience_random >> 24) % 97;

    if (SendCommand(sif, OSD_AUDIO_AMBIENCE_COMMAND, level))
    {
        m_ambience_started = true;
        m_ambience_gap = 660 + (m_ambience_random >> 16) % 661;
    }
}

bool IntroAudio::Stop(ee_sif_command_context& sif)
{
    u32 result;

    if (m_bound && (!m_control.Call(sif, OSD_AUDIO_STOP, 0, result) || result != OSD_AUDIO_DONE))
    {
        return false;
    }

    m_active = false;
    return true;
}
