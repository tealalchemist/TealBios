// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/osd_ui.hpp>

#include <common/log.h>
#include <ipc/osd_audio.h>
#include <ee/shared/kernel.h>

#include <ee/osdsys/cdvd.hpp>
#include <ee/osdsys/gamepad.hpp>
#include <ee/osdsys/intro_audio.hpp>
#include <ee/osdsys/build_revision.h>
#include <ee/osdsys/draw.hpp>
#include <ee/osdsys/game_config.hpp>
#include <ee/osdsys/osd_scene.hpp>
#include <ee/osdsys/renderer.hpp>

static constexpr u32 card_transition_frames = 20;
static constexpr u32 menu_fade_frames = 8;
static constexpr u32 overlay_frames = 12;
// Frames at 60 Hz: 7 s before the startup screen boots on its own, and 0.5 s
// of no disc before it gives up waiting.
static constexpr u32 startup_timeout_frames = 420;
static constexpr u32 no_disc_frames_limit = 30;
// Raw stick offsets from center. GetY divides up by 128 and down by 127, so
// each threshold lands on an exact raw value.
static constexpr f32 stick_release_offset = 16.0f;
static constexpr f32 stick_press_offset = 48.0f;
static constexpr StringView setting_names[] =
{
    "Auto Boot", "Play Startup Animation", "Ambient Sound", "Menu Sound Effects",
};
static constexpr u32 setting_flags[] =
{
    OSD_SETTING_AUTO_BOOT, OSD_SETTING_PLAY_INTRO, OSD_SETTING_AMBIENT_SOUND, OSD_SETTING_MENU_EFFECTS,
};
static constexpr u32 setting_count = ARRAY_SIZE(setting_flags);
static_assert(setting_count == ARRAY_SIZE(setting_names));
// The game settings and System Info follow the toggles in the settings ring.
static constexpr u32 game_language_entry = setting_count;
static constexpr u32 game_aspect_entry = setting_count + 1;
static constexpr u32 system_info_entry = setting_count + 2;
static constexpr StringView game_language_name{"Game Language"};
static constexpr StringView game_aspect_name{"Game Aspect Ratio"};
static constexpr StringView system_info_name{"System Info"};
static constexpr StringView aspect_names[] = { "Standard (4:3)", "Widescreen (16:9)" };

// Shown under the choices, one or two lines per setting up to System Info.
static constexpr StringView setting_descriptions[][2] =
{
    { "Start the disc right away at startup.", "Press a button to stay in the menu." },
    { "Show the startup animation before the menu.", "" },
    { "Play the background ambience in the menus.", "" },
    { "Play sounds when moving and selecting in the menus.", "" },
    { "Games that offer more than one language may use",
      "this to choose one. Auto follows the BIOS region." },
    { "Games that support widescreen may use this", "option to start in 16:9." },
};
static_assert(ARRAY_SIZE(setting_descriptions) == system_info_entry);

static StringView SettingName(u32 index)
{
    if (index < setting_count)
    {
        return setting_names[index];
    }

    if (index == game_language_entry)
    {
        return game_language_name;
    }

    if (index == game_aspect_entry)
    {
        return game_aspect_name;
    }

    return system_info_name;
}

static u8 LanguageSetting(u32 options)
{
    return static_cast<u8>((options & OSD_SETTING_LANGUAGE_MASK) >> OSD_SETTING_LANGUAGE_SHIFT);
}

static u8 AspectSetting(u32 options)
{
    return static_cast<u8>((options & OSD_SETTING_ASPECT_MASK) >> OSD_SETTING_ASPECT_SHIFT);
}

OsdUi::OsdUi(Gamepad& gamepad, Cdvd& cdvd, MemoryCardBrowser& memory_cards,
             IntroAudio& intro_audio, ee_sif_command_context& sif, ee_sif_rpc_client& fileio,
             ee_sif_rpc_client& loadfile, u8* loadfile_buffer, u32 options,
             const SystemInfo& system_info)
    : m_gamepad{ gamepad }
    , m_cdvd{ cdvd }
    , m_memory_cards{ memory_cards }
    , m_intro_audio{ intro_audio }
    , m_sif{ sif }
    , m_loadfile{ loadfile }
    , m_loadfile_buffer{ loadfile_buffer }
    , m_disc_boot{ sif, fileio }
    , m_system_info{ system_info }
    , m_options{ options }
    , m_auto_boot_pending{ (options & OSD_SETTING_AUTO_BOOT) != 0 }
{
}

int OsdUi::ReadStickNavigation()
{
    const f32 stick_y = m_gamepad.GetY(Stick::Left);

    if (m_stick_direction != 0)
    {
        if (stick_y >= -stick_release_offset / 127.0f && stick_y <= stick_release_offset / 128.0f)
        {
            m_stick_direction = 0;
        }

        return 0;
    }

    if (stick_y >= stick_press_offset / 128.0f)
    {
        m_stick_direction = -1;
    }
    else if (stick_y <= -stick_press_offset / 127.0f)
    {
        m_stick_direction = 1;
    }

    return m_stick_direction;
}

void OsdUi::Update()
{
    if (m_confirm_frames != 0 && --m_confirm_frames == 0 && (m_options & OSD_SETTING_MENU_EFFECTS))
    {
        m_intro_audio.PlayMenuSound(m_sif, OSD_SOUND_CONFIRM_SECOND);
    }

    const int stick_pressed = ReadStickNavigation();
    const bool navigate_up = m_gamepad.WasPressed(Button::Up) || stick_pressed < 0;
    const bool navigate_down = m_gamepad.WasPressed(Button::Down) || stick_pressed > 0;

    switch (m_screen)
    {
    case OsdScreen::MainMenu:
        UpdateMainMenu(navigate_up, navigate_down);
        break;
    case OsdScreen::OpeningMemoryCards:
        if (m_gamepad.WasPressed(Button::Circle))
        {
            Back();
            m_screen = OsdScreen::ClosingMemoryCards;
        }
        else if (++m_card_transition_frame == card_transition_frames)
        {
            m_screen = OsdScreen::MemoryCards;
        }

        break;
    case OsdScreen::ClosingMemoryCards:
        if (m_card_transition_frame == 0 || --m_card_transition_frame == 0)
        {
            m_memory_cards.Close();
            m_screen = OsdScreen::MainMenu;
        }

        break;
    case OsdScreen::MemoryCards:
        UpdateMemoryCards(navigate_up, navigate_down);
        break;
    case OsdScreen::SaveDetails:
        UpdateSaveDetails();
        break;
    case OsdScreen::ConfirmSaveDelete:
        UpdateSaveDelete(navigate_up, navigate_down);
        break;
    case OsdScreen::Settings:
    case OsdScreen::SettingChoice:
    case OsdScreen::SystemInfo:
        UpdateSettings(navigate_up, navigate_down);
        break;
    case OsdScreen::ReadingDisc:
    case OsdScreen::LoadingProgram:
        break;
    case OsdScreen::InvalidConfiguration:
    case OsdScreen::LoadFailed:
        if (m_gamepad.WasPressed(Button::Circle))
        {
            Back();
            m_screen = OsdScreen::MainMenu;
        }

        break;
    }

    if (m_move_sound)
    {
        if (m_options & OSD_SETTING_MENU_EFFECTS)
        {
            m_intro_audio.PlayMenuSound(m_sif, OSD_SOUND_MOVE);
        }

        m_move_sound = false;
    }

    m_memory_cards.Update();
    const float distance = static_cast<float>(m_selection) - m_menu_position;

    if (distance > -0.001f && distance < 0.001f)
    {
        m_menu_position = static_cast<float>(m_selection);
    }
    else
    {
        m_menu_position += distance * 0.14f;
    }
}

bool OsdUi::Confirm()
{
    m_move_sound = false;
    const bool played = (m_options & OSD_SETTING_MENU_EFFECTS)
        && m_intro_audio.PlayMenuSound(m_sif, OSD_SOUND_CONFIRM_FIRST);
    m_confirm_frames = 0;

    if (played)
    {
        m_confirm_frames = 2;
    }

    return played;
}

void OsdUi::Back()
{
    m_move_sound = false;
    m_confirm_frames = 0;

    if (m_options & OSD_SETTING_MENU_EFFECTS)
    {
        m_intro_audio.PlayMenuSound(m_sif, OSD_SOUND_BACK);
    }
}

void OsdUi::UpdateMainMenu(bool navigate_up, bool navigate_down)
{
    if (m_auto_boot_pending)
    {
        if (m_cdvd.HasMediaStatus() && m_cdvd.GetMediaState() == EE_CDVD_MEDIA_NONE)
        {
            ++m_no_disc_frames;
        }
        else
        {
            m_no_disc_frames = 0;
        }

        ++m_startup_frames;
        const bool navigated = navigate_up || navigate_down;
        const bool pressed = m_gamepad.IsDown(Button::Circle) || m_gamepad.WasPressed(Button::Cross);
        const bool timed_out = m_startup_frames >= startup_timeout_frames;
        const bool unbootable = m_no_disc_frames >= no_disc_frames_limit
            || m_cdvd.GetMediaState() == EE_CDVD_MEDIA_UNSUPPORTED;

        if (navigated || pressed || timed_out || unbootable)
        {
            m_auto_boot_pending = false;
        }
        else if (m_cdvd.IsReady())
        {
            m_auto_boot_pending = false;
            m_selection = 0;
            m_screen = OsdScreen::ReadingDisc;
            return;
        }
    }

    if (navigate_up && m_selection > 0 && (m_selection != 1 || m_cdvd.IsReady()))
    {
        --m_selection;
        m_move_sound = true;
        m_yaw_velocity -= 0.10f;
    }

    if (navigate_down && m_selection < 2)
    {
        ++m_selection;
        m_move_sound = true;
        m_yaw_velocity += 0.10f;
    }

    if (!m_gamepad.WasPressed(Button::Cross))
    {
        return;
    }

    switch (m_selection)
    {
    case 0:
        if (!m_cdvd.IsReady())
        {
            break;
        }

        m_boot_sound_frames = 0;

        if (Confirm())
        {
            m_boot_sound_frames = 7;
        }

        m_screen = OsdScreen::ReadingDisc;
        break;
    case 1:
        if (!m_memory_cards.HasSaves())
        {
            break;
        }

        Confirm();
        m_memory_cards.Open();
        m_card_transition_frame = 0;
        m_screen = OsdScreen::OpeningMemoryCards;
        break;
    case 2:
        Confirm();
        m_screen = OsdScreen::Settings;
        m_setting = 0;
        m_settings_position = 0.0f;
        break;
    default:
        break;
    }
}

void OsdUi::UpdateMemoryCards(bool navigate_up, bool navigate_down)
{
    if (navigate_up)
    {
        const int move = m_memory_cards.MoveSelection(-1);
        m_yaw_velocity += move * 0.10f;

        if (move != 0)
        {
            m_move_sound = true;
        }
    }

    if (navigate_down)
    {
        const int move = m_memory_cards.MoveSelection(1);
        m_yaw_velocity += move * 0.10f;

        if (move != 0)
        {
            m_move_sound = true;
        }
    }

    if (m_gamepad.WasPressed(Button::Circle))
    {
        Back();
        m_screen = OsdScreen::ClosingMemoryCards;
    }
    else if (m_gamepad.WasPressed(Button::Cross) && m_memory_cards.HasSaves())
    {
        Confirm();
        m_overlay_frame = 0;
        m_overlay_closing = false;
        m_save_size_pending = true;
        m_screen = OsdScreen::SaveDetails;
    }
}

void OsdUi::UpdateSaveDetails()
{
    if (m_overlay_closing)
    {
        if (m_overlay_frame == 0 || --m_overlay_frame == 0)
        {
            m_screen = OsdScreen::MemoryCards;
        }

        return;
    }

    if (m_gamepad.WasPressed(Button::Circle))
    {
        Back();
        m_overlay_closing = true;
        return;
    }

    if (m_overlay_frame == overlay_frames && m_gamepad.WasPressed(Button::Square))
    {
        Confirm();
        m_delete_selected = false;
        m_delete_unavailable = false;
        m_screen = OsdScreen::ConfirmSaveDelete;
    }

    if (m_overlay_frame < overlay_frames)
    {
        ++m_overlay_frame;
    }
    else if (m_save_size_pending && !m_memory_cards.IsLoading())
    {
        m_memory_cards.ReadSelectedSize();
        m_save_size_pending = false;
    }
}

void OsdUi::UpdateSaveDelete(bool navigate_up, bool navigate_down)
{
    if (m_gamepad.WasPressed(Button::Circle))
    {
        Back();
        m_screen = OsdScreen::SaveDetails;
        return;
    }

    if (m_gamepad.WasPressed(Button::Cross) && !navigate_up && !navigate_down)
    {
        if (m_delete_selected && !m_delete_unavailable)
        {
            m_delete_unavailable = true;
        }
        else
        {
            Back();
            m_screen = OsdScreen::SaveDetails;
        }

        return;
    }

    if (!m_delete_unavailable && navigate_up != navigate_down && m_delete_selected != navigate_down)
    {
        m_delete_selected = navigate_down;
        m_move_sound = true;
    }
}

void OsdUi::UpdateSettings(bool navigate_up, bool navigate_down)
{
    m_settings_position += (static_cast<float>(m_setting) - m_settings_position) * 0.2f;

    if (m_notice_frames > 0)
    {
        --m_notice_frames;
    }

    if (m_screen == OsdScreen::Settings)
    {
        if (m_gamepad.WasPressed(Button::Circle))
        {
            Back();
            m_screen = OsdScreen::MainMenu;
            return;
        }

        if (navigate_up && m_setting > 0)
        {
            --m_setting;
            m_move_sound = true;
            m_yaw_velocity -= 0.10f;
        }

        if (navigate_down && m_setting < system_info_entry)
        {
            ++m_setting;
            m_move_sound = true;
            m_yaw_velocity += 0.10f;
        }

        if (m_gamepad.WasPressed(Button::Cross))
        {
            Confirm();
            m_overlay_closing = false;
            m_overlay_frame = 0;

            if (m_setting == system_info_entry)
            {
                m_screen = OsdScreen::SystemInfo;
            }
            else
            {
                if (m_setting == game_language_entry)
                {
                    const u8 language = LanguageSetting(m_options);
                    m_choice = language < OSD_LANGUAGE_COUNT ? language + 1u : 0u;
                }
                else if (m_setting == game_aspect_entry)
                {
                    m_choice = AspectSetting(m_options) == OSD_ASPECT_WIDESCREEN;
                }
                else
                {
                    m_choice = (m_options & setting_flags[m_setting]) != 0;
                }

                m_choice_position = static_cast<float>(m_choice);
                m_screen = OsdScreen::SettingChoice;
            }
        }

        return;
    }

    if (m_screen == OsdScreen::SystemInfo)
    {
        UpdateSystemInfo();
        return;
    }

    if (m_overlay_closing)
    {
        if (m_overlay_frame == 0 || --m_overlay_frame == 0)
        {
            m_screen = OsdScreen::Settings;
        }

        return;
    }

    if (m_overlay_frame < overlay_frames)
    {
        ++m_overlay_frame;
    }

    m_choice_position += (static_cast<float>(m_choice) - m_choice_position) * 0.2f;

    if (navigate_up && m_choice > 0)
    {
        --m_choice;
        m_move_sound = true;
    }

    if (navigate_down && m_choice + 1 < ChoiceCount())
    {
        ++m_choice;
        m_move_sound = true;
    }

    if (m_gamepad.WasPressed(Button::Circle))
    {
        Back();
        m_overlay_closing = true;
    }
    else if (m_gamepad.WasPressed(Button::Cross) && !m_memory_cards.IsLoading())
    {
        u32 options;

        if (m_setting == game_language_entry)
        {
            const u32 language = m_choice == 0 ? OSD_LANGUAGE_AUTO : m_choice - 1;
            options = (m_options & ~OSD_SETTING_LANGUAGE_MASK)
                    | (language << OSD_SETTING_LANGUAGE_SHIFT);
        }
        else if (m_setting == game_aspect_entry)
        {
            const u32 aspect = m_choice == 0 ? OSD_ASPECT_STANDARD : OSD_ASPECT_WIDESCREEN;
            options = (m_options & ~OSD_SETTING_ASPECT_MASK)
                    | (aspect << OSD_SETTING_ASPECT_SHIFT);
        }
        else
        {
            const u32 flag = setting_flags[m_setting];
            options = m_options & ~flag;

            if (m_choice != 0)
            {
                options = m_options | flag;
            }
        }

        if (options != m_options)
        {
            m_options = options;
            const bool saved = m_cdvd.WriteSettings(m_sif, m_options);
            m_notice_frames = 0;

            if (!saved)
            {
                m_notice_frames = 180;
                log_warning("Startup settings could not be saved");
            }
        }

        Confirm();
        m_overlay_closing = true;
    }
}

void OsdUi::UpdateSystemInfo()
{
    if (m_overlay_closing)
    {
        if (m_overlay_frame == 0 || --m_overlay_frame == 0)
        {
            m_screen = OsdScreen::Settings;
        }

        return;
    }

    if (m_overlay_frame < overlay_frames)
    {
        ++m_overlay_frame;
    }

    if (m_gamepad.WasPressed(Button::Circle))
    {
        Back();
        m_overlay_closing = true;
    }
}

void OsdUi::AdvanceIntroAudio(u32 fade_frames)
{
    m_intro_audio.Advance(m_sif, !m_memory_cards.IsLoading(), fade_frames);
}

void OsdUi::AfterPresent(bool menu_audio)
{
    switch (m_screen)
    {
    case OsdScreen::ReadingDisc:
        m_intro_audio.UpdateAmbience(m_sif, false);

        if (m_boot_sound_frames != 0 && --m_boot_sound_frames != 0)
        {
            break;
        }

        if (!m_memory_cards.IsLoading())
        {
            if (m_disc_boot.ReadBootPath())
            {
                m_screen = OsdScreen::LoadingProgram;
                log_info("BOOT2 path: %s", m_disc_boot.BootPath());
            }
            else
            {
                m_screen = OsdScreen::InvalidConfiguration;
                log_error("unable to read BOOT2 path");
            }
        }

        break;
    case OsdScreen::LoadingProgram:
        BootProgram();
        break;
    case OsdScreen::MainMenu:
    case OsdScreen::OpeningMemoryCards:
    case OsdScreen::MemoryCards:
    case OsdScreen::ClosingMemoryCards:
    case OsdScreen::SaveDetails:
    case OsdScreen::ConfirmSaveDelete:
    case OsdScreen::Settings:
    case OsdScreen::SettingChoice:
    case OsdScreen::SystemInfo:
        if (menu_audio)
        {
            m_intro_audio.UpdateAmbience(m_sif, (m_options & OSD_SETTING_AMBIENT_SOUND) != 0);
        }

        m_cdvd.Update(m_sif, !m_memory_cards.IsLoading());

        if (!m_cdvd.IsReady() && m_selection == 0)
        {
            m_selection = 1;
        }

        break;
    case OsdScreen::InvalidConfiguration:
    case OsdScreen::LoadFailed:
        break;
    }

    m_yaw += m_yaw_velocity;
    m_yaw_velocity += (0.012f - m_yaw_velocity) * 0.06f;
    constexpr float full_rotation = 6.28318530717958647692f;

    if (m_yaw > full_rotation)
    {
        m_yaw -= full_rotation;
    }

    m_pitch += 0.0072f;

    if (m_pitch > full_rotation)
    {
        m_pitch -= full_rotation;
    }

    m_pulse_phase += 0.00277777777777777778f;

    if (m_pulse_phase >= 1.0f)
    {
        m_pulse_phase -= 1.0f;
    }

    if (m_screen == OsdScreen::MemoryCards || m_screen == OsdScreen::SaveDetails)
    {
        const int zoom_direction = static_cast<int>(m_gamepad.IsDown(Button::R2))
                                 - static_cast<int>(m_gamepad.IsDown(Button::L2));
        m_memory_cards.UpdatePreview(m_yaw, m_gamepad.GetX(Stick::Right),
                                     m_gamepad.GetY(Stick::Right), zoom_direction);
    }

    m_memory_cards.AdvanceAnimation();
}

static void DrawMenu(const gs_display_config& display, const Font& font,
              u32 selection, float menu_position,
              ee_cdvd_media_state media_state, float opacity = 1.0f)
{
    constexpr StringView no_disc{"No Disc"};
    constexpr StringView reading{"Reading..."};
    constexpr StringView boot_disc{"Boot Disc"};
    constexpr StringView memory_cards{"Memory Cards"};
    constexpr StringView settings{"Settings"};
    StringView disc_entry;

    switch (media_state)
    {
    case EE_CDVD_MEDIA_READY:
        disc_entry = boot_disc;
        break;
    case EE_CDVD_MEDIA_DETECTING:
        disc_entry = reading;
        break;
    default:
        disc_entry = no_disc;
        break;
    }

    const StringView entries[] =
    {
        disc_entry,
        memory_cards,
        settings,
    };

    const Color selected =
    {
        .m_red = 0xff,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = static_cast<u8>(0x80 * opacity),
    };

    constexpr u32 entry_count = ARRAY_SIZE(entries);

    for (u32 index = 0; index < entry_count; ++index)
    {
        const float ring_position = static_cast<float>(index)
                                 - menu_position;
        float distance;

        if (ring_position < 0.0f)
        {
            distance = -ring_position;
        }
        else
        {
            distance = ring_position;
        }

        const float visibility = OsdRingVisibility(distance);

        const u16 x = static_cast<u16>(osd_ring_left + OsdRingOffset(distance));
        const u16 y = static_cast<u16>(220.0f + ring_position * 42.0f);

        if (y >= display.height)
        {
            continue;
        }

        const Color normal =
        {
            .m_red = 0x78,
            .m_green = 0x78,
            .m_blue = 0x78,
            .m_alpha = static_cast<u8>(0x60 * visibility * opacity),
        };

        const Color disabled =
        {
            .m_red = 0x38,
            .m_green = 0x38,
            .m_blue = 0x38,
            .m_alpha = static_cast<u8>(0x40 * visibility * opacity),
        };

        const bool enabled = index != 0
                          || media_state == EE_CDVD_MEDIA_READY;
        Color entry_color;

        if (enabled)
        {
            entry_color = normal;
        }
        else
        {
            entry_color = disabled;
        }

        DrawRingEntry(display, font, entries[index], x, y,
                      enabled && index == selection,
                      selected, entry_color);
    }
}

static void DrawBootStatus(const gs_display_config& display, const Font& font,
                    OsdScreen state)
{
    constexpr StringView reading{"Reading disc..."};
    constexpr StringView loading{"Loading program..."};
    constexpr StringView read_failed{"Unable to read disc"};
    constexpr StringView invalid{"Invalid SYSTEM.CNF"};
    constexpr StringView load_failed{"Unable to load program"};
    StringView status;

    switch (state)
    {
    case OsdScreen::ReadingDisc:
        status = reading;
        break;
    case OsdScreen::LoadingProgram:
        status = loading;
        break;
    case OsdScreen::InvalidConfiguration:
        status = invalid;
        break;
    case OsdScreen::LoadFailed:
        status = load_failed;
        break;
    default:
        status = read_failed;
        break;
    }

    const Color color =
    {
        .m_red = 0xff,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = 0x80,
    };

    DrawCenteredText(display, font, status, 200, 220, color);
}

void OsdUi::DrawMemoryCardTransition() const
{
    const u32 frame = m_card_transition_frame;
    const float icon_visibility = OsdSmoothStep(static_cast<float>(frame) / card_transition_frames);
    m_memory_cards.DrawScene(m_yaw, m_pitch, m_pulse_phase, icon_visibility);

    if (frame < menu_fade_frames)
    {
        const float opacity = 1.0f - OsdSmoothStep(static_cast<float>(frame) / menu_fade_frames);
        const Font font = UploadOsdFont(m_pulse_phase, opacity);
        DrawMenu(g_renderer->Display(), font, m_selection, m_menu_position,
                 m_cdvd.GetMediaState(), opacity);
    }
    else if (frame > menu_fade_frames)
    {
        const float opacity = OsdSmoothStep(
            static_cast<float>(frame - menu_fade_frames) / (card_transition_frames - menu_fade_frames));
        m_memory_cards.DrawTitles(m_pulse_phase, opacity);
    }
}

void OsdUi::DrawConnections(const Font& font) const
{
    const bool pads[2] = { m_gamepad.IsConnected(0), m_gamepad.IsConnected(1) };
    const bool cards[2] = { m_memory_cards.IsCardPresent(0), m_memory_cards.IsCardPresent(1) };
    DrawConnectionIndicator(g_renderer->Display(), font, pads, cards);
}

void OsdUi::DrawSaveDetails() const
{
    const auto& display = g_renderer->Display();
    const float opacity = OsdSmoothStep(static_cast<float>(m_overlay_frame) / overlay_frames);

    if (m_screen == OsdScreen::ConfirmSaveDelete)
    {
        constexpr Color shade =
        {
            .m_red = 8,
            .m_green = 11,
            .m_blue = 18,
            .m_alpha = 0x80,
        };

        DrawSprite(display, 0, 0, display.width, display.height, shade, false);
        SaveDetailsView view = SaveDetailsView::ConfirmDelete;

        if (m_delete_unavailable)
        {
            view = SaveDetailsView::DeleteUnavailable;
        }

        m_memory_cards.DrawDetails(m_pulse_phase, 1.0f, false, view, m_delete_selected);
        return;
    }

    m_memory_cards.DrawScene(m_yaw, m_pitch, m_pulse_phase, 1.0f);

    if (opacity < 1.0f)
    {
        m_memory_cards.DrawTitles(m_pulse_phase, 1.0f - opacity);
    }

    if (opacity > 0.0f)
    {
        SetAlphaBlending();

        const Color dim =
        {
            .m_red = 0,
            .m_green = 0,
            .m_blue = 0,
            .m_alpha = static_cast<u8>(0x62 * opacity),
        };

        DrawSprite(display, 0, 0, display.width, display.height, dim, true);
        m_memory_cards.DrawDetails(m_pulse_phase, opacity, m_save_size_pending,
                                   SaveDetailsView::Details, false);
    }
}

void OsdUi::DrawSettings() const
{
    const auto& display = g_renderer->Display();
    const float opacity = OsdSmoothStep(static_cast<float>(m_overlay_frame) / overlay_frames);
    const Font font = UploadOsdFont(m_pulse_phase);
    const float ring_opacity = 1.0f - opacity;

    for (u32 index = 0; index <= system_info_entry && ring_opacity > 0.0f; ++index)
    {
        const float offset = static_cast<float>(index) - m_settings_position;
        float distance = offset;

        if (offset < 0)
        {
            distance = -offset;
        }

        const u16 x = static_cast<u16>(osd_ring_left + OsdRingOffset(distance));
        const u16 y = static_cast<u16>(220.0f + offset * 36.0f);

        const Color selected =
        {
            .m_red = 0xff,
            .m_green = 0xff,
            .m_blue = 0xff,
            .m_alpha = static_cast<u8>(0x80 * ring_opacity),
        };

        const float visibility = OsdRingVisibility(distance);

        const Color normal =
        {
            .m_red = 0x78,
            .m_green = 0x78,
            .m_blue = 0x78,
            .m_alpha = static_cast<u8>(0x60 * visibility * ring_opacity),
        };

        DrawRingEntry(display, font, SettingName(index), x, y,
                      index == m_setting, selected, normal, selected.m_alpha);
    }

    if (m_notice_frames > 0 && ring_opacity > 0.0f)
    {
        const Color notice =
        {
            .m_red = 0xff,
            .m_green = 0xff,
            .m_blue = 0xff,
            .m_alpha = static_cast<u8>(0x68 * ring_opacity),
        };

        DrawCenteredText(display, font, "Could not save settings", 190, 392, notice);
    }

    if (opacity <= 0.0f)
    {
        return;
    }

    SetAlphaBlending();

    const Color dim =
    {
        .m_red = 0,
        .m_green = 0,
        .m_blue = 0,
        .m_alpha = static_cast<u8>(0x62 * opacity),
    };

    DrawSprite(display, 0, 0, display.width, display.height, dim, true);

    if (m_screen == OsdScreen::SystemInfo)
    {
        DrawSystemInfo(font, opacity);
        return;
    }

    const Color header =
    {
        .m_red = 0xff,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = static_cast<u8>(0x80 * opacity),
    };

    const StringView title = SettingName(m_setting);
    FontDrawText(&display, &font, title.Data(), title.Size(), osd_ring_left, 100, header);

    // Choices beyond the nearest few fade out so they stay clear of the title.
    constexpr float visible_distance = 2.5f;
    char auto_name[32];

    for (u32 index = 0; index < ChoiceCount(); ++index)
    {
        const float offset = static_cast<float>(index) - m_choice_position;
        const float distance = offset < 0 ? -offset : offset;
        float fade = visible_distance + 0.5f - distance;

        if (fade <= 0.0f)
        {
            continue;
        }

        if (fade > 1.0f)
        {
            fade = 1.0f;
        }

        const u16 x = static_cast<u16>(osd_ring_left + OsdRingOffset(distance));
        const u16 y = static_cast<u16>(220.0f + offset * 36.0f);

        const Color normal =
        {
            .m_red = 0xa0,
            .m_green = 0xa0,
            .m_blue = 0xa0,
            .m_alpha = static_cast<u8>(0x70 * OsdRingVisibility(distance) * fade * opacity),
        };

        DrawRingEntry(display, font, ChoiceName(index, auto_name, sizeof(auto_name)), x, y,
                      index == m_choice, header, normal, header.m_alpha);
    }

    const Color description =
    {
        .m_red = 0xa0,
        .m_green = 0xa0,
        .m_blue = 0xa0,
        .m_alpha = static_cast<u8>(0x78 * opacity),
    };

    for (u32 line = 0; line < ARRAY_SIZE(setting_descriptions[m_setting]); ++line)
    {
        const StringView text = setting_descriptions[m_setting][line];
        FontDrawText(&display, &font, text.Data(), text.Size(), osd_ring_left, 360 + line * 28,
                     description);
    }
}

u32 OsdUi::ChoiceCount() const
{
    if (m_setting == game_language_entry)
    {
        return 1 + OSD_LANGUAGE_COUNT;
    }

    return 2;
}

StringView OsdUi::ChoiceName(u32 index, char* buffer, usize capacity) const
{
    if (m_setting == game_aspect_entry)
    {
        return aspect_names[index];
    }

    if (m_setting != game_language_entry)
    {
        return index == 0 ? StringView{"Off"} : StringView{"On"};
    }

    if (index > 0)
    {
        return GameLanguageName(static_cast<GameLanguage>(index - 1));
    }

    // Auto shows the language it resolves to.
    const StringView parts[] =
    {
        "Auto (",
        GameLanguageName(ResolveGameLanguage(OSD_LANGUAGE_AUTO, m_system_info.m_region_code)),
        ")",
    };

    usize size = 0;

    for (const auto& part : parts)
    {
        for (usize offset = 0; offset < part.Size() && size + 1 < capacity; ++offset)
        {
            buffer[size++] = part.Data()[offset];
        }
    }

    buffer[size] = '\0';
    return StringView{ buffer, size };
}

void OsdUi::DrawSystemInfo(const Font& font, float opacity) const
{
    const auto& display = g_renderer->Display();

    const Color header =
    {
        .m_red = 0xff,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = static_cast<u8>(0x80 * opacity),
    };

    const Color normal =
    {
        .m_red = 0xa0,
        .m_green = 0xa0,
        .m_blue = 0xa0,
        .m_alpha = static_cast<u8>(0x78 * opacity),
    };

    constexpr u16 value_offset = 136;
    constexpr u16 row_spacing = 28;
    constexpr u16 title_y = 70;
    constexpr u16 first_row = title_y + 54;
    constexpr u16 licence_row = title_y + 244;
    constexpr u16 hint_y = title_y + 312;

    const StringView rows[][2] =
    {
        { "Version", StringView{ m_system_info.m_version } },
        { "Region", StringView{ m_system_info.m_region } },
        { "Type", StringView{ m_system_info.m_type } },
        { "Build Date", StringView{ m_system_info.m_date } },
        { "Revision", TEALBIOS_BUILD_REVISION },
        { "Video", "640x480 progressive" },
    };

    constexpr StringView licences[] =
    {
        "TealBios is released under MIT-0.",
        "Zen Maru Gothic font: SIL Open Font License 1.1",
    };

    // The block is centred on its widest line.
    u32 block_width = 0;

    for (const auto& row : rows)
    {
        const u32 width = value_offset + FontMeasureText(&font, row[1].Data(), row[1].Size());

        if (width > block_width)
        {
            block_width = width;
        }
    }

    for (const auto& licence : licences)
    {
        const u32 width = FontMeasureText(&font, licence.Data(), licence.Size());

        if (width > block_width)
        {
            block_width = width;
        }
    }

    const u16 label_x = block_width < display.width ? (display.width - block_width) / 2 : 0;
    const u16 value_x = label_x + value_offset;

    DrawCenteredText(display, font, "System Info", display.width / 2, title_y, header);

    for (u32 index = 0; index < ARRAY_SIZE(rows); ++index)
    {
        const u16 y = first_row + index * row_spacing;
        FontDrawText(&display, &font, rows[index][0].Data(), rows[index][0].Size(), label_x, y,
                     normal);
        FontDrawText(&display, &font, rows[index][1].Data(), rows[index][1].Size(), value_x, y,
                     header);
    }

    for (u32 index = 0; index < ARRAY_SIZE(licences); ++index)
    {
        FontDrawText(&display, &font, licences[index].Data(), licences[index].Size(), label_x,
                     licence_row + index * row_spacing, normal);
    }

    constexpr StringView hint{"\uF001 Back"};
    FontDrawText(&display, &font, hint.Data(), hint.Size(), label_x, hint_y, normal);
}

void OsdUi::Draw() const
{
    switch (m_screen)
    {
    case OsdScreen::OpeningMemoryCards:
    case OsdScreen::ClosingMemoryCards:
        DrawMemoryCardTransition();
        DrawConnections(UploadOsdFont(m_pulse_phase));
        return;
    case OsdScreen::MemoryCards:
        m_memory_cards.Draw(m_yaw, m_pitch, m_pulse_phase);
        DrawConnections(UploadOsdFont(m_pulse_phase));
        return;
    case OsdScreen::SaveDetails:
    case OsdScreen::ConfirmSaveDelete:
        DrawSaveDetails();
        return;
    default:
        break;
    }

    const auto& display = g_renderer->Display();
    DrawOsdBackdrop(display, m_yaw, m_pitch, OsdBobOffset(m_pulse_phase));

    if (m_screen == OsdScreen::Settings || m_screen == OsdScreen::SettingChoice
        || m_screen == OsdScreen::SystemInfo)
    {
        DrawSettings();
        return;
    }

    const Font font = UploadOsdFont(m_pulse_phase);

    if (m_screen == OsdScreen::MainMenu)
    {
        DrawMenu(display, font, m_selection, m_menu_position, m_cdvd.GetMediaState());
        DrawConnections(font);
    }
    else
    {
        DrawBootStatus(display, font, m_screen);
    }
}

void OsdUi::DrawEntrance(float cube_opacity, float text_opacity) const
{
    const auto& display = g_renderer->Display();
    DrawOsdCube(display, m_yaw, m_pitch, OsdBobOffset(m_pulse_phase), 1.0f, cube_opacity);

    if (text_opacity > 0.0f)
    {
        const Font font = UploadOsdFont(m_pulse_phase, text_opacity);
        DrawMenu(display, font, m_selection, m_menu_position, m_cdvd.GetMediaState(), text_opacity);
    }
}

void OsdUi::BootProgram()
{
    if (!m_intro_audio.Stop(m_sif))
    {
        log_error("Unable to stop startup audio before boot");
        m_screen = OsdScreen::LoadFailed;
        return;
    }

    const bool pad_stopped = m_gamepad.Stop(m_sif);
    const bool disc_stopped = m_cdvd.Stop(m_sif);

    if (pad_stopped && disc_stopped)
    {
        ApplyGameConfig(ResolveGameLanguage(LanguageSetting(m_options),
                                            m_system_info.m_region_code),
                        AspectSetting(m_options));
        m_disc_boot.Execute();
    }
    else
    {
        log_error("Unable to stop OSD status DMA before boot");
    }

    m_gamepad.Initialize(m_sif, m_loadfile, m_loadfile_buffer);
    m_cdvd.Initialize(m_sif, m_loadfile, m_loadfile_buffer);
    m_screen = OsdScreen::LoadFailed;
}
