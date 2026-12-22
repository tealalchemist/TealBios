// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

enum
{
    OSD_PAD_SERVICE = 0x80005450,
    OSD_DISC_SERVICE = 0x80005444,
    OSD_STATUS_SET_DESTINATION = 0,
    OSD_DISC_READ_SETTINGS = 1,
    OSD_DISC_WRITE_SETTINGS = 2,
    OSD_SETTING_AUTO_BOOT = 1,
    OSD_SETTING_PLAY_INTRO = 2,
    OSD_SETTING_MENU_EFFECTS = 4,
    OSD_SETTING_AMBIENT_SOUND = 8,
    OSD_SETTING_FLAG_MASK = 0xf,

    // Game settings, each a field of the settings word. A field of all ones
    // means auto: OSDSYS picks a value from the BIOS region.
    // Language: a language code.
    OSD_SETTING_LANGUAGE_SHIFT = 4,
    OSD_SETTING_LANGUAGE_MASK = 0xf << OSD_SETTING_LANGUAGE_SHIFT,
    OSD_LANGUAGE_AUTO = 0xf,
    OSD_LANGUAGE_COUNT = 8,
    // Aspect ratio, as the system configuration's screen type.
    OSD_SETTING_ASPECT_SHIFT = 8,
    OSD_SETTING_ASPECT_MASK = 3 << OSD_SETTING_ASPECT_SHIFT,
    OSD_ASPECT_STANDARD = 0,
    OSD_ASPECT_WIDESCREEN = 2,
    // Time format: 0 for 24-hour, 1 for 12-hour.
    OSD_SETTING_TIME_FORMAT_SHIFT = 10,
    OSD_SETTING_TIME_FORMAT_MASK = 3 << OSD_SETTING_TIME_FORMAT_SHIFT,
    OSD_TIME_FORMAT_COUNT = 2,
    OSD_TIME_FORMAT_AUTO = 3,
    // Date format: 0 YYYY/MM/DD, 1 MM/DD/YYYY, 2 DD/MM/YYYY.
    OSD_SETTING_DATE_FORMAT_SHIFT = 12,
    OSD_SETTING_DATE_FORMAT_MASK = 3 << OSD_SETTING_DATE_FORMAT_SHIFT,
    OSD_DATE_FORMAT_COUNT = 3,
    OSD_DATE_FORMAT_AUTO = 3,
    OSD_SETTING_DAYLIGHT_SAVING_SHIFT = 14,
    OSD_SETTING_DAYLIGHT_SAVING = 1 << OSD_SETTING_DAYLIGHT_SAVING_SHIFT,
    // Time zone: the UTC offset in quarter hours, plus 48 (UTC-12:00 is 0).
    OSD_SETTING_TIME_ZONE_SHIFT = 16,
    OSD_SETTING_TIME_ZONE_MASK = 0x7f << OSD_SETTING_TIME_ZONE_SHIFT,
    OSD_TIME_ZONE_BIAS = 48,
    OSD_TIME_ZONE_LIMIT = 104, // UTC+14:00
    OSD_TIME_ZONE_AUTO = 0x7f,
    // Menu accent colour: an index into OSDSYS's palette, 0 for teal.
    OSD_SETTING_ACCENT_SHIFT = 24,
    OSD_SETTING_ACCENT_MASK = 7 << OSD_SETTING_ACCENT_SHIFT,
    OSD_ACCENT_COUNT = 7,
    // Button prompts in the menu hints: PlayStation or Xbox symbols.
    OSD_SETTING_BUTTONS_SHIFT = 27,
    OSD_SETTING_BUTTONS_MASK = 1 << OSD_SETTING_BUTTONS_SHIFT,
    OSD_BUTTONS_PLAYSTATION = 0,
    OSD_BUTTONS_XBOX = 1,
    OSD_BUTTONS_COUNT = 2,
    // Accessibility switches.
    OSD_SETTING_ACCESSIBILITY_SHIFT = 28,
    OSD_SETTING_REDUCED_MOTION = 1 << OSD_SETTING_ACCESSIBILITY_SHIFT,
    OSD_SETTING_HIGH_CONTRAST = 2 << OSD_SETTING_ACCESSIBILITY_SHIFT,
    OSD_SETTING_ACCESSIBILITY_MASK = 3 << OSD_SETTING_ACCESSIBILITY_SHIFT,
    OSD_ACCESSIBILITY_LIMIT = 3,

    OSD_SETTING_DEFAULTS = OSD_SETTING_PLAY_INTRO | OSD_SETTING_MENU_EFFECTS
                         | OSD_SETTING_AMBIENT_SOUND
                         | (OSD_LANGUAGE_AUTO << OSD_SETTING_LANGUAGE_SHIFT)
                         | (OSD_TIME_FORMAT_AUTO << OSD_SETTING_TIME_FORMAT_SHIFT)
                         | (OSD_DATE_FORMAT_AUTO << OSD_SETTING_DATE_FORMAT_SHIFT)
                         | (OSD_TIME_ZONE_AUTO << OSD_SETTING_TIME_ZONE_SHIFT),
    OSD_SETTING_MASK = OSD_SETTING_FLAG_MASK | OSD_SETTING_LANGUAGE_MASK
                     | OSD_SETTING_ASPECT_MASK | OSD_SETTING_TIME_FORMAT_MASK
                     | OSD_SETTING_DATE_FORMAT_MASK | OSD_SETTING_DAYLIGHT_SAVING
                     | OSD_SETTING_TIME_ZONE_MASK | OSD_SETTING_ACCENT_MASK
                     | OSD_SETTING_BUTTONS_MASK | OSD_SETTING_ACCESSIBILITY_MASK,
    OSD_SETTINGS_OK = 1u << 31,
    OSD_PAD_CONNECTED = 1u << 16,
    // A controller is in port 2. OSDSYS only shows it; port 1 drives the menu.
    OSD_PAD2_CONNECTED = 1u << 17,
    OSD_DISC_READY = 1,
};

// Reads or replaces one field of the settings word.
static inline u32 osd_setting_get(u32 settings, u32 mask, u32 shift)
{
    return (settings & mask) >> shift;
}

static inline u32 osd_setting_set(u32 settings, u32 mask, u32 shift, u32 value)
{
    return (settings & ~mask) | ((value << shift) & mask);
}

typedef struct osd_status_packet
{
    u32 sequence;
    u32 first;
    u32 second;
    u32 end_sequence;
} osd_status_packet;

STATIC_ASSERT(sizeof(osd_status_packet) == 16, "OSD status DMA packet size changed");
