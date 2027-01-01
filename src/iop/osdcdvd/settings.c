// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/strings.h>
#include <ipc/osd_status.h>
#include <iop/sysclib/sysclib.h>
#include <iop/shared/cdvd_scmd.h>

enum
{
    CONFIG_OPEN = 0x40,
    CONFIG_READ = 0x41,
    CONFIG_WRITE = 0x42,
    CONFIG_CLOSE = 0x43,
    CONFIG_AREA = 2,
    CONFIG_BLOCK_COUNT = 7,
    CONFIG_BLOCK_SIZE = 16,
};

// TealBios settings block: 'TBOS' tag, version, setting flags, one byte per
// game setting (0xff for auto), zero padding, and a checksum in the last byte.
enum
{
    SETTINGS_VERSION = 4,
    SETTINGS_FLAGS = 5,
    SETTINGS_LANGUAGE = 6,
    SETTINGS_ASPECT = 7,
    SETTINGS_TIME_FORMAT = 8,
    SETTINGS_DATE_FORMAT = 9,
    SETTINGS_TIME_ZONE = 10,
    SETTINGS_DAYLIGHT_SAVING = 11,
    SETTINGS_ACCENT = 12,
    SETTINGS_BUTTONS = 13,
    SETTINGS_ACCESSIBILITY = 14,
    SETTINGS_PADDING = 15,
    SETTINGS_AUTO = 0xff,

    // Each version added settings; older blocks get the new ones turned on.
    SETTINGS_VERSION_STARTUP = 1,
    SETTINGS_VERSION_MENU_EFFECTS = 2,
    SETTINGS_VERSION_AMBIENT_SOUND = 3,
    SETTINGS_VERSION_GAME_LANGUAGE = 4,
    SETTINGS_VERSION_GAME_ASPECT = 5,
    SETTINGS_VERSION_GAME_CLOCK = 6,
    SETTINGS_VERSION_ACCENT = 7,
    SETTINGS_VERSION_BUTTONS = 8,
    SETTINGS_VERSION_ACCESSIBILITY = 9,
    SETTINGS_VERSION_CURRENT = SETTINGS_VERSION_ACCESSIBILITY,
};

static const char settings_tag[] = "TBOS";

enum
{
    SETTINGS_TAG_SIZE = sizeof(settings_tag) - 1,
};

static bool status_command(u8 number, const u8 *input, u32 size)
{
    u8 status;
    return cdvd_s_command(number, input, size, &status, 1) && status == 0;
}

static bool read_config(u8 blocks[CONFIG_BLOCK_COUNT][CONFIG_BLOCK_SIZE])
{
    const u8 request[] = {0, CONFIG_AREA, CONFIG_BLOCK_COUNT};

    if (!status_command(CONFIG_OPEN, request, sizeof(request)))
    {
        return false;
    }

    bool read = true;

    for (u32 index = 0; read && index < CONFIG_BLOCK_COUNT; ++index)
    {
        read = cdvd_s_command(CONFIG_READ, nullptr, 0, blocks[index], CONFIG_BLOCK_SIZE);
    }

    return status_command(CONFIG_CLOSE, nullptr, 0) && read;
}

static bool is_blank(const u8* block)
{
    const u8 fill = block[0];

    if (fill != 0 && fill != 0xff)
    {
        return false;
    }

    for (u32 index = 1; index < CONFIG_BLOCK_SIZE; ++index)
    {
        if (block[index] != fill)
        {
            return false;
        }
    }

    return true;
}

static u8 checksum(const u8* block)
{
    u8 sum = 0;

    for (u32 index = 0; index < CONFIG_BLOCK_SIZE - 1; ++index)
    {
        sum += block[index];
    }

    return sum;
}

static bool has_settings_tag(const u8* block)
{
    return string_starts_with((const char *)block, settings_tag);
}

static bool is_language(u32 language)
{
    return language < OSD_LANGUAGE_COUNT;
}

static bool is_aspect(u32 aspect)
{
    return aspect == OSD_ASPECT_STANDARD || aspect == OSD_ASPECT_WIDESCREEN;
}

static bool is_time_format(u32 format)
{
    return format < OSD_TIME_FORMAT_COUNT;
}

static bool is_date_format(u32 format)
{
    return format < OSD_DATE_FORMAT_COUNT;
}

static bool is_time_zone(u32 zone)
{
    return zone <= OSD_TIME_ZONE_LIMIT;
}

static bool is_accent(u32 accent)
{
    return accent < OSD_ACCENT_COUNT;
}

static bool is_button_style(u32 style)
{
    return style < OSD_BUTTONS_COUNT;
}

static bool is_accessibility(u32 value)
{
    return value <= OSD_ACCESSIBILITY_LIMIT;
}

static bool is_switch(u32 value)
{
    return value <= 1;
}

// A game setting's block byte and its field in the settings word. Blocks
// older than the field's version get the default.
typedef struct settings_field
{
    u8 offset;
    u8 version;
    u8 shift;
    u8 auto_value; // The field value for auto, or 0 when there is no auto.
    u32 mask;
    bool (*valid)(u32 value);
} settings_field;

static const settings_field settings_fields[] =
{
    {SETTINGS_LANGUAGE, SETTINGS_VERSION_GAME_LANGUAGE, OSD_SETTING_LANGUAGE_SHIFT,
     OSD_LANGUAGE_AUTO, OSD_SETTING_LANGUAGE_MASK, is_language},
    {SETTINGS_ASPECT, SETTINGS_VERSION_GAME_ASPECT, OSD_SETTING_ASPECT_SHIFT,
     0, OSD_SETTING_ASPECT_MASK, is_aspect},
    {SETTINGS_TIME_FORMAT, SETTINGS_VERSION_GAME_CLOCK, OSD_SETTING_TIME_FORMAT_SHIFT,
     OSD_TIME_FORMAT_AUTO, OSD_SETTING_TIME_FORMAT_MASK, is_time_format},
    {SETTINGS_DATE_FORMAT, SETTINGS_VERSION_GAME_CLOCK, OSD_SETTING_DATE_FORMAT_SHIFT,
     OSD_DATE_FORMAT_AUTO, OSD_SETTING_DATE_FORMAT_MASK, is_date_format},
    {SETTINGS_TIME_ZONE, SETTINGS_VERSION_GAME_CLOCK, OSD_SETTING_TIME_ZONE_SHIFT,
     OSD_TIME_ZONE_AUTO, OSD_SETTING_TIME_ZONE_MASK, is_time_zone},
    {SETTINGS_DAYLIGHT_SAVING, SETTINGS_VERSION_GAME_CLOCK, OSD_SETTING_DAYLIGHT_SAVING_SHIFT,
     0, OSD_SETTING_DAYLIGHT_SAVING, is_switch},
    {SETTINGS_ACCENT, SETTINGS_VERSION_ACCENT, OSD_SETTING_ACCENT_SHIFT,
     0, OSD_SETTING_ACCENT_MASK, is_accent},
    {SETTINGS_BUTTONS, SETTINGS_VERSION_BUTTONS, OSD_SETTING_BUTTONS_SHIFT,
     0, OSD_SETTING_BUTTONS_MASK, is_button_style},
    {SETTINGS_ACCESSIBILITY, SETTINGS_VERSION_ACCESSIBILITY, OSD_SETTING_ACCESSIBILITY_SHIFT,
     0, OSD_SETTING_ACCESSIBILITY_MASK, is_accessibility},
};

static bool field_accepts(const settings_field* field, u32 value)
{
    return field->valid(value) || (field->auto_value != 0 && value == field->auto_value);
}

static u8 field_to_byte(const settings_field* field, u32 settings)
{
    const u32 value = osd_setting_get(settings, field->mask, field->shift);

    if (field->auto_value != 0 && value == field->auto_value)
    {
        return SETTINGS_AUTO;
    }

    return (u8)value;
}

static u32 byte_to_field(const settings_field* field, u8 value)
{
    if (field->auto_value != 0 && value == SETTINGS_AUTO)
    {
        return field->auto_value;
    }

    return value;
}

static bool has_settings(const u8* block)
{
    const u32 startup_flags = OSD_SETTING_AUTO_BOOT | OSD_SETTING_PLAY_INTRO;
    const u32 version = block[SETTINGS_VERSION];
    u32 allowed = OSD_SETTING_FLAG_MASK;

    if (version == SETTINGS_VERSION_STARTUP)
    {
        allowed = startup_flags;
    }
    else if (version == SETTINGS_VERSION_MENU_EFFECTS)
    {
        allowed = startup_flags | OSD_SETTING_MENU_EFFECTS;
    }

    if (!has_settings_tag(block) || version < SETTINGS_VERSION_STARTUP
        || version > SETTINGS_VERSION_CURRENT || (block[SETTINGS_FLAGS] & ~allowed) != 0
        || checksum(block) != block[CONFIG_BLOCK_SIZE - 1])
    {
        return false;
    }

    for (u32 index = 0; index < ARRAY_SIZE(settings_fields); ++index)
    {
        const settings_field* field = &settings_fields[index];

        if (version >= field->version
            && !field_accepts(field, byte_to_field(field, block[field->offset])))
        {
            return false;
        }
    }

    return true;
}

static bool accepts_settings(u32 settings)
{
    if ((settings & ~OSD_SETTING_MASK) != 0)
    {
        return false;
    }

    for (u32 index = 0; index < ARRAY_SIZE(settings_fields); ++index)
    {
        const settings_field* field = &settings_fields[index];

        if (!field_accepts(field, osd_setting_get(settings, field->mask, field->shift)))
        {
            return false;
        }
    }

    return true;
}

static u32 block_settings(const u8* block)
{
    const u32 version = block[SETTINGS_VERSION];
    u32 settings = block[SETTINGS_FLAGS];

    if (version == SETTINGS_VERSION_STARTUP)
    {
        settings |= OSD_SETTING_MENU_EFFECTS | OSD_SETTING_AMBIENT_SOUND;
    }
    else if (version == SETTINGS_VERSION_MENU_EFFECTS && (settings & OSD_SETTING_MENU_EFFECTS))
    {
        settings |= OSD_SETTING_AMBIENT_SOUND;
    }

    for (u32 index = 0; index < ARRAY_SIZE(settings_fields); ++index)
    {
        const settings_field* field = &settings_fields[index];
        u32 value = osd_setting_get(OSD_SETTING_DEFAULTS, field->mask, field->shift);

        if (version >= field->version)
        {
            value = byte_to_field(field, block[field->offset]);
        }

        settings = osd_setting_set(settings, field->mask, field->shift, value);
    }

    return settings;
}

static void store_settings(u8* block, u32 settings)
{
    memcpy(block, settings_tag, SETTINGS_TAG_SIZE);
    block[SETTINGS_VERSION] = SETTINGS_VERSION_CURRENT;
    block[SETTINGS_FLAGS] = settings & OSD_SETTING_FLAG_MASK;

    for (u32 index = 0; index < ARRAY_SIZE(settings_fields); ++index)
    {
        block[settings_fields[index].offset] = field_to_byte(&settings_fields[index], settings);
    }

    for (u32 index = SETTINGS_PADDING; index < CONFIG_BLOCK_SIZE - 1; ++index)
    {
        block[index] = 0;
    }

    block[CONFIG_BLOCK_SIZE - 1] = checksum(block);
}

// A current-version block that already holds exactly these settings.
static bool holds_settings(const u8* block, u32 settings)
{
    return has_settings(block) && block[SETTINGS_VERSION] == SETTINGS_VERSION_CURRENT
        && block_settings(block) == settings;
}

u32 osd_disc_settings_rpc(int function, const u32 *words, u32 size)
{
    if (size != sizeof(u32))
    {
        return 0;
    }

    const u32 input = words[0];

    u8 blocks[CONFIG_BLOCK_COUNT][CONFIG_BLOCK_SIZE];

    if (!read_config(blocks))
    {
        return 0;
    }

    // Keep the earlier area-2 blocks byte-for-byte intact. Claim the final
    // block only when it is blank or already contains our settings record.
    u8* block = blocks[CONFIG_BLOCK_COUNT - 1];

    if (function == OSD_DISC_READ_SETTINGS)
    {
        if (has_settings(block))
        {
            return OSD_SETTINGS_OK | block_settings(block);
        }

        if (is_blank(block))
        {
            return OSD_SETTINGS_OK | OSD_SETTING_DEFAULTS;
        }

        return 0;
    }

    const bool block_writable = is_blank(block) || has_settings(block);

    if (function != OSD_DISC_WRITE_SETTINGS || !accepts_settings(input) || !block_writable)
    {
        return 0;
    }

    if (holds_settings(block, input))
    {
        return OSD_SETTINGS_OK | input;
    }

    store_settings(block, input);

    const u8 request[] = {1, CONFIG_AREA, CONFIG_BLOCK_COUNT};

    if (!status_command(CONFIG_OPEN, request, sizeof(request)))
    {
        return 0;
    }

    bool written = true;

    for (u32 index = 0; written && index < CONFIG_BLOCK_COUNT; ++index)
    {
        written = status_command(CONFIG_WRITE, blocks[index], CONFIG_BLOCK_SIZE);
    }

    const bool closed = status_command(CONFIG_CLOSE, nullptr, 0);

    if (!closed || !written)
    {
        return 0;
    }

    if (!read_config(blocks))
    {
        return 0;
    }

    const bool verified = holds_settings(block, input);

    if (!verified)
    {
        return 0;
    }

    return OSD_SETTINGS_OK | input;
}
