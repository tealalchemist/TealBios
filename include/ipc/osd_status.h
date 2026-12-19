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
    OSD_SETTING_FLAG_MASK = 0xff,
    // Bits 8-15 hold the game language: a language code, or auto.
    OSD_SETTING_LANGUAGE_SHIFT = 8,
    OSD_SETTING_LANGUAGE_MASK = 0xff << OSD_SETTING_LANGUAGE_SHIFT,
    OSD_LANGUAGE_AUTO = 0xff,
    OSD_LANGUAGE_COUNT = 8,
    // Bits 16-23 hold the game aspect ratio, as the system configuration's
    // screen type: 0 for standard (4:3), 2 for widescreen (16:9).
    OSD_SETTING_ASPECT_SHIFT = 16,
    OSD_SETTING_ASPECT_MASK = 0xff << OSD_SETTING_ASPECT_SHIFT,
    OSD_ASPECT_STANDARD = 0,
    OSD_ASPECT_WIDESCREEN = 2,
    OSD_SETTING_DEFAULTS = OSD_SETTING_PLAY_INTRO | OSD_SETTING_MENU_EFFECTS
                         | OSD_SETTING_AMBIENT_SOUND
                         | (OSD_LANGUAGE_AUTO << OSD_SETTING_LANGUAGE_SHIFT),
    OSD_SETTING_MASK = OSD_SETTING_AUTO_BOOT | OSD_SETTING_PLAY_INTRO | OSD_SETTING_MENU_EFFECTS
                     | OSD_SETTING_AMBIENT_SOUND | OSD_SETTING_LANGUAGE_MASK
                     | OSD_SETTING_ASPECT_MASK,
    OSD_SETTINGS_OK = 1u << 31,
    OSD_PAD_CONNECTED = 1u << 16,
    // A controller is in port 2. OSDSYS only shows it; port 1 drives the menu.
    OSD_PAD2_CONNECTED = 1u << 17,
    OSD_DISC_READY = 1,
};

typedef struct osd_status_packet
{
    u32 sequence;
    u32 first;
    u32 second;
    u32 end_sequence;
} osd_status_packet;

STATIC_ASSERT(sizeof(osd_status_packet) == 16, "OSD status DMA packet size changed");
