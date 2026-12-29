// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/cdvd.hpp>
#include <ee/osdsys/iop_module.hpp>

#include <common/log.h>

bool Cdvd::Initialize(ee_sif_command_context& sif, ee_sif_rpc_client& loadfile,
                      u8* loadfile_buffer)
{
    if (!m_module_loaded && !m_bound)
    {
        m_module_loaded = LoadIopModule(sif, loadfile, loadfile_buffer, "rom0:OSDCDVD");
    }

    if (m_module_loaded)
    {
        if (m_feed.Start(sif, OSD_DISC_SERVICE))
        {
            return true;
        }

        log_warning("OSDCDVD status registration failed");
        return false;
    }

    if (!m_bound)
    {
        m_bound = ee_cdvd_bind(&sif, &m_client, 1000000);

        if (!m_bound)
        {
            log_warning("CDVD SCMD RPC bind failed");
        }
    }

    return m_bound;
}

bool Cdvd::Stop(ee_sif_command_context& sif)
{
    return m_feed.Stop(sif);
}

void Cdvd::Update(ee_sif_command_context& sif, bool allow_rpc)
{
    if (m_module_loaded)
    {
        u32 media_type;
        u32 flags;

        if (m_feed.Read(media_type, flags))
        {
            auto state = ee_cdvd_classify_media_type(media_type);

            if (state == EE_CDVD_MEDIA_READY && (flags & OSD_DISC_READY) == 0)
            {
                // The drive reports busy while it reads. A disc already reported
                // ready stays ready until its media type changes.
                if (m_media_state != EE_CDVD_MEDIA_READY || media_type != m_media_type)
                {
                    state = EE_CDVD_MEDIA_DETECTING;
                }
            }

            SetMedia(media_type, state);
        }

        return;
    }

    if (m_poll_delay != 0)
    {
        --m_poll_delay;
        return;
    }

    if (!allow_rpc)
    {
        return;
    }

    m_poll_delay = 30;
    ee_cdvd_media_state media_state = EE_CDVD_MEDIA_ERROR;
    u32 media_type = 0;

    if (m_bound)
    {
        const bool polled = ee_cdvd_get_media_state(&sif, &m_client, m_result_buffer, &media_state,
                                                    &media_type, 1000000);

        if (!polled)
        {
            media_state = EE_CDVD_MEDIA_ERROR;
        }
    }

    SetMedia(media_type, media_state);
}

void Cdvd::SetMedia(u32 media_type, ee_cdvd_media_state media_state)
{
    if (media_type != m_media_type || media_state != m_media_state)
    {
        log_debug("CDVD media type=%u state=%u", media_type,
                  static_cast<u32>(media_state));
        m_media_type = media_type;
        m_media_state = media_state;
    }
}

bool Cdvd::IsReady() const
{
    return m_media_state == EE_CDVD_MEDIA_READY;
}

ee_cdvd_media_state Cdvd::GetMediaState() const
{
    return m_media_state;
}

u32 Cdvd::GetMediaType() const
{
    return m_media_type;
}

bool Cdvd::HasMediaStatus() const
{
    return m_media_type != unknown_media_type;
}

bool Cdvd::ReadSettings(ee_sif_command_context& sif, u32& options)
{
    u32 result;

    if (!m_feed.Call(sif, OSD_DISC_READ_SETTINGS, 0, result) || !(result & OSD_SETTINGS_OK))
    {
        return false;
    }

    options = result & OSD_SETTING_MASK;
    return true;
}

bool Cdvd::WriteSettings(ee_sif_command_context& sif, u32 options)
{
    u32 result;
    return m_feed.Call(sif, OSD_DISC_WRITE_SETTINGS, options, result)
        && result == (OSD_SETTINGS_OK | options);
}
