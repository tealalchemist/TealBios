// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/ui_text.hpp>
#include <ee/osdsys/osd_scene.hpp>

// Hint text pieces, joined with OSD_HINT_GAP.
#define HINT_BACK OSD_HINT_CIRCLE " Back"

struct TextEntry
{
    TextKey m_key;
    StringView m_text;
};

static constexpr TextEntry english[] =
{
    { "MEMORY_CARDS", "Memory Cards" },
    { "SETTINGS", "Settings" },
    { "READING", "Reading..." },
    { "NO_DISC", "No Disc" },
    { "NO_DISC_DETAIL", "No disc is inserted." },
    { "UNSUPPORTED_DISC", "Unsupported Disc" },
    { "UNSUPPORTED_DISC_TYPE", "This disc type is not supported." },
    { "UNSUPPORTED_PS1_DISC", "PS1 discs are not supported." },
    { "UNSUPPORTED_AUDIO_CD", "Audio CDs are not supported." },
    { "UNSUPPORTED_VIDEO_DVD", "Video DVDs are not supported." },
    { "BOOT_DISC", "Boot Disc" },
    { "NO_BOOT_PROGRAM", "This disc has no valid boot program." },
    { "LAUNCH_FAILED", "Unable to load program." },

    { "HINT_SELECT", OSD_HINT_CROSS " Select" },
    { "HINT_SELECT_BACK", OSD_HINT_CROSS " Select" OSD_HINT_GAP HINT_BACK },
    { "HINT_BACK", HINT_BACK },
    { "HINT_ICON", OSD_HINT_STICK " Rotate" OSD_HINT_GAP OSD_HINT_ZOOM " Zoom" },
    { "HINT_SAVES", OSD_HINT_CROSS " Details" OSD_HINT_GAP OSD_HINT_SLOTS " Switch Slot"
                         OSD_HINT_GAP HINT_BACK },
    { "HINT_EMPTY_SLOT", OSD_HINT_SLOTS " Switch Slot" OSD_HINT_GAP HINT_BACK },
    { "HINT_SAVE_DETAILS", OSD_HINT_TRIANGLE " Copy" OSD_HINT_GAP OSD_HINT_SQUARE " Delete"
                               OSD_HINT_GAP HINT_BACK },
    { "HINT_OK", OSD_HINT_CROSS " OK" },

    { "SETTINGS_SAVE_FAILED", "Could not save settings" },
    { "SETTING_AUTO_BOOT", "Auto Boot" },
    { "SETTING_PLAY_INTRO", "Play Startup Animation" },
    { "SETTING_AUDIO", "Audio" },
    { "SETTING_AMBIENT_SOUND", "Ambient Sound" },
    { "SETTING_MENU_EFFECTS", "Menu Sound Effects" },
    { "SETTING_ACCENT_COLOR", "Accent Color" },
    { "SETTING_BUTTON_PROMPTS", "Button Prompts" },
    { "SETTING_ACCESSIBILITY", "Accessibility" },
    { "SETTING_GAME_SETTINGS", "Game Settings" },
    { "SETTING_SYSTEM_INFO", "System Info" },
    { "SETTING_LANGUAGE", "Language" },
    { "SETTING_ASPECT", "Aspect Ratio" },
    { "SETTING_TIME_FORMAT", "Time Format" },
    { "SETTING_DATE_FORMAT", "Date Format" },
    { "SETTING_TIME_ZONE", "Time Zone" },
    { "SETTING_DAYLIGHT_SAVING", "Daylight Saving" },
    { "SETTING_REDUCED_MOTION", "Reduced Motion" },
    { "SETTING_HIGH_CONTRAST", "High Contrast" },
    { "DESCRIPTION_AUTO_BOOT",
      "Start the disc right away at startup.\nPress a button to stay in the menu." },
    { "DESCRIPTION_PLAY_INTRO", "Show the startup animation before the menu." },
    { "DESCRIPTION_AUDIO", "Ambient sound and menu sound effects." },
    { "DESCRIPTION_AMBIENT_SOUND", "Play the background ambience in the menus." },
    { "DESCRIPTION_MENU_EFFECTS", "Play sounds when moving and selecting in the menus." },
    { "DESCRIPTION_ACCENT_COLOR", "The color of the cube, its lights and the menu\nhighlights." },
    { "DESCRIPTION_BUTTON_PROMPTS", "The controller buttons shown in the menu hints." },
    { "DESCRIPTION_ACCESSIBILITY", "Motion and contrast options for the menus." },
    { "DESCRIPTION_GAME_SETTINGS",
      "Language, display and clock settings that games\nmay read." },
    { "DESCRIPTION_SYSTEM_INFO", "Version, build and licence details." },
    { "DESCRIPTION_LANGUAGE",
      "Games that offer more than one language may use\n"
      "this to choose one. Auto follows the BIOS region." },
    { "DESCRIPTION_ASPECT", "Games that support widescreen may use this\noption to start in 16:9." },
    { "DESCRIPTION_TIME_FORMAT", "Games that show the time may use this format." },
    { "DESCRIPTION_DATE_FORMAT",
      "Games that show dates, such as on saves, may use\nthis format." },
    { "DESCRIPTION_TIME_ZONE", "Games that show the time may use this to show\nyour local time." },
    { "DESCRIPTION_DAYLIGHT_SAVING",
      "Turn on while daylight saving time is in effect.\n"
      "Games may use this to show your local time." },
    { "DESCRIPTION_REDUCED_MOTION",
      "Keep the cube still and fade menus in place\ninstead of sliding them." },
    { "DESCRIPTION_HIGH_CONTRAST", "Draw menu text, hints and the connection\nindicator brighter." },
    { "OFF", "Off" },
    { "ON", "On" },
    { "LANGUAGE_AUTO", "Auto (#)" },
    { "LANGUAGE_JAPANESE", "Japanese" },
    { "LANGUAGE_ENGLISH", "English" },
    { "LANGUAGE_FRENCH", "French" },
    { "LANGUAGE_SPANISH", "Spanish" },
    { "LANGUAGE_GERMAN", "German" },
    { "LANGUAGE_ITALIAN", "Italian" },
    { "LANGUAGE_DUTCH", "Dutch" },
    { "LANGUAGE_PORTUGUESE", "Portuguese" },
    { "ASPECT_STANDARD", "Standard (4:3)" },
    { "ASPECT_WIDESCREEN", "Widescreen (16:9)" },
    { "TIME_FORMAT_24_HOUR", "24-Hour" },
    { "TIME_FORMAT_12_HOUR", "12-Hour" },
    { "DATE_FORMAT_YEAR_FIRST", "YYYY/MM/DD" },
    { "DATE_FORMAT_MONTH_FIRST", "MM/DD/YYYY" },
    { "DATE_FORMAT_DAY_FIRST", "DD/MM/YYYY" },
    { "ACCENT_TEAL", "Teal" },
    { "ACCENT_BLUE", "Blue" },
    { "ACCENT_PURPLE", "Purple" },
    { "ACCENT_PINK", "Pink" },
    { "ACCENT_AMBER", "Amber" },
    { "ACCENT_GREEN", "Green" },
    { "ACCENT_SILVER", "Silver" },

    { "INFO_VERSION", "Version" },
    { "INFO_REGION", "Region" },
    { "INFO_TYPE", "Type" },
    { "INFO_BUILD_DATE", "Build Date" },
    { "INFO_REVISION", "Revision" },
    { "INFO_VIDEO", "Video" },
    { "INFO_VIDEO_MODE", "640x480 progressive" },
    { "LICENCE_TEAL_BIOS", "TealBios is released under MIT-0." },
    { "LICENCE_FONT", "Zen Maru Gothic font: SIL Open Font License 1.1" },
    { "UNKNOWN", "Unknown" },
    { "REGION_JAPAN", "Japan" },
    { "REGION_NORTH_AMERICA", "North America" },
    { "REGION_EUROPE", "Europe" },
    { "REGION_ASIA", "Asia" },
    { "REGION_CHINA", "China" },
    { "TYPE_CONSOLE", "Console" },
    { "TYPE_DEVELOPMENT", "Development" },

    { "MEMORY_CARD", "Memory Card" },
    { "NO_SAVES", "No saves" },
    { "NO_MEMORY_CARD", "No memory card" },
    { "DELETE_QUESTION", "Delete this save?" },
    { "COPY_QUESTION", "Copy this save to Memory Card #?" },
    { "DELETE", "Delete" },
    { "COPY", "Copy" },
    { "CANCEL", "Cancel" },
    { "DELETING", "Deleting..." },
    { "COPYING", "Copying..." },
    { "SAVE_COPIED", "Copied to Memory Card #" },
    { "SAVE_DELETED", "Save deleted" },
    { "CARD_ERROR_NO_CARD", "No memory card in slot #" },
    { "CARD_ERROR_UNFORMATTED", "Memory Card # is not formatted" },
    { "CARD_ERROR_FULL", "Not enough space on Memory Card #" },
    { "CARD_ERROR_EXISTS", "Memory Card # already has this save" },
    { "CARD_ERROR_TOO_MANY_FILES", "This save has too many files to copy" },
    { "COPY_FAILED", "Could not copy the save" },
    { "DELETE_FAILED", "Could not delete the save" },
    { "SAVE_SIZE", "Size:" },
    { "SAVE_MODIFIED", "Last Modified:" },
    { "CARD_FREE", "Card Free:" },
    { "UNAVAILABLE", "Unavailable" },
    { "CHECKING", "Checking..." },
};

// A language's text, sorted by key hash so a lookup can search it.
template <usize Count>
struct TextTable
{
    u32 m_hashes[Count];
    StringView m_texts[Count];
};

template <usize Count>
static constexpr TextTable<Count> SortByHash(const TextEntry (&entries)[Count])
{
    TextTable<Count> table{};

    for (usize index = 0; index < Count; ++index)
    {
        const u32 hash = entries[index].m_key.m_hash;
        usize position = index;

        while (position > 0 && table.m_hashes[position - 1] > hash)
        {
            table.m_hashes[position] = table.m_hashes[position - 1];
            table.m_texts[position] = table.m_texts[position - 1];
            --position;
        }

        table.m_hashes[position] = hash;
        table.m_texts[position] = entries[index].m_text;
    }

    return table;
}

template <usize Count>
static constexpr bool HasUniqueHashes(const TextTable<Count>& table)
{
    for (usize index = 1; index < Count; ++index)
    {
        if (table.m_hashes[index - 1] == table.m_hashes[index])
        {
            return false;
        }
    }

    return true;
}

static constexpr auto english_table = SortByHash(english);
static_assert(HasUniqueHashes(english_table), "A text key is repeated or shares another's hash");

// The text stored for hash, or nullptr if the table has none.
template <usize Count>
static const StringView* FindText(const TextTable<Count>& table, u32 hash)
{
    usize first = 0;
    usize end = Count;

    while (first < end)
    {
        const usize middle = (first + end) / 2;

        if (table.m_hashes[middle] < hash)
        {
            first = middle + 1;
        }
        else
        {
            end = middle;
        }
    }

    if (first == Count || table.m_hashes[first] != hash)
    {
        return nullptr;
    }

    return &table.m_texts[first];
}

StringView Tr(TextKey key)
{
    const StringView* text = FindText(english_table, key.m_hash);

    if (text == nullptr)
    {
        return StringView{key.m_name};
    }

    return *text;
}

StringView TrFormat(TextKey key, StringView argument, char* buffer, usize capacity)
{
    const StringView format = Tr(key);
    usize length = 0;

    for (usize index = 0; index < format.Size(); ++index)
    {
        StringView piece = format.Substr(index, 1);

        if (format[index] == '#')
        {
            piece = argument;
        }

        for (usize offset = 0; offset < piece.Size() && length + 1 < capacity; ++offset)
        {
            buffer[length++] = piece[offset];
        }
    }

    buffer[length] = '\0';
    return StringView{buffer, length};
}
