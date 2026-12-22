// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/osdsys/font.hpp>
#include <ee/osdsys/math.hpp>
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
Font UploadOsdFont(float pulse_phase, float glow_opacity = 1.0f);
void DrawConnectionIndicator(const gs_display_config& display, const Font& font,
                             const bool pads[2], const bool cards[2], float opacity = 1.0f);
void DrawCenteredText(const gs_display_config& display, const Font& font,
                      StringView text, u16 center_x, u16 y, Color color);
void DrawMenuEntry(const gs_display_config& display, const Font& font,
                   StringView text, u16 x, u16 y, bool selected,
                   Color selected_color, Color normal_color, u8 glow_alpha = 0x80);
// Ring rows are left-aligned at their position on the arc.
void DrawRingEntry(const gs_display_config& display, const Font& font,
                   StringView text, u16 left, u16 y, bool selected,
                   Color selected_color, Color normal_color, u8 glow_alpha = 0x80);
inline constexpr u16 osd_ring_left = 96;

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
// Button hints at the bottom left of every screen: ✕ first, ○ Back last.
// An optional second line sits above, for the save icon controls.
void DrawHintBar(const gs_display_config& display, const Font& font, StringView hint,
                 float opacity, u16 shift = 0, StringView upper = {});
// Hint text pieces, joined with OSD_HINT_GAP.
#define OSD_HINT_GAP "    "
#define OSD_HINT_CROSS "\uF002"
#define OSD_HINT_CIRCLE "\uF001"
#define OSD_HINT_SQUARE "\uF000"
#define OSD_HINT_TRIANGLE "\uF00A"
#define OSD_HINT_SLOTS "\uF005 \uF006"
#define OSD_HINT_ZOOM "\uF007 \uF008"
#define OSD_HINT_STICK "\uF009"
#define OSD_HINT_BACK OSD_HINT_CIRCLE " Back"
#define OSD_HINT_ICON OSD_HINT_STICK " Rotate" OSD_HINT_GAP OSD_HINT_ZOOM " Zoom"

// The title of a ring screen, above the ring at its left edge.
void DrawScreenTitle(const gs_display_config& display, const Font& font, StringView text,
                     float opacity, u16 shift = 0);
