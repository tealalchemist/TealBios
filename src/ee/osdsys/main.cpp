// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// OSDSYS is the TealBios menu. It plays the startup intro, then offers Boot
// Disc, Memory Cards and Settings, and boots the disc automatically if that
// setting is on. The headless ROM uses OSDSYS-HEADLESS (headless.cpp) instead.

#include <common/log.h>
#include <ee/hw/addresses.h>
#include <ee/shared/fileio.h>
#include <ee/shared/loadfile.h>
#include <ee/shared/sif.h>
#include <ee/shared/sif_command.h>

#include <ee/osdsys/accent.hpp>
#include <ee/osdsys/accessibility.hpp>
#include <ee/osdsys/cdvd.hpp>
#include <ee/osdsys/gamepad.hpp>
#include <ee/osdsys/intro.hpp>
#include <ee/osdsys/intro_audio.hpp>
#include <ee/osdsys/memory_card_browser.hpp>
#include <ee/osdsys/memory_resource.hpp>
#include <ee/osdsys/osd_icons.hpp>
#include <ee/osdsys/osd_ui.hpp>
#include <ee/osdsys/renderer.hpp>
#include <ee/osdsys/system_info.hpp>
#include <ee/osdsys/utility.hpp>

constexpr usize osdsys_memory_size = 512 * 1024;
alignas(64) u8 osdsys_memory[osdsys_memory_size];
ee_sif_command_context sif_command_context;
ee_sif_rpc_client loadfile_client;
ee_sif_rpc_client fileio_client;
alignas(64) u8 loadfile_buffer[512];
alignas(64) u8 fileio_request_buffer[EE_FILEIO_OPEN_BUFFER_SIZE];
alignas(64) u8 fileio_result_buffer[64];
alignas(64) u8 fileio_read_data[64];

static s32 ReadStartupAsset(const char* path, u8* data, usize capacity)
{
    s32 descriptor = -1;
    bool opened = false;

    if (fileio_client.bound)
    {
        opened = ee_fileio_open(&sif_command_context, &fileio_client, fileio_request_buffer,
                                fileio_result_buffer, path, EE_FILEIO_OPEN_READ, &descriptor, 1000000);
    }

    if (!opened || descriptor < 0)
    {
        log_warning("Failed to open %s", path);
        return -1;
    }

    u32 total = 0;
    bool read = true;

    while (total < capacity)
    {
        constexpr u32 chunk_size = 128 * 1024;
        const u32 remaining = capacity - total;
        u32 amount = remaining;

        if (remaining > chunk_size)
        {
            amount = chunk_size;
        }

        s32 bytes_read = -1;
        read = ee_fileio_read(&sif_command_context, &fileio_client,
                              fileio_request_buffer, fileio_result_buffer, fileio_read_data,
                              descriptor, data + total, amount, &bytes_read, 8000000)
            && bytes_read >= 0 && static_cast<u32>(bytes_read) <= amount;

        if (!read)
        {
            break;
        }

        total += bytes_read;

        if (static_cast<u32>(bytes_read) < amount)
        {
            break;
        }
    }

    s32 close_result = -1;
    ee_fileio_close(&sif_command_context, &fileio_client,
                    fileio_request_buffer, fileio_result_buffer,
                    descriptor, &close_result, 1000000);

    if (!read)
    {
        log_warning("Failed to read %s", path);
        return -1;
    }

    return total;
}

extern "C" void osdsys_main()
{
    FreeListMemoryResource memory_resource
    {
        osdsys_memory,
                                          sizeof(osdsys_memory)
    };

    static Renderer renderer;
    g_renderer = &renderer;
    g_renderer->InitializeVramLayout();
    MemoryCardBrowser memory_cards{memory_resource, sif_command_context};

    if (ee_sif_command_initialize(&sif_command_context, 1000000))
    {
        log_debug("SIF command initialized");
    }
    else
    {
        log_warning("SIF command initialization failed");
    }

    if (ee_sif_rpc_bind(&sif_command_context, &loadfile_client, LOADFILE_SERVICE_ID, 1000000))
    {
        log_debug("LOADFILE RPC bound");
    }
    else
    {
        log_warning("LOADFILE RPC bind failed");
    }

    const bool fileio_bound = ee_sif_rpc_bind(
        &sif_command_context, &fileio_client,
        FILEIO_SERVICE_ID, 1000000);

    if (fileio_bound)
    {
        log_debug("FILEIO RPC bound");
    }
    else
    {
        log_warning("FILEIO RPC bind failed");
    }

    static Cdvd cdvd;
    alignas(64) static u8 font_asset[FONT_BASE_BYTES + FONT_BANK_BYTES];
    const s32 font_bytes = ReadStartupAsset("rom0:FONTM", font_asset, sizeof(font_asset));

    if (font_bytes != static_cast<s32>(sizeof(font_asset)))
    {
        panic("Failed to load FONTM");
    }

    g_renderer->LoadFont(font_asset);

    // Without icons the cube stands in for them.
    alignas(64) static u8 icons_data[osd_icons_capacity];
    const s32 icons_bytes = ReadStartupAsset("rom0:OSDICONS", icons_data, sizeof(icons_data));
    const auto* icons = static_cast<const u8*>(ee_uncached(icons_data));

    if (icons_bytes <= 0 || !LoadOsdIcons(icons, static_cast<usize>(icons_bytes)))
    {
        log_warning("OSD icons unavailable");
    }
    log_debug("font atlas loaded");
    alignas(64) static u8 romver_data[64];
    const s32 romver_bytes = ReadStartupAsset("rom0:ROMVER", romver_data, sizeof(romver_data));
    const SystemInfo system_info = ParseRomVersion(
        static_cast<const volatile u8*>(ee_uncached(romver_data)), romver_bytes);
    memory_cards.Initialize(loadfile_client, loadfile_buffer);
    PolymorphicAllocator<Gamepad> gamepad_allocator{ memory_resource };
    g_gamepad = ConstructAt(gamepad_allocator.Allocate(1));
    g_gamepad->Initialize(sif_command_context, loadfile_client, loadfile_buffer);
    cdvd.Initialize(sif_command_context, loadfile_client, loadfile_buffer);
    u32 options = OSD_SETTING_DEFAULTS;
    cdvd.ReadSettings(sif_command_context, options);
    SetOsdAccent(osd_setting_get(options, OSD_SETTING_ACCENT_MASK, OSD_SETTING_ACCENT_SHIFT));
    g_renderer->SetButtonStyle(
        osd_setting_get(options, OSD_SETTING_BUTTONS_MASK, OSD_SETTING_BUTTONS_SHIFT));
    SetOsdAccessibility(options);
    const bool play_intro = (options & OSD_SETTING_PLAY_INTRO) != 0;
    IntroAudio intro_audio;
    OsdUi ui{ *g_gamepad, cdvd, memory_cards, intro_audio, sif_command_context,
              fileio_client, loadfile_client, loadfile_buffer, options, system_info };
    alignas(64) static u8 intro_data[intro_capacity];
    s32 intro_size = 0;

    if (play_intro)
    {
        intro_size = ReadStartupAsset("rom0:OSDINTRO", intro_data, sizeof(intro_data));
    }

    intro_audio.Initialize(sif_command_context, loadfile_client, loadfile_buffer);
    g_renderer->Initialize();
    const auto* intro = static_cast<const u8*>(ee_uncached(intro_data));

    if (intro_size <= 0 || !PlayIntro(intro, static_cast<usize>(intro_size), ui, *g_gamepad))
    {
        intro_audio.Stop(sif_command_context);

        if (play_intro)
        {
            log_warning("Startup scene unavailable");
        }

        g_renderer->BeginFrame();
        ui.Draw();
        g_renderer->Present(false);
    }

    log_info("OSDSYS ready");

    for (;;)
    {
        g_gamepad->Update();
        ui.Update();
        g_renderer->BeginFrame();
        ui.Draw();
        g_renderer->Present();
        ui.AdvanceIntroAudio();
        ui.AfterPresent();
    }
}
