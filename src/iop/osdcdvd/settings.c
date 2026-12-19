// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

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

// TealBios settings block: 'TBOS' tag, version, setting flags, game language,
// zero padding, and a checksum in the last byte.
enum
{
    SETTINGS_VERSION = 4,
    SETTINGS_FLAGS = 5,
    SETTINGS_LANGUAGE = 6,
    SETTINGS_PADDING = 7,

    // Each version added settings; older blocks get the new ones turned on.
    SETTINGS_VERSION_STARTUP = 1,
    SETTINGS_VERSION_MENU_EFFECTS = 2,
    SETTINGS_VERSION_AMBIENT_SOUND = 3,
    SETTINGS_VERSION_GAME_LANGUAGE = 4,
    SETTINGS_VERSION_CURRENT = SETTINGS_VERSION_GAME_LANGUAGE,
};

static const char settings_tag[4] = {'T', 'B', 'O', 'S'};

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
    return memcmp(block, settings_tag, sizeof(settings_tag)) == 0;
}

static bool is_language(u32 language)
{
    return language < OSD_LANGUAGE_COUNT || language == OSD_LANGUAGE_AUTO;
}

static bool has_settings(const u8* block)
{
    const u32 startup_flags = OSD_SETTING_AUTO_BOOT | OSD_SETTING_PLAY_INTRO;
    const u32 version = block[SETTINGS_VERSION];
    u32 allowed = OSD_SETTING_MASK & OSD_SETTING_FLAG_MASK;

    if (version == SETTINGS_VERSION_STARTUP)
    {
        allowed = startup_flags;
    }
    else if (version == SETTINGS_VERSION_MENU_EFFECTS)
    {
        allowed = startup_flags | OSD_SETTING_MENU_EFFECTS;
    }

    return has_settings_tag(block) && version >= SETTINGS_VERSION_STARTUP && version <= SETTINGS_VERSION_CURRENT
        && (block[SETTINGS_FLAGS] & ~allowed) == 0
        && (version < SETTINGS_VERSION_GAME_LANGUAGE || is_language(block[SETTINGS_LANGUAGE]))
        && checksum(block) == block[CONFIG_BLOCK_SIZE - 1];
}

static u32 settings_language(u32 settings)
{
    return (settings & OSD_SETTING_LANGUAGE_MASK) >> OSD_SETTING_LANGUAGE_SHIFT;
}

// A current-version block that already holds exactly these settings.
static bool holds_settings(const u8* block, u32 settings)
{
    return has_settings(block) && block[SETTINGS_VERSION] == SETTINGS_VERSION_CURRENT
        && block[SETTINGS_FLAGS] == (settings & OSD_SETTING_FLAG_MASK)
        && block[SETTINGS_LANGUAGE] == settings_language(settings);
}

u32 osd_disc_settings_rpc(int function, u32 input)
{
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
            u32 options = block[SETTINGS_FLAGS];
            u32 language = OSD_LANGUAGE_AUTO;

            if (block[SETTINGS_VERSION] >= SETTINGS_VERSION_GAME_LANGUAGE)
            {
                language = block[SETTINGS_LANGUAGE];
            }

            options |= language << OSD_SETTING_LANGUAGE_SHIFT;

            if (block[SETTINGS_VERSION] == SETTINGS_VERSION_STARTUP)
            {
                options |= OSD_SETTING_MENU_EFFECTS | OSD_SETTING_AMBIENT_SOUND;
            }
            else if (block[SETTINGS_VERSION] == SETTINGS_VERSION_MENU_EFFECTS && (options & OSD_SETTING_MENU_EFFECTS))
            {
                options |= OSD_SETTING_AMBIENT_SOUND;
            }

            return OSD_SETTINGS_OK | options;
        }

        if (is_blank(block))
        {
            return OSD_SETTINGS_OK | OSD_SETTING_DEFAULTS;
        }

        return 0;
    }

    const bool block_writable = is_blank(block) || has_settings(block);

    if (function != OSD_DISC_WRITE_SETTINGS || (input & ~OSD_SETTING_MASK) != 0
        || !is_language(settings_language(input)) || !block_writable)
    {
        return 0;
    }

    if (holds_settings(block, input))
    {
        return OSD_SETTINGS_OK | input;
    }

    memcpy(block, settings_tag, sizeof(settings_tag));

    block[SETTINGS_VERSION] = SETTINGS_VERSION_CURRENT;
    block[SETTINGS_FLAGS] = input & OSD_SETTING_FLAG_MASK;
    block[SETTINGS_LANGUAGE] = settings_language(input);

    for (u32 index = SETTINGS_PADDING; index < CONFIG_BLOCK_SIZE - 1; ++index)
    {
        block[index] = 0;
    }

    block[CONFIG_BLOCK_SIZE - 1] = checksum(block);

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
