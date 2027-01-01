// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/osdsys/font.hpp>
#include <ee/osdsys/math.hpp>
#include <ee/osdsys/osd_icons.hpp>
#include <ee/osdsys/string_view.hpp>

// Where the cube and save icons sit.
inline constexpr float osd_object_x = 2.65f;
inline constexpr float osd_object_z = 11.56f;

ScreenVertex ProjectOsdPoint(const Vector3& point);
float OsdRingVisibility(float distance);
// Rows more than about three away fade out, keeping rings clear of the title
// above and the text below.
float OsdRingCutoff(float distance);
float OsdRingOffset(float distance);
float OsdSmoothStep(float value);
float OsdBobOffset(float phase);
// x moves the cube across the screen; glow scales its light, 1 at rest.
void DrawOsdCube(const gs_display_config& display, float yaw, float pitch,
                 float bob, float scale, float opacity, float x = osd_object_x,
                 float glow = 1.0f);
void DrawOsdBackdrop(const gs_display_config& display, float yaw, float pitch,
                     float bob, float icon_transition = 0.0f, float x = osd_object_x,
                     float glow = 1.0f);
// Draws an icon where the cube sits, shaded like it. At scale 1 the longer
// side spans what a save icon does. Call inside a depth pass.
void DrawOsdVoxelIcon(const gs_display_config& display, const OsdVoxelIcon& icon,
                      float yaw, float pitch, float bob, float scale);
Font UploadOsdFont(float pulse_phase, float glow_opacity = 1.0f);
void DrawConnectionIndicator(const gs_display_config& display, const Font& font,
                             const bool pads[2], const bool cards[2], float opacity = 1.0f);
void DrawCenteredText(const gs_display_config& display, const Font& font,
                      StringView text, u16 center_x, u16 y, Color color);
void DrawMenuEntry(const gs_display_config& display, const Font& font,
                   StringView text, u16 x, u16 y, bool selected,
                   Color selected_color, Color normal_color, u8 glow_alpha = 0x80);
inline constexpr u16 osd_ring_left = 96;

// Rings: vertical menus whose rows bend away along an arc around the selected
// row, which sits at osd_ring_y. Rows are left-aligned at their place on the
// arc.
inline constexpr float osd_ring_y = 220.0f;
inline constexpr float osd_ring_row_spacing = 42.0f;
// Settings rows are packed closer.
inline constexpr float osd_settings_row_spacing = 36.0f;
// A row's second line adds this much to its height.
inline constexpr float osd_ring_line_spacing = 24.0f;

// One ring row. A disabled row is dimmed but can still be selected.
struct OsdRingEntry
{
    StringView m_first;
    StringView m_second{};
    bool m_enabled = true;
};

struct OsdRing
{
    const gs_display_config& m_display;
    const Font& m_font;
    u32 m_count;
    u32 m_selection;
    // The selected row, fractional while the ring scrolls.
    float m_position;
    float m_row_spacing = osd_ring_row_spacing;
    s16 m_shift = 0;
    float m_opacity = 1.0f;
};

float OsdRingRowHeight(const OsdRingEntry& entry, float row_spacing);

// Calls visit(index, entry, offset) for each of count rows in order, with
// offset its y below the selected row's (negative above). position is the
// selected row, as in OsdRing. entry_at(index) gives a row's OsdRingEntry, and
// may be called more than once per row.
template <typename EntryAt, typename Visit>
void ForEachOsdRingRow(u32 count, float position, float row_spacing, EntryAt&& entry_at, Visit&& visit)
{
    // Scrolling moves through each row at its own height.
    float selected_top = 0.0f;

    for (u32 index = 0; index < count && position > 0.0f; ++index)
    {
        const float height = OsdRingRowHeight(entry_at(index), row_spacing);

        if (position < 1.0f)
        {
            selected_top += position * height;
            break;
        }

        selected_top += height;
        position -= 1.0f;
    }

    float row_top = 0.0f;

    for (u32 index = 0; index < count; ++index)
    {
        const OsdRingEntry entry = entry_at(index);
        visit(index, entry, row_top - selected_top);
        row_top += OsdRingRowHeight(entry, row_spacing);
    }
}

// Draws one row offset pixels below the selected row.
void DrawOsdRingRow(const OsdRing& ring, u32 index, const OsdRingEntry& entry, float offset);

template <typename EntryAt>
void DrawOsdRing(const OsdRing& ring, EntryAt&& entry_at)
{
    ForEachOsdRingRow(ring.m_count, ring.m_position, ring.m_row_spacing, entry_at,
                      [&](u32 index, const OsdRingEntry& entry, float offset)
    {
        DrawOsdRingRow(ring, index, entry, offset);
    });
}

// Moving into a submenu: the outer menu fades out over the first half, then
// the submenu fades in, sliding from the right. Leaving plays it backwards.
inline constexpr u32 osd_submenu_frames = 12;

struct OsdSubmenuFade
{
    float m_outer;
    float m_inner;
    u16 m_shift; // The submenu's offset to the right.
};

OsdSubmenuFade OsdSubmenuTransition(u32 frame);
// Button hints at the bottom left of every screen: confirm first, Back last.
// An optional second line sits above, for the save icon controls.
void DrawHintBar(const gs_display_config& display, const Font& font, StringView hint,
                 float opacity, u16 shift = 0, StringView upper = {});
// Button glyphs for hint text, whose lines live in the UI text tables. Pieces
// are joined with OSD_HINT_GAP.
#define OSD_HINT_GAP "    "
#define OSD_HINT_CROSS "\uF002"
#define OSD_HINT_CIRCLE "\uF001"
#define OSD_HINT_SQUARE "\uF000"
#define OSD_HINT_TRIANGLE "\uF00A"
#define OSD_HINT_SLOTS "\uF005 \uF006"
#define OSD_HINT_ZOOM "\uF007 \uF008"
#define OSD_HINT_STICK "\uF009"
// The confirm and back buttons: cross and circle, or the other way round in
// Japanese menus. The glyph cache picks the glyph when drawing.
#define OSD_HINT_CONFIRM "\uF0F0"
#define OSD_HINT_BACK "\uF0F1"

// The title of a ring screen, above the ring at its left edge.
void DrawScreenTitle(const gs_display_config& display, const Font& font, StringView text,
                     float opacity, u16 shift = 0);
