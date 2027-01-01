// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/accent.hpp>

#include <ee/osdsys/math.hpp>
#include <ee/osdsys/ui_text.hpp>
#include <ipc/osd_status.h>

struct AccentColor
{
    u8 m_red;
    u8 m_green;
    u8 m_blue;
    u8 m_padding;
};

static constexpr AccentColor accent_colors[] =
{
    { 0, 255, 255, 0 },
    { 60, 140, 255, 0 },
    { 170, 100, 255, 0 },
    { 255, 90, 190, 0 },
    { 255, 170, 40, 0 },
    { 60, 255, 120, 0 },
    { 200, 210, 220, 0 },
};
static_assert(ARRAY_SIZE(accent_colors) == OSD_ACCENT_COUNT);

static constexpr TextKey accent_names[] =
{
    "ACCENT_TEAL", "ACCENT_BLUE", "ACCENT_PURPLE", "ACCENT_PINK", "ACCENT_AMBER", "ACCENT_GREEN",
    "ACCENT_SILVER",
};
static_assert(ARRAY_SIZE(accent_names) == OSD_ACCENT_COUNT);

static u32 g_accent;

void SetOsdAccent(u32 index)
{
    g_accent = 0;

    if (index < OSD_ACCENT_COUNT)
    {
        g_accent = index;
    }
}

StringView OsdAccentName(u32 index)
{
    return Tr(accent_names[index]);
}

Color OsdAccent(u8 intensity, u8 alpha)
{
    const AccentColor& accent = accent_colors[g_accent];

    return Color
    {
        .m_red = static_cast<u8>(accent.m_red * intensity / 255),
        .m_green = static_cast<u8>(accent.m_green * intensity / 255),
        .m_blue = static_cast<u8>(accent.m_blue * intensity / 255),
        .m_alpha = alpha,
    };
}

Color OsdAccentTint(Color teal)
{
    const AccentColor& accent = accent_colors[g_accent];
    const u32 red = teal.m_red + accent.m_red * teal.m_green / 255;

    return Color
    {
        .m_red = static_cast<u8>(Minimum(red, 255u)),
        .m_green = static_cast<u8>(accent.m_green * teal.m_green / 255),
        .m_blue = static_cast<u8>(accent.m_blue * teal.m_blue / 255),
        .m_alpha = teal.m_alpha,
    };
}
