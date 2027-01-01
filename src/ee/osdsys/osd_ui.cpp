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
#include <ee/osdsys/accent.hpp>
#include <ee/osdsys/accessibility.hpp>
#include <ee/osdsys/draw.hpp>
#include <ee/osdsys/game_config.hpp>
#include <ee/osdsys/osd_scene.hpp>
#include <ee/osdsys/renderer.hpp>
#include <ee/osdsys/ui_text.hpp>

static constexpr u32 overlay_frames = 12;
// Before a disc boots, the cube glides to the centre and brightens, lingers,
// then the screen fades to black. Black stays on screen while OSDSYS shuts
// down and the game loads, matching the display reset that follows.
static constexpr u32 launch_glide_frames = 54;
static constexpr u32 launch_fade_frames = 30;
// OSDMC stops while the launch plays. The linger lasts at least
// launch_linger_frames and holds until OSDMC is idle, for up to
// launch_stop_frames more; after that the boot goes ahead and fails.
static constexpr u32 launch_linger_frames = 36;
static constexpr u32 launch_stop_frames = 180;
static constexpr u32 launch_linger_limit = launch_glide_frames + launch_linger_frames + launch_stop_frames;
// A failed launch fades up on the centred cube, its glow sinking below
// normal. Back glides the cube home and brings the menu back.
static constexpr u32 failure_fade_frames = 30;
static constexpr u32 failure_glow_frames = 45;
static constexpr u32 failure_message_delay = 15;
static constexpr float failure_glow = 0.6f;
static constexpr u32 return_frames = 54;
static constexpr float launch_glow = 2.2f;
// Frames at 60 Hz: 7 s before the startup screen boots on its own, and 0.5 s
// of no disc before it gives up waiting.
static constexpr u32 startup_timeout_frames = 420;
static constexpr u32 no_disc_frames_limit = 30;
// Raw stick offsets from center. GetY divides up by 128 and down by 127, so
// each threshold lands on an exact raw value.
static constexpr f32 stick_release_offset = 16.0f;
static constexpr f32 stick_press_offset = 48.0f;
enum class SettingId : u8
{
    AutoBoot,
    PlayIntro,
    Audio,
    AmbientSound,
    MenuEffects,
    AccentColor,
    ButtonPrompts,
    Accessibility,
    GameSettings,
    SystemInfo,
    Language,
    Aspect,
    TimeFormat,
    DateFormat,
    TimeZone,
    DaylightSaving,
    ReducedMotion,
    HighContrast,
};

static constexpr TextKey setting_names[] =
{
    "SETTING_AUTO_BOOT", "SETTING_PLAY_INTRO", "SETTING_AUDIO", "SETTING_AMBIENT_SOUND",
    "SETTING_MENU_EFFECTS", "SETTING_ACCENT_COLOR", "SETTING_BUTTON_PROMPTS",
    "SETTING_ACCESSIBILITY", "SETTING_GAME_SETTINGS", "SETTING_SYSTEM_INFO", "SETTING_LANGUAGE",
    "SETTING_ASPECT", "SETTING_TIME_FORMAT", "SETTING_DATE_FORMAT", "SETTING_TIME_ZONE",
    "SETTING_DAYLIGHT_SAVING", "SETTING_REDUCED_MOTION", "SETTING_HIGH_CONTRAST",
};
static_assert(ARRAY_SIZE(setting_names) == static_cast<u32>(SettingId::HighContrast) + 1);

// Shown under the ring and the choices: up to two lines, split by '\n'.
static constexpr TextKey setting_descriptions[] =
{
    "DESCRIPTION_AUTO_BOOT", "DESCRIPTION_PLAY_INTRO", "DESCRIPTION_AUDIO",
    "DESCRIPTION_AMBIENT_SOUND", "DESCRIPTION_MENU_EFFECTS", "DESCRIPTION_ACCENT_COLOR",
    "DESCRIPTION_BUTTON_PROMPTS", "DESCRIPTION_ACCESSIBILITY", "DESCRIPTION_GAME_SETTINGS",
    "DESCRIPTION_SYSTEM_INFO", "DESCRIPTION_LANGUAGE", "DESCRIPTION_ASPECT",
    "DESCRIPTION_TIME_FORMAT", "DESCRIPTION_DATE_FORMAT", "DESCRIPTION_TIME_ZONE",
    "DESCRIPTION_DAYLIGHT_SAVING", "DESCRIPTION_REDUCED_MOTION", "DESCRIPTION_HIGH_CONTRAST",
};
static_assert(ARRAY_SIZE(setting_descriptions) == static_cast<u32>(SettingId::HighContrast) + 1);

// Language comes first, so it can be found without reading the menu.
static constexpr SettingId main_settings[] =
{
    SettingId::Language, SettingId::AutoBoot, SettingId::PlayIntro, SettingId::Audio,
    SettingId::AccentColor, SettingId::ButtonPrompts, SettingId::Accessibility,
    SettingId::GameSettings, SettingId::SystemInfo,
};
static constexpr SettingId audio_settings[] =
{
    SettingId::AmbientSound, SettingId::MenuEffects,
};
static constexpr SettingId game_settings[] =
{
    SettingId::Aspect, SettingId::TimeFormat, SettingId::DateFormat, SettingId::TimeZone,
    SettingId::DaylightSaving,
};
static constexpr SettingId accessibility_settings[] =
{
    SettingId::ReducedMotion, SettingId::HighContrast,
};
// The cube's resting angle and glow phase under reduced motion. The phase
// puts the cube at the middle of its bob.
static constexpr float still_yaw = 0.6f;
static constexpr float still_pitch = 0.45f;
static constexpr float still_pulse_phase = 0.25f;
static constexpr float idle_yaw_velocity = 0.012f;
// Moving to another setting shrinks its icon away and grows the next in, by
// this much a frame each way.
static constexpr float settings_icon_swap_step = 0.125f;
static constexpr TextKey aspect_names[] =
{
    "ASPECT_STANDARD", "ASPECT_WIDESCREEN",
};
static_assert(ARRAY_SIZE(aspect_names) == 2);
// Brand names, the same in every language.
static constexpr StringView button_prompt_names[] = { "PlayStation", "Xbox" };
static_assert(ARRAY_SIZE(button_prompt_names) == OSD_BUTTONS_COUNT);

static StringView SettingName(SettingId id)
{
    return Tr(setting_names[static_cast<u32>(id)]);
}

// The settings of the submenu that entry opens.
static const SettingId* SubmenuSettings(SettingId entry, u32& count)
{
    switch (entry)
    {
    case SettingId::Audio:
        count = ARRAY_SIZE(audio_settings);
        return audio_settings;
    case SettingId::Accessibility:
        count = ARRAY_SIZE(accessibility_settings);
        return accessibility_settings;
    default:
        count = ARRAY_SIZE(game_settings);
        return game_settings;
    }
}

static bool IsSubmenu(SettingId id)
{
    switch (id)
    {
    case SettingId::Audio:
    case SettingId::Accessibility:
    case SettingId::GameSettings:
        return true;
    default:
        return false;
    }
}

// The OSDICONS icon shown in place of the cube while a main ring setting, or
// its submenu, is selected.
static StringView SettingIcon(SettingId id)
{
    switch (id)
    {
    case SettingId::AutoBoot:
        return "auto_boot";
    case SettingId::PlayIntro:
        return "play_intro";
    case SettingId::Audio:
        return "audio";
    case SettingId::AccentColor:
        return "accent_color";
    case SettingId::ButtonPrompts:
        return "button_prompts";
    case SettingId::Accessibility:
        return "accessibility";
    case SettingId::GameSettings:
        return "game_settings";
    case SettingId::SystemInfo:
        return "system_info";
    case SettingId::Language:
        return "language";
    default:
        return "";
    }
}

// The settings word flag a switch setting turns on, or 0 for other settings.
static u32 SettingFlag(SettingId id)
{
    switch (id)
    {
    case SettingId::AutoBoot:
        return OSD_SETTING_AUTO_BOOT;
    case SettingId::PlayIntro:
        return OSD_SETTING_PLAY_INTRO;
    case SettingId::AmbientSound:
        return OSD_SETTING_AMBIENT_SOUND;
    case SettingId::MenuEffects:
        return OSD_SETTING_MENU_EFFECTS;
    case SettingId::DaylightSaving:
        return OSD_SETTING_DAYLIGHT_SAVING;
    case SettingId::ReducedMotion:
        return OSD_SETTING_REDUCED_MOTION;
    case SettingId::HighContrast:
        return OSD_SETTING_HIGH_CONTRAST;
    default:
        return 0;
    }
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
    ApplyUiLanguage();
}

// The menus follow the Language setting: Japanese, or English for the
// languages not translated yet. Japanese menus confirm with circle and go
// back with cross, as Japanese consoles do.
void OsdUi::ApplyUiLanguage()
{
    const GameConfig game = ResolveGameConfig(m_options, m_system_info.m_region_code);
    const bool japanese = game.m_language == GameLanguage::Japanese;
    UiLanguage language = UiLanguage::English;

    if (japanese)
    {
        language = UiLanguage::Japanese;
    }

    SetUiLanguage(language);
    m_confirm_circle = japanese;
    g_renderer->SetConfirmButton(m_confirm_circle);
}

Button OsdUi::ConfirmButton() const
{
    if (m_confirm_circle)
    {
        return Button::Circle;
    }

    return Button::Cross;
}

Button OsdUi::BackButton() const
{
    if (m_confirm_circle)
    {
        return Button::Cross;
    }

    return Button::Circle;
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
        if (m_gamepad.WasPressed(BackButton()))
        {
            Back();
            m_screen = OsdScreen::ClosingMemoryCards;
        }
        else if (++m_card_transition_frame == osd_submenu_frames)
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
    case OsdScreen::SaveAction:
        UpdateSaveAction(navigate_up, navigate_down);
        break;
    case OsdScreen::Settings:
    case OsdScreen::SettingChoice:
    case OsdScreen::SystemInfo:
        UpdateSettings(navigate_up, navigate_down);
        break;
    case OsdScreen::ReadingDisc:
        if (m_launch_frame < launch_linger_limit)
        {
            ++m_launch_frame;
        }

        if (m_launch_fade_frame != 0 && m_launch_fade_frame < launch_fade_frames)
        {
            ++m_launch_fade_frame;
        }

        break;
    case OsdScreen::LoadingProgram:
        break;
    case OsdScreen::InvalidConfiguration:
    case OsdScreen::LoadFailed:
        if (m_failure_frame < failure_glow_frames)
        {
            ++m_failure_frame;
        }

        if (m_gamepad.WasPressed(BackButton()))
        {
            Back();
            m_return_frame = 0;
            m_screen = OsdScreen::ReturningToMenu;
        }

        break;
    case OsdScreen::ReturningToMenu:
        if (++m_return_frame >= return_frames)
        {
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
        m_menu_position = OsdApproach(m_menu_position, static_cast<float>(m_selection), 0.14f);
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
        const bool pressed = m_gamepad.IsDown(BackButton()) || m_gamepad.WasPressed(ConfirmButton());
        const bool timed_out = m_startup_frames >= startup_timeout_frames;
        const bool unbootable = m_no_disc_frames >= no_disc_frames_limit
            || m_cdvd.GetMediaState() == EE_CDVD_MEDIA_UNSUPPORTED
            || m_disc_check == DiscCheck::Invalid;

        if (navigated || pressed || timed_out || unbootable)
        {
            m_auto_boot_pending = false;
        }
        else if (DiscBootable())
        {
            m_auto_boot_pending = false;
            m_selection = 0;
            StartLaunch();
            return;
        }
    }

    if (navigate_up && m_selection > 0)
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

    if (!m_gamepad.WasPressed(ConfirmButton()))
    {
        return;
    }

    switch (m_selection)
    {
    case 0:
        if (!DiscBootable())
        {
            Back();
            break;
        }

        Confirm();
        StartLaunch();
        break;
    case 1:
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
        m_in_submenu = false;
        m_submenu_frame = 0;
        m_settings_frame = 0;
        m_settings_closing = false;
        m_icon_setting = 0;
        m_icon_swap = 1.0f;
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

    const bool previous_slot = m_gamepad.WasPressed(Button::L1);
    const bool next_slot = m_gamepad.WasPressed(Button::R1);

    const int slot_direction = static_cast<int>(next_slot) - static_cast<int>(previous_slot);

    if (slot_direction != 0 && m_memory_cards.SwitchSlot(slot_direction))
    {
        m_move_sound = true;
        m_yaw_velocity += slot_direction * 0.10f;
    }

    if (m_gamepad.WasPressed(BackButton()))
    {
        Back();
        m_screen = OsdScreen::ClosingMemoryCards;
    }
    else if (m_gamepad.WasPressed(ConfirmButton()) && m_memory_cards.HasSaves())
    {
        Confirm();
        m_overlay_frame = 0;
        m_overlay_closing = false;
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

    if (m_gamepad.WasPressed(BackButton()))
    {
        Back();
        m_overlay_closing = true;
        return;
    }

    if (m_overlay_frame == overlay_frames && m_gamepad.WasPressed(Button::Square))
    {
        StartSaveAction(SaveAction::Delete);
    }
    else if (m_overlay_frame == overlay_frames && m_gamepad.WasPressed(Button::Triangle))
    {
        StartSaveAction(SaveAction::Copy);
    }

    if (m_overlay_frame < overlay_frames)
    {
        ++m_overlay_frame;
    }
}

void OsdUi::StartSaveAction(SaveAction action)
{
    Confirm();
    m_save_action = action;
    m_action_view = SaveDetailsView::Confirm;
    m_action_selected = false;
    m_screen = OsdScreen::SaveAction;
}

void OsdUi::UpdateSaveAction(bool navigate_up, bool navigate_down)
{
    switch (m_action_view)
    {
    case SaveDetailsView::Confirm:
        if (m_gamepad.WasPressed(BackButton()))
        {
            Back();
            m_screen = OsdScreen::SaveDetails;
        }
        else if (m_gamepad.WasPressed(ConfirmButton()) && !navigate_up && !navigate_down)
        {
            if (m_action_selected && m_memory_cards.StartAction(m_save_action))
            {
                Confirm();
                m_action_view = SaveDetailsView::Working;
            }
            else
            {
                Back();
                m_screen = OsdScreen::SaveDetails;
            }
        }
        else if (navigate_up != navigate_down && m_action_selected != navigate_down)
        {
            m_action_selected = navigate_down;
            m_move_sound = true;
        }

        break;
    case SaveDetailsView::Working:
        if (m_memory_cards.ActionState() != SaveActionState::Working)
        {
            m_action_view = SaveDetailsView::Result;
        }

        break;
    default:
        if (m_gamepad.WasPressed(ConfirmButton()) || m_gamepad.WasPressed(BackButton()))
        {
            const bool deleted = m_save_action == SaveAction::Delete
                && m_memory_cards.ActionState() == SaveActionState::Succeeded;
            Confirm();
            m_memory_cards.ClearAction();
            m_screen = OsdScreen::SaveDetails;

            // The deleted save is gone, so go back to the list.
            if (deleted)
            {
                m_screen = OsdScreen::MemoryCards;
            }
        }

        break;
    }
}

SettingId OsdUi::ActiveSetting() const
{
    if (m_in_submenu)
    {
        u32 count;
        return SubmenuSettings(m_submenu, count)[m_submenu_setting];
    }

    return main_settings[m_setting];
}

void OsdUi::AdvanceSettingsIcon()
{
    if (m_icon_setting == m_setting)
    {
        m_icon_swap += settings_icon_swap_step;

        if (m_icon_swap > 1.0f)
        {
            m_icon_swap = 1.0f;
        }

        return;
    }

    m_icon_swap -= settings_icon_swap_step;

    if (m_icon_swap <= 0.0f)
    {
        m_icon_swap = 0.0f;
        m_icon_setting = m_setting;
    }
}

void OsdUi::UpdateSettings(bool navigate_up, bool navigate_down)
{
    m_settings_position = OsdApproach(m_settings_position, static_cast<float>(m_setting), 0.2f);
    m_submenu_position =
        OsdApproach(m_submenu_position, static_cast<float>(m_submenu_setting), 0.2f);
    AdvanceSettingsIcon();

    // Entering from the main menu, or leaving back to it.
    if (m_settings_closing)
    {
        if (m_settings_frame == 0 || --m_settings_frame == 0)
        {
            m_screen = OsdScreen::MainMenu;
        }

        return;
    }

    if (m_settings_frame < osd_submenu_frames)
    {
        ++m_settings_frame;
    }

    if (m_in_submenu && m_submenu_frame < osd_submenu_frames)
    {
        ++m_submenu_frame;
    }
    else if (!m_in_submenu && m_submenu_frame > 0)
    {
        --m_submenu_frame;
    }

    if (m_notice_frames > 0)
    {
        --m_notice_frames;
    }

    if (m_screen == OsdScreen::Settings)
    {
        u32* selection = &m_setting;
        u32 count = ARRAY_SIZE(main_settings);

        if (m_in_submenu)
        {
            selection = &m_submenu_setting;
            SubmenuSettings(m_submenu, count);
        }

        if (m_gamepad.WasPressed(BackButton()))
        {
            Back();

            if (m_in_submenu)
            {
                m_in_submenu = false;
            }
            else
            {
                m_settings_closing = true;
            }

            return;
        }

        if (navigate_up && *selection > 0)
        {
            --*selection;
            m_move_sound = true;
            m_yaw_velocity -= 0.10f;
        }

        if (navigate_down && *selection + 1 < count)
        {
            ++*selection;
            m_move_sound = true;
            m_yaw_velocity += 0.10f;
        }

        if (m_gamepad.WasPressed(ConfirmButton()))
        {
            Confirm();
            const SettingId setting = ActiveSetting();

            if (IsSubmenu(setting))
            {
                m_in_submenu = true;
                m_submenu = setting;
                m_submenu_setting = 0;
                m_submenu_position = 0.0f;
                return;
            }

            m_overlay_closing = false;
            m_overlay_frame = 0;

            if (setting == SettingId::SystemInfo)
            {
                m_screen = OsdScreen::SystemInfo;
                return;
            }

            m_choice = CurrentChoice();
            m_choice_position = static_cast<float>(m_choice);
            m_screen = OsdScreen::SettingChoice;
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

    m_choice_position = OsdApproach(m_choice_position, static_cast<float>(m_choice), 0.2f);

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

    // The accent, button prompts and accessibility options preview as you
    // move through them.
    const bool accent = ActiveSetting() == SettingId::AccentColor;
    const bool prompts = ActiveSetting() == SettingId::ButtonPrompts;
    const bool accessibility = ActiveSetting() == SettingId::ReducedMotion
        || ActiveSetting() == SettingId::HighContrast;

    if (accent)
    {
        SetOsdAccent(m_choice);
    }

    if (prompts)
    {
        g_renderer->SetButtonStyle(m_choice);
    }

    if (accessibility)
    {
        SetOsdAccessibility(OptionsWithChoice());
    }

    if (m_gamepad.WasPressed(BackButton()))
    {
        Back();
        m_overlay_closing = true;

        if (accent)
        {
            SetOsdAccent(osd_setting_get(m_options, OSD_SETTING_ACCENT_MASK,
                                         OSD_SETTING_ACCENT_SHIFT));
        }

        if (prompts)
        {
            g_renderer->SetButtonStyle(osd_setting_get(m_options, OSD_SETTING_BUTTONS_MASK,
                                                       OSD_SETTING_BUTTONS_SHIFT));
        }

        if (accessibility)
        {
            SetOsdAccessibility(m_options);
        }
    }
    else if (m_gamepad.WasPressed(ConfirmButton()))
    {
        const u32 options = OptionsWithChoice();

        if (options != m_options)
        {
            m_options = options;
            ApplyUiLanguage();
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

u32 OsdUi::CurrentChoice() const
{
    const GameConfig game = ResolveGameConfig(m_options, m_system_info.m_region_code);

    switch (ActiveSetting())
    {
    case SettingId::Language:
    {
        const u32 language = osd_setting_get(m_options, OSD_SETTING_LANGUAGE_MASK,
                                             OSD_SETTING_LANGUAGE_SHIFT);
        // Choice 0 is Auto.
        if (language < OSD_LANGUAGE_COUNT)
        {
            return language + 1;
        }

        return 0;
    }
    case SettingId::Aspect:
        return game.m_aspect == OSD_ASPECT_WIDESCREEN;
    case SettingId::TimeFormat:
        return game.m_time_format;
    case SettingId::DateFormat:
        return game.m_date_format;
    case SettingId::TimeZone:
        return TimeZoneIndex(game.m_time_zone);
    case SettingId::AccentColor:
        return osd_setting_get(m_options, OSD_SETTING_ACCENT_MASK, OSD_SETTING_ACCENT_SHIFT);
    case SettingId::ButtonPrompts:
        return osd_setting_get(m_options, OSD_SETTING_BUTTONS_MASK, OSD_SETTING_BUTTONS_SHIFT);
    default:
        return (m_options & SettingFlag(ActiveSetting())) != 0;
    }
}

u32 OsdUi::OptionsWithChoice() const
{
    switch (ActiveSetting())
    {
    case SettingId::Language:
    {
        // Choice 0 is Auto.
        u32 language = OSD_LANGUAGE_AUTO;

        if (m_choice != 0)
        {
            language = m_choice - 1;
        }

        return osd_setting_set(m_options, OSD_SETTING_LANGUAGE_MASK, OSD_SETTING_LANGUAGE_SHIFT,
                               language);
    }
    case SettingId::Aspect:
    {
        u32 aspect = OSD_ASPECT_STANDARD;

        if (m_choice != 0)
        {
            aspect = OSD_ASPECT_WIDESCREEN;
        }

        return osd_setting_set(m_options, OSD_SETTING_ASPECT_MASK, OSD_SETTING_ASPECT_SHIFT,
                               aspect);
    }
    case SettingId::TimeFormat:
        return osd_setting_set(m_options, OSD_SETTING_TIME_FORMAT_MASK,
                               OSD_SETTING_TIME_FORMAT_SHIFT, m_choice);
    case SettingId::DateFormat:
        return osd_setting_set(m_options, OSD_SETTING_DATE_FORMAT_MASK,
                               OSD_SETTING_DATE_FORMAT_SHIFT, m_choice);
    case SettingId::TimeZone:
        return osd_setting_set(m_options, OSD_SETTING_TIME_ZONE_MASK, OSD_SETTING_TIME_ZONE_SHIFT,
                               TimeZoneAt(m_choice));
    case SettingId::AccentColor:
        return osd_setting_set(m_options, OSD_SETTING_ACCENT_MASK, OSD_SETTING_ACCENT_SHIFT,
                               m_choice);
    case SettingId::ButtonPrompts:
        return osd_setting_set(m_options, OSD_SETTING_BUTTONS_MASK, OSD_SETTING_BUTTONS_SHIFT,
                               m_choice);
    default:
    {
        const u32 flag = SettingFlag(ActiveSetting());

        if (m_choice != 0)
        {
            return m_options | flag;
        }

        return m_options & ~flag;
    }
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

    if (m_gamepad.WasPressed(BackButton()))
    {
        Back();
        m_overlay_closing = true;
    }
}

void OsdUi::AdvanceIntroAudio(u32 fade_frames)
{
    m_intro_audio.Advance(m_sif, true, fade_frames);
}

void OsdUi::AfterPresent(bool menu_audio)
{
    switch (m_screen)
    {
    case OsdScreen::ReadingDisc:
        m_intro_audio.UpdateAmbience(m_sif, false);

        if (!LaunchFinished())
        {
            break;
        }

        if (m_disc_check == DiscCheck::Bootable || m_disc_boot.ReadBootPath())
        {
            m_screen = OsdScreen::LoadingProgram;
            log_info("BOOT2 path: %s", m_disc_boot.BootPath());
        }
        else
        {
            FailLaunch(OsdScreen::InvalidConfiguration);
            log_error("unable to read BOOT2 path");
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
    case OsdScreen::SaveAction:
    case OsdScreen::Settings:
    case OsdScreen::SettingChoice:
    case OsdScreen::SystemInfo:
        if (menu_audio)
        {
            m_intro_audio.UpdateAmbience(m_sif, (m_options & OSD_SETTING_AMBIENT_SOUND) != 0);
        }

        m_cdvd.Update(m_sif, true);
        CheckDisc();

        break;
    case OsdScreen::InvalidConfiguration:
    case OsdScreen::LoadFailed:
    case OsdScreen::ReturningToMenu:
        break;
    }

    AdvanceCube();

    if (m_screen == OsdScreen::MemoryCards || m_screen == OsdScreen::SaveDetails)
    {
        const int zoom_direction = static_cast<int>(m_gamepad.IsDown(Button::R2))
                                 - static_cast<int>(m_gamepad.IsDown(Button::L2));
        m_memory_cards.UpdatePreview(m_yaw, m_gamepad.GetX(Stick::Right),
                                     m_gamepad.GetY(Stick::Right), zoom_direction);
    }

    m_memory_cards.AdvanceAnimation();
}

void OsdUi::AdvanceCube()
{
    if (OsdReducedMotion())
    {
        m_yaw = still_yaw;
        m_pitch = still_pitch;
        m_pulse_phase = still_pulse_phase;
        m_yaw_velocity = idle_yaw_velocity;
        return;
    }

    m_yaw += m_yaw_velocity;
    m_yaw_velocity += (idle_yaw_velocity - m_yaw_velocity) * 0.06f;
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
}

static void DrawMenu(const gs_display_config& display, const Font& font,
              u32 selection, float menu_position,
              const DiscEntry& disc, float opacity = 1.0f)
{
    const StringView entries[] =
    {
        disc.m_label,
        Tr("MEMORY_CARDS"),
        Tr("SETTINGS"),
    };

    const OsdRing ring
    {
        .m_display = display,
        .m_font = font,
        .m_count = ARRAY_SIZE(entries),
        .m_selection = selection,
        .m_position = menu_position,
        .m_opacity = opacity,
    };

    // A disc that cannot boot can still be selected to read why.
    DrawOsdRing(ring, [&](u32 index)
    {
        return OsdRingEntry{.m_first = entries[index], .m_enabled = index != 0 || disc.m_enabled};
    });

    if (selection == 0 && !disc.m_detail.IsEmpty())
    {
        const Color detail =
        {
            .m_red = 0xa0,
            .m_green = 0xa0,
            .m_blue = 0xa0,
            .m_alpha = static_cast<u8>(0x78 * opacity),
        };

        FontDrawText(&display, &font, disc.m_detail.Data(), disc.m_detail.Size(), osd_ring_left,
                     340, detail);
    }

    DrawHintBar(display, font, Tr("HINT_SELECT"), opacity);
}

void OsdUi::DrawMemoryCardTransition() const
{
    const u32 frame = m_card_transition_frame;
    const float icon_visibility = OsdSmoothStep(static_cast<float>(frame) / osd_submenu_frames);
    m_memory_cards.DrawScene(m_yaw, m_pitch, m_pulse_phase, icon_visibility);
    const OsdSubmenuFade fade = OsdSubmenuTransition(frame);

    if (fade.m_outer > 0.0f)
    {
        const Font font = UploadOsdFont(m_pulse_phase, fade.m_outer);
        DrawMenu(g_renderer->Display(), font, m_selection, m_menu_position,
                 MenuDiscEntry(), fade.m_outer);
    }

    if (fade.m_inner > 0.0f)
    {
        m_memory_cards.DrawTitles(m_pulse_phase, fade.m_inner, fade.m_shift);
    }
}

void OsdUi::DrawConnections(const Font& font, float opacity) const
{
    const bool pads[2] = { m_gamepad.IsConnected(0), m_gamepad.IsConnected(1) };
    const bool cards[2] = { m_memory_cards.IsCardPresent(0), m_memory_cards.IsCardPresent(1) };
    DrawConnectionIndicator(g_renderer->Display(), font, pads, cards, opacity);
}

// How far frame is through a step of length frames that starts at start,
// from 0 to 1.
static float StepProgress(u32 frame, u32 start, u32 length)
{
    if (frame <= start)
    {
        return 0.0f;
    }

    const float progress = static_cast<float>(frame - start) / static_cast<float>(length);

    if (progress > 1.0f)
    {
        return 1.0f;
    }

    return progress;
}

static void DrawDarkness(const gs_display_config& display, float darkness)
{
    if (darkness <= 0.0f)
    {
        return;
    }

    const Color black =
    {
        .m_red = 0,
        .m_green = 0,
        .m_blue = 0,
        .m_alpha = static_cast<u8>(0x80 * darkness),
    };

    SetAlphaBlending();
    DrawSprite(display, 0, 0, display.width, display.height, black, true);
}

static StringView LaunchFailureMessage(OsdScreen screen)
{
    if (screen == OsdScreen::InvalidConfiguration)
    {
        return Tr("NO_BOOT_PROGRAM");
    }

    return Tr("LAUNCH_FAILED");
}

// The message sits under the centred cube, with the Back hint.
static void DrawLaunchMessage(const gs_display_config& display, const Font& font, StringView message,
                              float opacity)
{
    const Color color =
    {
        .m_red = 0xff,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = static_cast<u8>(0x80 * opacity),
    };

    DrawCenteredText(display, font, message, display.width / 2, 340, color);
    DrawHintBar(display, font, Tr("HINT_BACK"), opacity);
}

// glide runs from 0 with the cube in its menu spot to 1 at the centre.
void OsdUi::DrawLaunchCube(float glide, float glow) const
{
    // Under reduced motion the cube stays in its menu spot.
    if (OsdReducedMotion())
    {
        glide = 0.0f;
    }

    const float x = osd_object_x * (1.0f - glide);
    DrawOsdBackdrop(g_renderer->Display(), m_yaw, m_pitch, OsdBobOffset(m_pulse_phase), 0.0f, x, glow);
}

void OsdUi::DrawLaunch() const
{
    const auto& display = g_renderer->Display();
    const float progress = StepProgress(m_launch_frame, 0, launch_glide_frames);
    const float glide = OsdSmoothStep(progress);
    // The menu is gone by the time the cube is halfway across.
    const float text_opacity = 1.0f - OsdSmoothStep(StepProgress(m_launch_frame, 0, launch_glide_frames * 2 / 5));
    DrawLaunchCube(glide, 1.0f + (launch_glow - 1.0f) * glide);

    if (text_opacity > 0.0f)
    {
        const Font font = UploadOsdFont(m_pulse_phase, text_opacity);
        DrawMenu(display, font, m_selection, m_menu_position, MenuDiscEntry(), text_opacity);
        DrawConnections(font, text_opacity);
    }

    DrawDarkness(display, OsdSmoothStep(StepProgress(m_launch_fade_frame, 0, launch_fade_frames)));
}

// The launch fades back up on the centred cube, its glow sinking.
void OsdUi::DrawLaunchFailure() const
{
    const auto& display = g_renderer->Display();
    const float dim = OsdSmoothStep(StepProgress(m_failure_frame, 0, failure_glow_frames));
    const float darkness = 1.0f - OsdSmoothStep(StepProgress(m_failure_frame, 0, failure_fade_frames));
    const float message = OsdSmoothStep(StepProgress(m_failure_frame, failure_message_delay, failure_fade_frames));
    DrawLaunchCube(1.0f, launch_glow + (failure_glow - launch_glow) * dim);
    DrawDarkness(display, darkness);

    if (message > 0.0f)
    {
        const Font font = UploadOsdFont(m_pulse_phase, message);
        DrawLaunchMessage(display, font, LaunchFailureMessage(m_screen), message);
    }
}

// The launch in reverse: the message goes, the cube glides home and the menu
// fades back in.
void OsdUi::DrawLaunchReturn() const
{
    const auto& display = g_renderer->Display();
    const float progress = OsdSmoothStep(StepProgress(m_return_frame, 0, return_frames));
    const float message = 1.0f - OsdSmoothStep(StepProgress(m_return_frame, 0, return_frames / 4));
    const float menu = OsdSmoothStep(StepProgress(m_return_frame, return_frames / 2, return_frames / 2));
    DrawLaunchCube(1.0f - progress, failure_glow + (1.0f - failure_glow) * progress);

    if (message > 0.0f)
    {
        const Font font = UploadOsdFont(m_pulse_phase, message);
        DrawLaunchMessage(display, font, LaunchFailureMessage(m_failed_screen), message);
    }

    if (menu > 0.0f)
    {
        const Font font = UploadOsdFont(m_pulse_phase, menu);
        DrawMenu(display, font, m_selection, m_menu_position, MenuDiscEntry(), menu);
        DrawConnections(font, menu);
    }
}

void OsdUi::DrawSaveDetails() const
{
    const auto& display = g_renderer->Display();
    const float opacity = OsdSmoothStep(static_cast<float>(m_overlay_frame) / overlay_frames);

    if (m_screen == OsdScreen::SaveAction)
    {
        constexpr Color shade =
        {
            .m_red = 8,
            .m_green = 11,
            .m_blue = 18,
            .m_alpha = 0x80,
        };

        DrawSprite(display, 0, 0, display.width, display.height, shade, false);
        m_memory_cards.DrawDetails(m_pulse_phase, 1.0f, m_action_view, m_save_action, m_action_selected);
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
        m_memory_cards.DrawDetails(m_pulse_phase, opacity, SaveDetailsView::Details, SaveAction::Delete, false);
    }
}

// Draws one settings ring.
static void DrawSettingsRing(const gs_display_config& display, const Font& font,
                             const SettingId* settings, u32 count, u32 selection,
                             float position, u16 shift, float opacity)
{
    const OsdRing ring
    {
        .m_display = display,
        .m_font = font,
        .m_count = count,
        .m_selection = selection,
        .m_position = position,
        .m_row_spacing = osd_settings_row_spacing,
        .m_shift = static_cast<s16>(shift),
        .m_opacity = opacity,
    };

    DrawOsdRing(ring, [&](u32 index)
    {
        return OsdRingEntry{.m_first = SettingName(settings[index])};
    });
}

static void DrawDescription(const gs_display_config& display, const Font& font, SettingId setting,
                            float opacity)
{
    const Color description =
    {
        .m_red = 0xa0,
        .m_green = 0xa0,
        .m_blue = 0xa0,
        .m_alpha = static_cast<u8>(0x78 * opacity),
    };

    const StringView text = Tr(setting_descriptions[static_cast<u32>(setting)]);
    u16 y = 340;

    for (usize start = 0; start < text.Size();)
    {
        usize end = start;

        while (end < text.Size() && text[end] != '\n')
        {
            ++end;
        }

        FontDrawText(&display, &font, text.Data() + start, end - start, osd_ring_left, y,
                     description);
        y += 28;
        start = end + 1;
    }
}

// The cube turns into the selected setting's icon as the settings slide in,
// and back as they slide out. In a submenu the icon stays its parent's.
void OsdUi::DrawSettingsScene() const
{
    const auto& display = g_renderer->Display();
    const float bob = OsdBobOffset(m_pulse_phase);
    const Optional<OsdVoxelIcon> icon = FindOsdIcon(SettingIcon(main_settings[m_icon_setting]));
    float transition = 0.0f;

    if (icon.HasValue())
    {
        transition = OsdSmoothStep(static_cast<float>(m_settings_frame) / osd_submenu_frames);
    }

    DrawOsdBackdrop(display, m_yaw, m_pitch, bob, transition);
    const float scale = transition * OsdSmoothStep(m_icon_swap);

    if (scale <= 0.001f)
    {
        return;
    }

    float yaw = m_yaw;

    // Under reduced motion the icon faces forward instead of turning.
    if (OsdReducedMotion())
    {
        yaw = 0.0f;
    }

    g_renderer->BeginDepthPass();
    DrawOsdVoxelIcon(display, *icon, yaw, osd_icon_pitch, bob, scale);
    g_renderer->EndDepthPass();
}

void OsdUi::DrawSettings() const
{
    const auto& display = g_renderer->Display();
    const float opacity = OsdSmoothStep(static_cast<float>(m_overlay_frame) / overlay_frames);
    const Font font = UploadOsdFont(m_pulse_phase);
    float ring_opacity = 1.0f - opacity;
    // The settings rings slide in from the main menu, and the submenus from
    // the main settings ring.
    const OsdSubmenuFade entry = OsdSubmenuTransition(m_settings_frame);
    const OsdSubmenuFade submenu = OsdSubmenuTransition(m_submenu_frame);
    const float main_fade = submenu.m_outer;
    const float submenu_fade = submenu.m_inner;
    u32 submenu_count;
    const SettingId* submenu_settings = SubmenuSettings(m_submenu, submenu_count);
    const u16 entry_shift = entry.m_shift;

    if (entry.m_outer > 0.0f)
    {
        const Font menu_font = UploadOsdFont(m_pulse_phase, entry.m_outer);
        DrawMenu(display, menu_font, m_selection, m_menu_position, MenuDiscEntry(),
                 entry.m_outer);
    }

    ring_opacity *= entry.m_inner;

    if (ring_opacity > 0.0f && main_fade > 0.0f)
    {
        DrawScreenTitle(display, font, Tr("SETTINGS"), ring_opacity * main_fade,
                        entry_shift);
        DrawSettingsRing(display, font, main_settings, ARRAY_SIZE(main_settings), m_setting,
                         m_settings_position, entry_shift, ring_opacity * main_fade);
    }

    if (ring_opacity > 0.0f && submenu_fade > 0.0f)
    {
        const float submenu_opacity = ring_opacity * submenu_fade;
        const u16 shift = submenu.m_shift + entry_shift;
        DrawScreenTitle(display, font, SettingName(m_submenu), submenu_opacity, shift);
        DrawSettingsRing(display, font, submenu_settings, submenu_count, m_submenu_setting,
                         m_submenu_position, shift, submenu_opacity);
    }

    if (ring_opacity > 0.0f)
    {
        if (m_notice_frames > 0)
        {
            const Color notice =
            {
                .m_red = 0xff,
                .m_green = 0xff,
                .m_blue = 0xff,
                .m_alpha = static_cast<u8>(0x68 * ring_opacity),
            };

            const StringView text = Tr("SETTINGS_SAVE_FAILED");
            FontDrawText(&display, &font, text.Data(), text.Size(), osd_ring_left, 340, notice);
        }
        else
        {
            // Each ring's description fades with it.
            if (main_fade > 0.0f)
            {
                DrawDescription(display, font, main_settings[m_setting], ring_opacity * main_fade);
            }

            if (submenu_fade > 0.0f)
            {
                DrawDescription(display, font, submenu_settings[m_submenu_setting],
                                ring_opacity * submenu_fade);
            }
        }
    }

    const StringView select_hint = Tr("HINT_SELECT_BACK");

    if (ring_opacity > 0.0f)
    {
        DrawHintBar(display, font, select_hint, ring_opacity, entry_shift);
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

    const SettingId setting = ActiveSetting();
    DrawScreenTitle(display, font, SettingName(setting), opacity);

    char name_buffer[64];
    const OsdRing ring
    {
        .m_display = display,
        .m_font = font,
        .m_count = ChoiceCount(),
        .m_selection = m_choice,
        .m_position = m_choice_position,
        .m_row_spacing = osd_settings_row_spacing,
        .m_opacity = opacity,
    };

    DrawOsdRing(ring, [&](u32 index)
    {
        return OsdRingEntry{.m_first = ChoiceName(index, name_buffer, sizeof(name_buffer))};
    });

    DrawDescription(display, font, setting, opacity);
    DrawHintBar(display, font, select_hint, opacity);
}

u32 OsdUi::ChoiceCount() const
{
    switch (ActiveSetting())
    {
    case SettingId::Language:
        return 1 + OSD_LANGUAGE_COUNT;
    case SettingId::DateFormat:
        return OSD_DATE_FORMAT_COUNT;
    case SettingId::TimeZone:
        return TimeZoneCount();
    case SettingId::AccentColor:
        return OSD_ACCENT_COUNT;
    case SettingId::ButtonPrompts:
        return OSD_BUTTONS_COUNT;
    default:
        return 2;
    }
}

StringView OsdUi::ChoiceName(u32 index, char* buffer, usize capacity) const
{
    switch (ActiveSetting())
    {
    case SettingId::Aspect:
        return Tr(aspect_names[index]);
    case SettingId::TimeFormat:
        return TimeFormatName(index);
    case SettingId::DateFormat:
        return DateFormatName(index);
    case SettingId::TimeZone:
        return TimeZoneName(TimeZoneAt(index), buffer, capacity);
    case SettingId::AccentColor:
        return OsdAccentName(index);
    case SettingId::ButtonPrompts:
        return button_prompt_names[index];
    case SettingId::Language:
        break;
    default:
        if (index == 0)
        {
            return Tr("OFF");
        }

        return Tr("ON");
    }

    if (index > 0)
    {
        return GameLanguageName(static_cast<GameLanguage>(index - 1));
    }

    // Auto shows the language it resolves to.
    const u32 auto_settings = osd_setting_set(m_options, OSD_SETTING_LANGUAGE_MASK,
                                              OSD_SETTING_LANGUAGE_SHIFT, OSD_LANGUAGE_AUTO);
    const StringView language =
        GameLanguageName(ResolveGameConfig(auto_settings, m_system_info.m_region_code).m_language);
    return TrFormat("LANGUAGE_AUTO", language, buffer, capacity);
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

    // Laid out like the ring screens: title above, content at the ring's edge.
    constexpr u16 label_x = osd_ring_left;
    constexpr u16 value_x = label_x + 136;
    constexpr u16 row_spacing = 28;
    constexpr u16 first_row = 150;
    constexpr u16 licence_row = first_row + 6 * row_spacing + 16;

    const auto known = [](const char* text)
    {
        if (text[0] == '\0')
        {
            return Tr("UNKNOWN");
        }

        return StringView{text};
    };

    const StringView rows[][2] =
    {
        { Tr("INFO_VERSION"), known(m_system_info.m_version) },
        { Tr("INFO_REGION"), SystemRegionName(m_system_info) },
        { Tr("INFO_TYPE"), SystemTypeName(m_system_info) },
        { Tr("INFO_BUILD_DATE"), known(m_system_info.m_date) },
        { Tr("INFO_REVISION"), TEALBIOS_BUILD_REVISION },
        { Tr("INFO_VIDEO"), Tr("INFO_VIDEO_MODE") },
    };

    const StringView licences[] =
    {
        Tr("LICENCE_TEAL_BIOS"),
        Tr("LICENCE_FONT"),
    };

    DrawScreenTitle(display, font, Tr("SETTING_SYSTEM_INFO"), opacity);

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

    DrawHintBar(display, font, Tr("HINT_BACK"), opacity);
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
    case OsdScreen::SaveAction:
        DrawSaveDetails();
        return;
    case OsdScreen::ReadingDisc:
    case OsdScreen::LoadingProgram:
        DrawLaunch();
        return;
    case OsdScreen::InvalidConfiguration:
    case OsdScreen::LoadFailed:
        DrawLaunchFailure();
        return;
    case OsdScreen::ReturningToMenu:
        DrawLaunchReturn();
        return;
    default:
        break;
    }

    const auto& display = g_renderer->Display();

    if (m_screen == OsdScreen::Settings || m_screen == OsdScreen::SettingChoice
        || m_screen == OsdScreen::SystemInfo)
    {
        DrawSettingsScene();
        DrawSettings();
        return;
    }

    DrawOsdBackdrop(display, m_yaw, m_pitch, OsdBobOffset(m_pulse_phase));

    const Font font = UploadOsdFont(m_pulse_phase);
    DrawMenu(display, font, m_selection, m_menu_position, MenuDiscEntry());
    DrawConnections(font);
}

void OsdUi::DrawEntrance(float cube_opacity, float text_opacity) const
{
    const auto& display = g_renderer->Display();
    DrawOsdCube(display, m_yaw, m_pitch, OsdBobOffset(m_pulse_phase), 1.0f, cube_opacity);

    if (text_opacity > 0.0f)
    {
        const Font font = UploadOsdFont(m_pulse_phase, text_opacity);
        DrawMenu(display, font, m_selection, m_menu_position, MenuDiscEntry(), text_opacity);
    }
}

void OsdUi::CheckDisc()
{
    if (!m_cdvd.IsReady())
    {
        m_disc_check = DiscCheck::Unread;
        return;
    }

    if (m_disc_check != DiscCheck::Unread)
    {
        return;
    }

    if (!m_disc_boot.ReadBootPath())
    {
        m_disc_check = DiscCheck::Invalid;
        log_warning("Disc has no BOOT2 program");
        return;
    }

    m_disc_check = DiscCheck::Bootable;
    const char* type = "PS2 CD";

    if (m_cdvd.GetMediaType() == EE_CDVD_TYPE_PS2_DVD)
    {
        type = "PS2 DVD";
    }

    char id[11];
    const char* parts[4] = { type };
    u32 part_count = 1;

    if (m_disc_boot.GameId(id))
    {
        parts[0] = id;
        parts[1] = " (";
        parts[2] = type;
        parts[3] = ")";
        part_count = 4;
    }

    usize size = 0;

    for (u32 part = 0; part < part_count; ++part)
    {
        for (const char* text = parts[part]; *text != '\0'; ++text)
        {
            if (size + 1 < sizeof(m_disc_detail))
            {
                m_disc_detail[size++] = *text;
            }
        }
    }

    m_disc_detail[size] = '\0';
    log_info("Disc: %s (%s)", m_disc_detail, m_disc_boot.BootPath());
}

bool OsdUi::DiscBootable() const
{
    return m_cdvd.IsReady() && m_disc_check == DiscCheck::Bootable;
}

DiscEntry OsdUi::MenuDiscEntry() const
{
    switch (m_cdvd.GetMediaState())
    {
    case EE_CDVD_MEDIA_READY:
        break;
    case EE_CDVD_MEDIA_DETECTING:
        return { Tr("READING"), {}, false };
    case EE_CDVD_MEDIA_UNSUPPORTED:
        break;
    default:
        return { Tr("NO_DISC"), Tr("NO_DISC_DETAIL"), false };
    }

    if (m_cdvd.GetMediaState() == EE_CDVD_MEDIA_UNSUPPORTED)
    {
        StringView reason = Tr("UNSUPPORTED_DISC_TYPE");

        switch (m_cdvd.GetMediaType())
        {
        case EE_CDVD_TYPE_PS1_CD:
        case EE_CDVD_TYPE_PS1_CDDA:
            reason = Tr("UNSUPPORTED_PS1_DISC");
            break;
        case EE_CDVD_TYPE_AUDIO_CD:
            reason = Tr("UNSUPPORTED_AUDIO_CD");
            break;
        case EE_CDVD_TYPE_VIDEO_DVD:
            reason = Tr("UNSUPPORTED_VIDEO_DVD");
            break;
        default:
            break;
        }

        return { Tr("UNSUPPORTED_DISC"), reason, false };
    }

    switch (m_disc_check)
    {
    case DiscCheck::Bootable:
        return { Tr("BOOT_DISC"), StringView{ m_disc_detail }, true };
    case DiscCheck::Invalid:
        return { Tr("BOOT_DISC"), Tr("NO_BOOT_PROGRAM"), false };
    default:
        return { Tr("READING"), {}, false };
    }
}

void OsdUi::StartLaunch()
{
    m_launch_frame = 0;
    m_launch_fade_frame = 0;
    m_memory_cards.BeginStop();
    m_screen = OsdScreen::ReadingDisc;
}

// Asks OSDMC to stop every frame. The linger ends, and the fade to black
// starts, once OSDMC is idle; the launch is finished when the fade is.
bool OsdUi::LaunchFinished()
{
    const bool cards_stopped = m_memory_cards.PollStop();

    if (m_launch_fade_frame != 0)
    {
        return m_launch_fade_frame >= launch_fade_frames;
    }

    const bool lingered = m_launch_frame >= launch_glide_frames + launch_linger_frames;
    const bool gave_up = m_launch_frame >= launch_linger_limit;

    if (!lingered)
    {
        return false;
    }

    if (!cards_stopped && gave_up)
    {
        log_error("OSDMC did not stop within %u frames of the launch linger; the boot will fail",
                  launch_stop_frames);
    }

    if (cards_stopped || gave_up)
    {
        m_launch_fade_frame = 1;
    }

    return false;
}

void OsdUi::BootProgram()
{
    if (!m_intro_audio.Stop(m_sif))
    {
        log_error("Unable to stop startup audio before boot");
        FailLaunch(OsdScreen::LoadFailed);
        return;
    }

    const bool pad_stopped = m_gamepad.Stop(m_sif);
    const bool disc_stopped = m_cdvd.Stop(m_sif);
    const bool cards_stopped = m_memory_cards.Stop();

    if (pad_stopped && disc_stopped && cards_stopped)
    {
        ApplyGameConfig(ResolveGameConfig(m_options, m_system_info.m_region_code));
        m_disc_boot.Execute();
    }
    else
    {
        log_error("Unable to stop OSD status DMA before boot (pad=%d disc=%d cards=%d)",
                  (int)pad_stopped, (int)disc_stopped, (int)cards_stopped);
    }

    m_gamepad.Initialize(m_sif, m_loadfile, m_loadfile_buffer);
    m_cdvd.Initialize(m_sif, m_loadfile, m_loadfile_buffer);
    FailLaunch(OsdScreen::LoadFailed);
}

// Nothing booted, so the menu stays and needs its cards back.
void OsdUi::FailLaunch(OsdScreen screen)
{
    m_memory_cards.Initialize(m_loadfile, m_loadfile_buffer);
    m_failure_frame = 0;
    m_failed_screen = screen;
    m_screen = screen;
}
