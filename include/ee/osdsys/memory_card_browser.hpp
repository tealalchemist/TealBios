// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ipc/osd_memory_card.h>

#include <ee/osdsys/dynamic_array.hpp>
#include <ee/osdsys/memory_resource.hpp>
#include <ee/osdsys/osd_icons.hpp>
#include <ee/osdsys/status_feed.hpp>
#include <ee/osdsys/string_view.hpp>

// Save icon textures are 128x128 16-bit pixels, either raw or run-length
// encoded. Texture types up to 7 are raw; 15 is compressed.
constexpr u32 icon_texture_width = 128;
constexpr u32 icon_texture_height = 128;
constexpr u32 icon_texture_pixel_count = icon_texture_width * icon_texture_height;
constexpr u32 icon_texture_size = icon_texture_pixel_count * sizeof(u16);
constexpr u32 icon_texture_raw_max = 7;
constexpr u32 icon_texture_compressed = 15;

struct IconModelSummary
{
    u32 m_animation_shapes;
    u32 m_texture_type;
    u32 m_vertex_count;
    u32 m_frame_count;
    u32 m_texture_offset;
    u32 m_animation_offset;
    u32 m_frame_length;
    float m_animation_speed;
    float m_center_x;
    float m_center_y;
    float m_center_z;
    float m_inverse_half_extent;
};

// The OSDICONS icon shown for saves with no icon of their own.
inline constexpr StringView fallback_save_icon{"unknown"};

struct MemoryCardSave
{
    static constexpr u32 encoded_title_bytes = 68;
    char m_title[encoded_title_bytes * 3 + 2];
    char m_directory_name[33];
    char m_icon_path[145];
    u32 m_icon_size;
    bool m_icon_available;
    bool m_icon_load_failed;
    u8 *m_model;
    u16 *m_texture;
    IconModelSummary m_summary;
    float m_light_directions[3][4];
    float m_light_colors[3][4];
    float m_ambient[4];
    u32 m_size_bytes;
    u16 m_modified_year;
    u8 m_modified_month;
    u8 m_modified_day;
    u8 m_modified_hour;
    u8 m_modified_minute;
    bool m_size_known;

    // A save with no icon, or one that would not load, shows a stand-in.
    [[nodiscard]] bool ShowsFallbackIcon() const
    {
        return !m_icon_available || m_icon_load_failed;
    }

    // Where the title's second line starts in m_title, or 0 for one line.
    u8 m_title_break;
    u8 m_padding[444];
};

static_assert(sizeof(MemoryCardSave) == 1024);

enum class MemoryCardSlotState
{
    Reading,
    NoCard,
    Empty,
    Saves,
};

// What the user can do to the selected save.
enum class SaveAction : u8
{
    Delete,
    // Copies to the card in the other slot.
    Copy,
};

enum class SaveActionState : u8
{
    Idle,
    Working,
    Succeeded,
    Failed,
};

enum class SaveDetailsView
{
    Details,
    // Asks whether to go ahead with the action.
    Confirm,
    Working,
    // How the action went.
    Result,
};

class MemoryCardBrowser
{
public:
    MemoryCardBrowser(FreeListMemoryResource& memory_resource,
                      ee_sif_command_context& sif);
    bool Initialize(ee_sif_rpc_client& loadfile, u8* loadfile_buffer);
    // Before a program starts: BeginStop ends OSDMC's work, PollStop asks
    // once a frame until OSDMC is idle, then Stop ends its DMA.
    void BeginStop();
    bool PollStop();
    bool Stop();
    // Opens on slot 1, or slot 2 when only it holds a card.
    void Open();
    void Close();
    // L1 (direction -1) shows slot 1 and R1 (+1) slot 2. False when already there.
    bool SwitchSlot(int direction);
    MemoryCardSlotState SlotState() const;
    int MoveSelection(int direction);
    void Update();
    void AdvanceAnimation();
    void UpdatePreview(float idle_yaw, float stick_x, float stick_y, int zoom_direction);
    bool HasSaves() const;
    // Whether a PS2 memory card is in port 0 or 1, as OSDMC last reported.
    bool IsCardPresent(u32 port) const;
    void Draw(float yaw, float pitch, float pulse_phase) const;
    void DrawScene(float yaw, float pitch, float pulse_phase, float icon_visibility) const;
    // The selected save's action, which runs before any other card work.
    // False when there is no save, or an action is already running.
    bool StartAction(SaveAction action);
    SaveActionState ActionState() const;
    void ClearAction();
    // view_selected is the highlighted choice of a confirmation: true for
    // the action, false for Cancel.
    void DrawDetails(float pulse_phase, float opacity, SaveDetailsView view,
                     SaveAction action, bool action_selected) const;
    // shift moves the title, list and hint right, for the submenu transition.
    void DrawTitles(float pulse_phase, float opacity, u16 shift = 0) const;

private:
    // The OSDMC request in flight. OSDMC runs one at a time.
    enum class CardJob : u8
    {
        None,
        Scan,
        Icon,
        Action,
        Free,
    };

    void ShowSlot(u32 port);
    void UnloadSelectedIcon();
    DynamicArray<MemoryCardSave>& Saves();
    const DynamicArray<MemoryCardSave>& Saves() const;
    void ReadFeed();
    void StartJob();
    void StartScan(u32 port);
    void StartIconRead(MemoryCardSave& save);
    void StartActionJob();
    void StartFreeCount(u32 port);
    void FinishAction(u32 result, bool failed);
    // Reads a slot again, after its card changed.
    void Rescan(u32 port);
    void FinishScan(u32 count, bool failed);
    void FinishIconRead(u32 bytes, bool failed);
    void FreeJobBuffer();

    FreeListMemoryResource& m_memory_resource;
    ee_sif_command_context& m_sif;
    StatusFeed m_feed;
    // Each slot's saves. A slot is read again when its card changes.
    DynamicArray<MemoryCardSave> m_card_saves[2];
    bool m_scanned[2]{};
    bool m_scan_wanted[2]{};
    bool m_present[2]{};
    bool m_free_wanted[2]{};
    bool m_free_known[2]{};
    u32 m_free_kilobytes[2]{};
    // The action waiting to start, or running.
    bool m_action_pending{};
    SaveAction m_action{};
    SaveActionState m_action_state{};
    u32 m_action_port{};
    u32 m_action_error{};
    char m_action_name[33]{};
    // The slot on screen is read again once its action's result is dismissed,
    // so the details stay up meanwhile.
    bool m_rescan_on_clear{};
    u32 m_port{};
    CardJob m_job{};
    u32 m_job_port{};
    u32 m_job_ticket{};
    MemoryCardSave* m_job_save{};
    u8* m_job_buffer{};
    u32 m_job_buffer_size{};
    // The save whose icon should load next.
    MemoryCardSave* m_icon_request{};
    // The list slides in from the side after a slot switch: -1 or 1 to 0.
    float m_slot_slide{};
    bool m_initialized{};
    // No new card work starts while stopping. Stopped once OSDMC is idle.
    bool m_stopping{};
    bool m_stopped{};
    u32 m_selection{};
    u32 m_icon_selection{};
    u32 m_icon_load_delay{};
    float m_menu_position{};
    float m_animation_time{};
    float m_icon_transition{};
    static constexpr float default_icon_pitch = osd_icon_pitch;
    struct IconPreview
    {
        float m_yaw{};
        float m_pitch{default_icon_pitch};
        float m_zoom{1.0f};
        float m_return_yaw_offset{};
        u32 m_idle_frames{};
        bool m_returning{};
        bool m_active{};
    };
    IconPreview m_preview;
    bool m_icon_load_pending{};
    bool m_open{};
};

inline u32 ReadU32(const volatile u8 *data);
inline u16 ReadU16(const volatile u8 *data);
inline s16 ReadS16(const volatile u8 *data);
u32 IconAnimationShape(const volatile u8 *model,
                       const IconModelSummary& summary, u32 frame_index);

u32 ReadU32(const volatile u8 *data)
{
    return (u32)data[0]
        | ((u32)data[1] << 8)
        | ((u32)data[2] << 16)
        | ((u32)data[3] << 24);
}

u16 ReadU16(const volatile u8 *data)
{
    return (u16)((u16)data[0] | ((u16)data[1] << 8));
}

s16 ReadS16(const volatile u8 *data)
{
    return (s16)ReadU16(data);
}
