// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/shared/cdvd.h>
#include <ee/shared/fileio.h>

#include <ee/osdsys/disc_boot.hpp>
#include <ee/osdsys/memory_card_browser.hpp>
#include <ee/osdsys/string_view.hpp>
#include <ee/osdsys/system_info.hpp>

class Cdvd;
struct Font;
enum class SettingId : u8;
class Gamepad;
enum class Button : u8;
class IntroAudio;

enum class OsdScreen : u8
{
    MainMenu,
    OpeningMemoryCards,
    MemoryCards,
    ClosingMemoryCards,
    SaveDetails,
    // Confirms, runs and reports a save's delete or copy.
    SaveAction,
    Settings,
    SettingChoice,
    SystemInfo,
    ReadingDisc,
    LoadingProgram,
    InvalidConfiguration,
    LoadFailed,
    // After a failed launch, the cube glides back and the menu returns.
    ReturningToMenu,
};

// What the main menu shows for the disc.
struct DiscEntry
{
    StringView m_label;
    StringView m_detail;
    bool m_enabled;
};

// Whether the inserted disc's SYSTEM.CNF names a boot program.
enum class DiscCheck : u8
{
    Unread,
    Bootable,
    Invalid,
};

class OsdUi
{
public:
    OsdUi(Gamepad& gamepad, Cdvd& cdvd, MemoryCardBrowser& memory_cards,
          IntroAudio& intro_audio, ee_sif_command_context& sif, ee_sif_rpc_client& fileio,
          ee_sif_rpc_client& loadfile, u8* loadfile_buffer, u32 options,
          const SystemInfo& system_info);
    void Update();
    void AdvanceIntroAudio(u32 fade_frames = 0);
    void AfterPresent(bool menu_audio = true);
    void Draw() const;
    void DrawEntrance(float cube_opacity, float text_opacity) const;
    // Cross and circle, or circle and cross in Japanese menus.
    Button ConfirmButton() const;
    Button BackButton() const;

private:
    void ApplyUiLanguage();
    int ReadStickNavigation();
    bool Confirm();
    void Back();
    void UpdateMainMenu(bool navigate_up, bool navigate_down);
    void UpdateMemoryCards(bool navigate_up, bool navigate_down);
    void UpdateSaveDetails();
    void StartSaveAction(SaveAction action);
    void UpdateSaveAction(bool navigate_up, bool navigate_down);
    void UpdateSettings(bool navigate_up, bool navigate_down);
    void AdvanceSettingsIcon();
    void UpdateSystemInfo();
    // Turns the cube and steps its glow pulse, or holds them still under
    // reduced motion.
    void AdvanceCube();
    void DrawSaveDetails() const;
    void DrawSettingsScene() const;
    void DrawSettings() const;
    void DrawSystemInfo(const Font& font, float opacity) const;
    // The setting selected in the ring on screen, or under the choices.
    SettingId ActiveSetting() const;
    u32 ChoiceCount() const;
    // Text for one choice; built text goes in buffer.
    StringView ChoiceName(u32 index, char* buffer, usize capacity) const;
    // The choice that matches the active setting's saved value.
    u32 CurrentChoice() const;
    // The settings word with the selected choice applied.
    u32 OptionsWithChoice() const;
    void BootProgram();
    // Reads SYSTEM.CNF once for each newly ready disc.
    void CheckDisc();
    bool DiscBootable() const;
    DiscEntry MenuDiscEntry() const;
    void DrawMemoryCardTransition() const;
    void DrawConnections(const Font& font, float opacity = 1.0f) const;
    void DrawLaunch() const;
    void DrawLaunchFailure() const;
    void DrawLaunchReturn() const;
    void DrawLaunchCube(float glide, float glow) const;
    void StartLaunch();
    bool LaunchFinished();
    void FailLaunch(OsdScreen screen);

    SaveAction m_save_action{};
    SaveDetailsView m_action_view{};
    // In a confirmation, whether the action rather than Cancel is highlighted.
    bool m_action_selected{};
    Gamepad& m_gamepad;
    Cdvd& m_cdvd;
    MemoryCardBrowser& m_memory_cards;
    IntroAudio& m_intro_audio;
    ee_sif_command_context& m_sif;
    ee_sif_rpc_client& m_loadfile;
    u8* m_loadfile_buffer;
    DiscBoot m_disc_boot;
    DiscCheck m_disc_check{ DiscCheck::Unread };
    char m_disc_detail[32]{};
    SystemInfo m_system_info;
    OsdScreen m_screen{ OsdScreen::MainMenu };
    u32 m_selection{ 1 };
    u32 m_options;
    bool m_auto_boot_pending;
    bool m_confirm_circle{};
    u32 m_startup_frames{};
    u32 m_no_disc_frames{};
    u32 m_setting{};
    float m_settings_position{};
    // Whether a submenu is open, and which one; it stays set while the
    // submenu fades out.
    bool m_in_submenu{};
    SettingId m_submenu{};
    u32 m_submenu_frame{};
    u32 m_settings_frame{};
    bool m_settings_closing{};
    u32 m_submenu_setting{};
    float m_submenu_position{};
    // The main ring setting whose icon is shown, and how far it has grown.
    u32 m_icon_setting{};
    float m_icon_swap{ 1.0f };
    u32 m_choice{};
    float m_choice_position{};
    bool m_overlay_closing{};
    u32 m_overlay_frame{};
    u32 m_notice_frames{};
    u32 m_card_transition_frame{};
    float m_menu_position{ 1.0f };
    float m_yaw{};
    float m_yaw_velocity{ 0.012f };
    float m_pitch{};
    float m_pulse_phase{};
    int m_stick_direction{};
    bool m_move_sound{};
    u32 m_confirm_frames{};
    // Frames into the launch animation that plays before a disc boots.
    u32 m_launch_frame{};
    // Frames into the fade to black that ends the launch, from 1, or 0
    // while the cube still lingers.
    u32 m_launch_fade_frame{};
    // Frames since a failed launch was shown, and into the return to the menu.
    u32 m_failure_frame{};
    u32 m_return_frame{};
    // Which failure the return to the menu is leaving.
    OsdScreen m_failed_screen{};
};
