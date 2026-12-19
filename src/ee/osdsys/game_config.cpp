// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/game_config.hpp>

#include <common/log.h>
#include <ipc/osd_status.h>
#include <ee/shared/kernel.h>

// System configuration word fields, from the documented OSD config layout.
enum : u32
{
    OSD_CONFIG_SCREEN_SHIFT = 1,
    OSD_CONFIG_SCREEN_MASK = 3u << OSD_CONFIG_SCREEN_SHIFT,
    OSD_CONFIG_NON_JAPANESE = 1u << 4,
    OSD_CONFIG_VERSION_SHIFT = 13,
    OSD_CONFIG_VERSION_MASK = 7u << OSD_CONFIG_VERSION_SHIFT,
    OSD_CONFIG_LANGUAGE_SHIFT = 16,
    OSD_CONFIG_LANGUAGE_MASK = 0x1fu << OSD_CONFIG_LANGUAGE_SHIFT,
    // Nonzero tells games to read the language field.
    OSD_CONFIG_VERSION = 1,
};

static constexpr StringView language_names[] =
{
    "Japanese", "English", "French", "Spanish", "German", "Italian", "Dutch", "Portuguese",
};
static_assert(ARRAY_SIZE(language_names) == OSD_LANGUAGE_COUNT);

StringView GameLanguageName(GameLanguage language)
{
    return language_names[static_cast<u32>(language)];
}

GameLanguage ResolveGameLanguage(u8 setting, char region_code)
{
    if (setting < OSD_LANGUAGE_COUNT)
    {
        return static_cast<GameLanguage>(setting);
    }

    if (region_code == 'J')
    {
        return GameLanguage::Japanese;
    }

    return GameLanguage::English;
}

void ApplyGameConfig(GameLanguage language, u8 aspect)
{
    u32 config = ee_kernel_get_osd_config();
    config &= ~(OSD_CONFIG_SCREEN_MASK | OSD_CONFIG_NON_JAPANESE | OSD_CONFIG_VERSION_MASK
                | OSD_CONFIG_LANGUAGE_MASK);
    config |= (static_cast<u32>(aspect) << OSD_CONFIG_SCREEN_SHIFT) & OSD_CONFIG_SCREEN_MASK;
    config |= OSD_CONFIG_VERSION << OSD_CONFIG_VERSION_SHIFT;
    config |= static_cast<u32>(language) << OSD_CONFIG_LANGUAGE_SHIFT;

    if (language != GameLanguage::Japanese)
    {
        config |= OSD_CONFIG_NON_JAPANESE;
    }

    ee_kernel_set_osd_config(config);
    log_info("Game language %s, screen type %u, OSD config %08x",
             GameLanguageName(language).Data(), static_cast<u32>(aspect), config);
}
