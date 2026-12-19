// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/shared/memory_card.h>

#include <ee/osdsys/dynamic_array.hpp>
#include <ee/osdsys/memory_resource.hpp>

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
    u8 m_padding[445];
};

static_assert(sizeof(MemoryCardSave) == 1024);

enum class MemoryCardSlotState
{
    Reading,
    NoCard,
    Empty,
    Saves,
};

enum class SaveDetailsView
{
    Details,
    ConfirmDelete,
    DeleteUnavailable,
};

class MemoryCardBrowser
{
public:
    MemoryCardBrowser(FreeListMemoryResource& memory_resource,
                      ee_sif_command_context& sif);
    bool Initialize(ee_sif_rpc_client& loadfile, u8* loadfile_buffer);
    // Opens on slot 1, or slot 2 when only it holds a card.
    void Open();
    void Close();
    // L1 (direction -1) shows slot 1 and R1 (+1) slot 2. False when already there.
    bool SwitchSlot(int direction);
    // The slot on screen: 0 or 1.
    u32 Slot() const;
    MemoryCardSlotState SlotState() const;
    int MoveSelection(int direction);
    void Update();
    void AdvanceAnimation();
    void UpdatePreview(float idle_yaw, float stick_x, float stick_y, int zoom_direction);
    bool HasSaves() const;
    bool IsOpen() const;
    bool IsLoading() const;
    // Whether a PS2 memory card is in port 0 or 1, refreshed about once a second.
    bool IsCardPresent(u32 port) const;
    void Draw(float yaw, float pitch, float pulse_phase) const;
    void DrawScene(float yaw, float pitch, float pulse_phase, float icon_visibility) const;
    void ReadSelectedSize();
    void DrawDetails(float pulse_phase, float opacity, bool size_pending,
                     SaveDetailsView view, bool delete_selected) const;
    // shift moves the title, list and hint right, for the submenu transition.
    void DrawTitles(float pulse_phase, float opacity, u16 shift = 0) const;

private:
    enum class MemoryCardIconLoadState : u8
    {
        Idle,
        Opening,
        Reading,
        Closing,
    };

    struct MemoryCardIconLoader
    {
        ee_memory_card_async_operation m_operation ALIGN(64);
        MemoryCardIconLoadState m_state;
        MemoryCardSave *m_requested_save;
        MemoryCardSave *m_active_save;
        u8 *m_model;
        s32 m_descriptor;
        s32 m_bytes_read;
    };

    struct PresenceCheck
    {
        ee_memory_card_async_operation m_operation ALIGN(64);
        u32 m_port;
        u32 m_delay;
        bool m_present[2];
    };

    void Scan(u32 port);
    void ShowSlot(u32 port);
    void RequestScan();
    void FinishScan();
    void UnloadSelectedIcon();
    DynamicArray<MemoryCardSave>& Saves();
    const DynamicArray<MemoryCardSave>& Saves() const;
    void UpdatePresence();
    bool BeginIconLoad(MemoryCardSave& save);
    bool FinishIconLoad();
    void ResetIconLoader();
    void UpdateIconLoader();

    FreeListMemoryResource& m_memory_resource;
    ee_sif_command_context& m_sif;
    ee_sif_rpc_client m_client{};
    // Each slot's saves, read when the slot is first shown.
    DynamicArray<MemoryCardSave> m_card_saves[2];
    bool m_scanned[2]{};
    u32 m_port{};
    bool m_scan_pending{};
    u32 m_scan_delay{};
    // The list slides in from the side after a slot switch: -1 or 1 to 0.
    float m_slot_slide{};
    MemoryCardIconLoader m_loader{};
    PresenceCheck m_presence{};
    bool m_initialized{};
    u32 m_selection{};
    u32 m_icon_selection{};
    u32 m_icon_load_delay{};
    float m_menu_position{};
    float m_animation_time{};
    float m_marquee_time{};
    float m_icon_transition{};
    static constexpr float default_icon_pitch = -0.18f;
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
