// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <ee/osdsys/string_view.hpp>

// Language codes games read from the system configuration.
enum class GameLanguage : u8
{
    Japanese,
    English,
    French,
    Spanish,
    German,
    Italian,
    Dutch,
    Portuguese,
};

// The system configuration games read, with auto settings resolved.
struct GameConfig
{
    GameLanguage m_language;
    u8 m_aspect; // OSD_ASPECT_*
    u8 m_time_format; // 0 for 24-hour, 1 for 12-hour.
    u8 m_date_format; // 0 YYYY/MM/DD, 1 MM/DD/YYYY, 2 DD/MM/YYYY.
    u8 m_time_zone; // OSD_SETTING_TIME_ZONE value: quarter hours plus the bias.
    bool m_daylight_saving;
};

StringView GameLanguageName(GameLanguage language);
StringView TimeFormatName(u32 format);
StringView DateFormatName(u32 format);

// The offered time zones, west to east, as OSD_SETTING_TIME_ZONE values.
u32 TimeZoneCount();
u8 TimeZoneAt(u32 index);
// The index of a zone, or of UTC+00:00 when it is not offered.
u32 TimeZoneIndex(u8 zone);
// "UTC+05:45", written to buffer.
StringView TimeZoneName(u8 zone, char* buffer, usize capacity);

// Turns the saved settings word into what games see. Auto settings follow
// the ROMVER region letter.
GameConfig ResolveGameConfig(u32 settings, char region_code);
// Stores the config where GetOsdConfigParam and GetOsdConfigParam2 read it.
void ApplyGameConfig(const GameConfig& config);
