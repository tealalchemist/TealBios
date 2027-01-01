// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/game_config.hpp>

#include <common/log.h>
#include <ee/osdsys/math.hpp>
#include <ee/osdsys/ui_text.hpp>
#include <ipc/osd_status.h>
#include <ee/shared/kernel.h>

// System configuration fields, from the documented OSD config layout.
enum : u32
{
    OSD_CONFIG_SCREEN_SHIFT = 1,
    OSD_CONFIG_SCREEN_MASK = 3u << OSD_CONFIG_SCREEN_SHIFT,
    OSD_CONFIG_NON_JAPANESE = 1u << 4,
    OSD_CONFIG_VERSION_SHIFT = 13,
    OSD_CONFIG_VERSION_MASK = 7u << OSD_CONFIG_VERSION_SHIFT,
    OSD_CONFIG_LANGUAGE_SHIFT = 16,
    OSD_CONFIG_LANGUAGE_MASK = 0x1fu << OSD_CONFIG_LANGUAGE_SHIFT,
    // Minutes from UTC, as an 11-bit signed field.
    OSD_CONFIG_TIME_ZONE_SHIFT = 21,
    OSD_CONFIG_TIME_ZONE_MASK = 0x7ffu << OSD_CONFIG_TIME_ZONE_SHIFT,
    // Nonzero tells games to read the language field.
    OSD_CONFIG_VERSION = 1,

    // Byte 1 of the second configuration area.
    OSD_CONFIG2_CLOCK_OFFSET = 1,
    OSD_CONFIG2_RESERVED_MASK = 0xf,
    OSD_CONFIG2_DAYLIGHT_SAVING = 1u << 4,
    OSD_CONFIG2_TIME_FORMAT_SHIFT = 5,
    OSD_CONFIG2_DATE_FORMAT_SHIFT = 6,
};

static constexpr TextKey language_names[] =
{
    "LANGUAGE_JAPANESE", "LANGUAGE_ENGLISH", "LANGUAGE_FRENCH", "LANGUAGE_SPANISH",
    "LANGUAGE_GERMAN", "LANGUAGE_ITALIAN", "LANGUAGE_DUTCH", "LANGUAGE_PORTUGUESE",
};
static_assert(ARRAY_SIZE(language_names) == OSD_LANGUAGE_COUNT);

static constexpr TextKey time_format_names[] =
{
    "TIME_FORMAT_24_HOUR", "TIME_FORMAT_12_HOUR",
};
static_assert(ARRAY_SIZE(time_format_names) == OSD_TIME_FORMAT_COUNT);

static constexpr TextKey date_format_names[] =
{
    "DATE_FORMAT_YEAR_FIRST", "DATE_FORMAT_MONTH_FIRST", "DATE_FORMAT_DAY_FIRST",
};
static_assert(ARRAY_SIZE(date_format_names) == OSD_DATE_FORMAT_COUNT);

// UTC offsets in quarter hours, from UTC-12:00 to UTC+14:00.
static constexpr s8 time_zones[] =
{
    -48, -44, -40, -38, -36, -32, -28, -24, -20, -16, -14, -12, -8, -4, 0, 4, 8, 12, 14,
    16, 18, 20, 22, 23, 24, 26, 28, 32, 35, 36, 38, 40, 42, 44, 48, 51, 52, 56,
};

// Auto values: the time and date formats and zone each region uses.
static constexpr u8 time_format_24_hour = 0;
static constexpr u8 time_format_12_hour = 1;
static constexpr u8 date_format_year_first = 0;
static constexpr u8 date_format_month_first = 1;
static constexpr u8 date_format_day_first = 2;
static constexpr s32 japan_quarter_hours = 36; // UTC+09:00

static constexpr u8 ZoneValue(s32 quarter_hours)
{
    return static_cast<u8>(quarter_hours + OSD_TIME_ZONE_BIAS);
}

StringView GameLanguageName(GameLanguage language)
{
    return Tr(language_names[static_cast<u32>(language)]);
}

StringView TimeFormatName(u32 format)
{
    return Tr(time_format_names[format]);
}

StringView DateFormatName(u32 format)
{
    return Tr(date_format_names[format]);
}

u32 TimeZoneCount()
{
    return ARRAY_SIZE(time_zones);
}

u8 TimeZoneAt(u32 index)
{
    return ZoneValue(time_zones[index]);
}

u32 TimeZoneIndex(u8 zone)
{
    u32 utc = 0;

    for (u32 index = 0; index < ARRAY_SIZE(time_zones); ++index)
    {
        if (TimeZoneAt(index) == zone)
        {
            return index;
        }

        if (time_zones[index] == 0)
        {
            utc = index;
        }
    }

    return utc;
}

StringView TimeZoneName(u8 zone, char* buffer, usize capacity)
{
    const s32 quarter_hours = static_cast<s32>(zone) - OSD_TIME_ZONE_BIAS;
    const u32 minutes = static_cast<u32>(Absolute(quarter_hours)) * 15;
    const u32 hours = minutes / 60;
    const u32 rest = minutes % 60;
    char sign = '+';

    if (quarter_hours < 0)
    {
        sign = '-';
    }

    const char text[] =
    {
        'U', 'T', 'C', sign,
        static_cast<char>('0' + hours / 10), static_cast<char>('0' + hours % 10), ':',
        static_cast<char>('0' + rest / 10), static_cast<char>('0' + rest % 10),
    };

    usize size = 0;

    while (size < sizeof(text) && size + 1 < capacity)
    {
        buffer[size] = text[size];
        ++size;
    }

    buffer[size] = '\0';
    return StringView{ buffer, size };
}

GameConfig ResolveGameConfig(u32 settings, char region_code)
{
    GameConfig config =
    {
        .m_language = GameLanguage::English,
        .m_aspect = static_cast<u8>(osd_setting_get(settings, OSD_SETTING_ASPECT_MASK,
                                                    OSD_SETTING_ASPECT_SHIFT)),
        .m_time_format = time_format_24_hour,
        .m_date_format = date_format_day_first,
        .m_time_zone = ZoneValue(0),
        .m_daylight_saving = (settings & OSD_SETTING_DAYLIGHT_SAVING) != 0,
    };

    switch (region_code)
    {
    case 'J':
        config.m_language = GameLanguage::Japanese;
        config.m_date_format = date_format_year_first;
        config.m_time_zone = ZoneValue(japan_quarter_hours);
        break;
    case 'A':
        config.m_time_format = time_format_12_hour;
        config.m_date_format = date_format_month_first;
        break;
    default:
        break;
    }

    const u32 language = osd_setting_get(settings, OSD_SETTING_LANGUAGE_MASK,
                                         OSD_SETTING_LANGUAGE_SHIFT);
    const u32 time_format = osd_setting_get(settings, OSD_SETTING_TIME_FORMAT_MASK,
                                            OSD_SETTING_TIME_FORMAT_SHIFT);
    const u32 date_format = osd_setting_get(settings, OSD_SETTING_DATE_FORMAT_MASK,
                                            OSD_SETTING_DATE_FORMAT_SHIFT);
    const u32 time_zone = osd_setting_get(settings, OSD_SETTING_TIME_ZONE_MASK,
                                          OSD_SETTING_TIME_ZONE_SHIFT);

    if (language < OSD_LANGUAGE_COUNT)
    {
        config.m_language = static_cast<GameLanguage>(language);
    }

    if (time_format < OSD_TIME_FORMAT_COUNT)
    {
        config.m_time_format = static_cast<u8>(time_format);
    }

    if (date_format < OSD_DATE_FORMAT_COUNT)
    {
        config.m_date_format = static_cast<u8>(date_format);
    }

    if (time_zone <= OSD_TIME_ZONE_LIMIT)
    {
        config.m_time_zone = static_cast<u8>(time_zone);
    }

    return config;
}

void ApplyGameConfig(const GameConfig& game)
{
    const s32 minutes = (static_cast<s32>(game.m_time_zone) - OSD_TIME_ZONE_BIAS) * 15;
    u32 config = ee_kernel_get_osd_config();
    config &= ~(OSD_CONFIG_SCREEN_MASK | OSD_CONFIG_NON_JAPANESE | OSD_CONFIG_VERSION_MASK
                | OSD_CONFIG_LANGUAGE_MASK | OSD_CONFIG_TIME_ZONE_MASK);
    config |= (static_cast<u32>(game.m_aspect) << OSD_CONFIG_SCREEN_SHIFT) & OSD_CONFIG_SCREEN_MASK;
    config |= OSD_CONFIG_VERSION << OSD_CONFIG_VERSION_SHIFT;
    config |= static_cast<u32>(game.m_language) << OSD_CONFIG_LANGUAGE_SHIFT;
    config |= (static_cast<u32>(minutes) << OSD_CONFIG_TIME_ZONE_SHIFT) & OSD_CONFIG_TIME_ZONE_MASK;

    if (game.m_language != GameLanguage::Japanese)
    {
        config |= OSD_CONFIG_NON_JAPANESE;
    }

    ee_kernel_set_osd_config(config);

    u8 clock = 0;
    ee_kernel_get_osd_config2(&clock, 1, OSD_CONFIG2_CLOCK_OFFSET);
    clock &= OSD_CONFIG2_RESERVED_MASK;
    clock |= game.m_time_format << OSD_CONFIG2_TIME_FORMAT_SHIFT;
    clock |= game.m_date_format << OSD_CONFIG2_DATE_FORMAT_SHIFT;

    if (game.m_daylight_saving)
    {
        clock |= OSD_CONFIG2_DAYLIGHT_SAVING;
    }

    ee_kernel_set_osd_config2(&clock, 1, OSD_CONFIG2_CLOCK_OFFSET);
    log_info("Game config: language %u, screen %u, OSD config %08x, clock byte %02x",
             static_cast<u32>(game.m_language), static_cast<u32>(game.m_aspect), config,
             static_cast<u32>(clock));
}
