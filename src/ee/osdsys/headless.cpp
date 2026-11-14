// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// Headless OSDSYS: boots the disc with no user interface. Each condition that
// prevents a boot fills the screen with its own color and logs a message, so
// a failure can be diagnosed from either the display or the console.

#include <common/log.h>
#include <ee/shared/cdvd.h>
#include <ee/shared/fileio.h>
#include <ee/shared/gif.h>
#include <ee/shared/gs.h>
#include <ee/shared/sif.h>
#include <ee/shared/sif_command.h>

#include <ee/osdsys/disc_boot.hpp>
#include <ee/osdsys/draw.hpp>

enum class Status : u8
{
    Starting,
    Detecting,
    DiscReady,
    NoDisc,
    UnsupportedDisc,
    NoBootPath,
    BootFailed,
    DriveUnavailable,
};

static ee_sif_command_context sif_command_context;
static ee_sif_rpc_client fileio_client;
static ee_sif_rpc_client cdvd_client;
alignas(64) static u8 cdvd_result_buffer[64];

static Color StatusColor(Status status)
{
    Color color =
    {
        .m_red = 0x00,
        .m_green = 0x00,
        .m_blue = 0x00,
        .m_alpha = 0x80,
    };

    switch (status)
    {
    case Status::Starting:
    case Status::Detecting:
    case Status::DiscReady:
        break;
    case Status::NoDisc:
        color.m_red = 0xff;
        break;
    case Status::UnsupportedDisc:
        color.m_red = 0xff;
        color.m_green = 0x80;
        break;
    case Status::NoBootPath:
        color.m_red = 0xff;
        color.m_blue = 0xff;
        break;
    case Status::BootFailed:
        color.m_red = 0xff;
        color.m_green = 0xff;
        break;
    case Status::DriveUnavailable:
        color.m_red = 0x80;
        color.m_blue = 0xff;
        break;
    }

    return color;
}

static void ShowStatus(Status status)
{
    const gs_display_config& display = GS_DISPLAY_480P_640_480;
    gs_set_draw_context(&display, 0, GS_PSMCT32);
    DrawSprite(display, 0, OsdTop(display), display.width, OsdTop(display) + OsdHeight(display),
               StatusColor(status), false);
    gs_wait_finish();
    gs_set_display(&display, 0, GS_PSMCT32);
}

static void LogStatus(Status status, u32 media_type)
{
    switch (status)
    {
    case Status::Starting:
    case Status::DiscReady:
        break;
    case Status::Detecting:
        log_info("Disc detected; waiting for the drive");
        break;
    case Status::NoDisc:
        log_warning("No disc; waiting for one (screen red)");
        break;
    case Status::UnsupportedDisc:
        log_error("Disc type 0x%x is not a PS2 disc (screen orange)", media_type);
        break;
    case Status::NoBootPath:
        log_error("No BOOT2 path in SYSTEM.CNF (screen magenta)");
        break;
    case Status::BootFailed:
        log_error("Could not start the disc program (screen yellow)");
        break;
    case Status::DriveUnavailable:
        log_error("CDVD drive status unavailable (screen purple)");
        break;
    }
}

static Status ReadDriveStatus(u32& media_type)
{
    if (!cdvd_client.bound)
    {
        ee_cdvd_bind(&sif_command_context, &cdvd_client, 1000000);
    }

    ee_cdvd_media_state state = EE_CDVD_MEDIA_ERROR;
    media_type = 0;

    if (cdvd_client.bound)
    {
        const bool polled = ee_cdvd_get_media_state(&sif_command_context, &cdvd_client, cdvd_result_buffer,
                                                    &state, &media_type, 1000000);

        if (!polled)
        {
            state = EE_CDVD_MEDIA_ERROR;
        }
    }

    switch (state)
    {
    case EE_CDVD_MEDIA_NONE:
        return Status::NoDisc;
    case EE_CDVD_MEDIA_DETECTING:
        return Status::Detecting;
    case EE_CDVD_MEDIA_READY:
        return Status::DiscReady;
    case EE_CDVD_MEDIA_UNSUPPORTED:
        return Status::UnsupportedDisc;
    case EE_CDVD_MEDIA_ERROR:
        break;
    }

    return Status::DriveUnavailable;
}

extern "C" void osdsys_main()
{
    // Poll the drive about twice a second.
    constexpr u32 poll_frames = 30;

    log_info("Headless OSDSYS starting");

    if (!ee_sif_command_initialize(&sif_command_context, 1000000))
    {
        log_warning("SIF command initialization failed");
    }

    if (!ee_sif_rpc_bind(&sif_command_context, &fileio_client, FILEIO_SERVICE_ID, 1000000))
    {
        log_warning("FILEIO RPC bind failed");
    }

    static DiscBoot disc_boot{ sif_command_context, fileio_client };
    gs_reset();
    gs_set_crt(&GS_DISPLAY_480P_640_480);
    ShowStatus(Status::Starting);

    Status shown = Status::Starting;
    bool boot_attempted = false;

    for (;;)
    {
        u32 media_type = 0;
        Status status = ReadDriveStatus(media_type);

        // A disc that could not be booted keeps its color until it changes.
        if (status != Status::DiscReady)
        {
            boot_attempted = false;
        }
        else if (boot_attempted)
        {
            status = shown;
        }
        else
        {
            boot_attempted = true;
            status = Status::NoBootPath;

            if (disc_boot.ReadBootPath())
            {
                log_info("BOOT2 path: %s", disc_boot.BootPath());
                disc_boot.Execute();
                status = Status::BootFailed;
            }
        }

        if (status != shown)
        {
            LogStatus(status, media_type);
            ShowStatus(status);
            shown = status;
        }

        for (u32 frame = 0; frame < poll_frames; ++frame)
        {
            gs_wait_vsync();
        }
    }
}
