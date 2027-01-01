// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/ui_text.hpp>
#include <ee/osdsys/osd_scene.hpp>

// Hint text pieces, joined with OSD_HINT_GAP.
#define HINT_BACK OSD_HINT_BACK " Back"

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

    { "HINT_SELECT", OSD_HINT_CONFIRM " Select" },
    { "HINT_SELECT_BACK", OSD_HINT_CONFIRM " Select" OSD_HINT_GAP HINT_BACK },
    { "HINT_BACK", HINT_BACK },
    { "HINT_ICON", OSD_HINT_STICK " Rotate" OSD_HINT_GAP OSD_HINT_ZOOM " Zoom" },
    { "HINT_SAVES", OSD_HINT_CONFIRM " Details" OSD_HINT_GAP OSD_HINT_SLOTS " Switch Slot"
                         OSD_HINT_GAP HINT_BACK },
    { "HINT_EMPTY_SLOT", OSD_HINT_SLOTS " Switch Slot" OSD_HINT_GAP HINT_BACK },
    { "HINT_SAVE_DETAILS", OSD_HINT_TRIANGLE " Copy" OSD_HINT_GAP OSD_HINT_SQUARE " Delete"
                               OSD_HINT_GAP HINT_BACK },
    { "HINT_OK", OSD_HINT_CONFIRM " OK" },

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
    { "DESCRIPTION_GAME_SETTINGS", "Display and clock settings that games may read." },
    { "DESCRIPTION_SYSTEM_INFO", "Version, build and licence details." },
    { "DESCRIPTION_LANGUAGE",
      "The language of the menus. Games with a choice of\n"
      "language may use it too. Auto follows the BIOS region." },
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

// Japanese. A draft; it needs review by a native speaker.
#define HINT_BACK_JA OSD_HINT_BACK " 戻る"

static constexpr TextEntry japanese[] =
{
    { "MEMORY_CARDS", "メモリーカード" },
    { "SETTINGS", "設定" },
    { "READING", "読み込み中…" },
    { "NO_DISC", "ディスクなし" },
    { "NO_DISC_DETAIL", "ディスクが入っていません。" },
    { "UNSUPPORTED_DISC", "非対応のディスク" },
    { "UNSUPPORTED_DISC_TYPE", "この種類のディスクには対応していません。" },
    { "UNSUPPORTED_PS1_DISC", "PS1のディスクには対応していません。" },
    { "UNSUPPORTED_AUDIO_CD", "音楽CDには対応していません。" },
    { "UNSUPPORTED_VIDEO_DVD", "DVDビデオには対応していません。" },
    { "BOOT_DISC", "ディスクを起動" },
    { "NO_BOOT_PROGRAM", "このディスクには起動できるプログラムがありません。" },
    { "LAUNCH_FAILED", "プログラムを読み込めませんでした。" },

    { "HINT_SELECT", OSD_HINT_CONFIRM " 決定" },
    { "HINT_SELECT_BACK", OSD_HINT_CONFIRM " 決定" OSD_HINT_GAP HINT_BACK_JA },
    { "HINT_BACK", HINT_BACK_JA },
    { "HINT_ICON", OSD_HINT_STICK " 回転" OSD_HINT_GAP OSD_HINT_ZOOM " ズーム" },
    { "HINT_SAVES", OSD_HINT_CONFIRM " 詳細" OSD_HINT_GAP OSD_HINT_SLOTS " スロット切替"
                    OSD_HINT_GAP HINT_BACK_JA },
    { "HINT_EMPTY_SLOT", OSD_HINT_SLOTS " スロット切替" OSD_HINT_GAP HINT_BACK_JA },
    { "HINT_SAVE_DETAILS", OSD_HINT_TRIANGLE " コピー" OSD_HINT_GAP OSD_HINT_SQUARE " 削除"
                           OSD_HINT_GAP HINT_BACK_JA },
    { "HINT_OK", OSD_HINT_CONFIRM " OK" },

    { "SETTINGS_SAVE_FAILED", "設定を保存できませんでした" },
    { "SETTING_AUTO_BOOT", "自動起動" },
    { "SETTING_PLAY_INTRO", "起動アニメーション" },
    { "SETTING_AUDIO", "サウンド" },
    { "SETTING_AMBIENT_SOUND", "環境音" },
    { "SETTING_MENU_EFFECTS", "効果音" },
    { "SETTING_ACCENT_COLOR", "テーマカラー" },
    { "SETTING_BUTTON_PROMPTS", "ボタン表示" },
    { "SETTING_ACCESSIBILITY", "アクセシビリティ" },
    { "SETTING_GAME_SETTINGS", "ゲーム設定" },
    { "SETTING_SYSTEM_INFO", "システム情報" },
    // Kept readable to someone who chose Japanese by mistake.
    { "SETTING_LANGUAGE", "言語 (Language)" },
    { "SETTING_ASPECT", "アスペクト比" },
    { "SETTING_TIME_FORMAT", "時刻の表示形式" },
    { "SETTING_DATE_FORMAT", "日付の表示形式" },
    { "SETTING_TIME_ZONE", "タイムゾーン" },
    { "SETTING_DAYLIGHT_SAVING", "サマータイム" },
    { "SETTING_REDUCED_MOTION", "動きを減らす" },
    { "SETTING_HIGH_CONTRAST", "ハイコントラスト" },
    { "DESCRIPTION_AUTO_BOOT",
      "起動時にすぐディスクを開始します。\nメニューに留まるにはボタンを押してください。" },
    { "DESCRIPTION_PLAY_INTRO", "メニューの前に起動アニメーションを表示します。" },
    { "DESCRIPTION_AUDIO", "環境音とメニューの効果音の設定です。" },
    { "DESCRIPTION_AMBIENT_SOUND", "メニューで背景の環境音を流します。" },
    { "DESCRIPTION_MENU_EFFECTS", "メニューの移動や決定のときに効果音を鳴らします。" },
    { "DESCRIPTION_ACCENT_COLOR", "キューブとその光、メニューの強調表示の色です。" },
    { "DESCRIPTION_BUTTON_PROMPTS", "メニューのヒントに表示するボタンの種類です。" },
    { "DESCRIPTION_ACCESSIBILITY", "メニューの動きとコントラストの設定です。" },
    { "DESCRIPTION_GAME_SETTINGS", "ゲームが読み取る画面と時計の設定です。" },
    { "DESCRIPTION_SYSTEM_INFO", "バージョン、ビルド、ライセンスの情報です。" },
    { "DESCRIPTION_LANGUAGE",
      "メニューの言語です。ゲームによってはこの言語を\n使います。自動はBIOSの地域に従います。" },
    { "DESCRIPTION_ASPECT",
      "ワイド画面に対応したゲームは、この設定で\n16:9で始まることがあります。" },
    { "DESCRIPTION_TIME_FORMAT", "時刻を表示するゲームは、この形式を\n使うことがあります。" },
    { "DESCRIPTION_DATE_FORMAT",
      "セーブデータなどに日付を表示するゲームは、\nこの形式を使うことがあります。" },
    { "DESCRIPTION_TIME_ZONE",
      "時刻を表示するゲームは、この設定で\n現地時刻を表示することがあります。" },
    { "DESCRIPTION_DAYLIGHT_SAVING",
      "サマータイムの期間中はオンにしてください。\nゲームが現地時刻の表示に使うことがあります。" },
    { "DESCRIPTION_REDUCED_MOTION",
      "キューブを静止させ、メニューをスライドせずに\nその場でフェードさせます。" },
    { "DESCRIPTION_HIGH_CONTRAST", "メニューの文字、ヒント、接続表示を\n明るく表示します。" },
    { "OFF", "オフ" },
    { "ON", "オン" },
    { "LANGUAGE_AUTO", "自動（#）" },
    { "LANGUAGE_JAPANESE", "日本語" },
    { "LANGUAGE_ENGLISH", "英語" },
    { "LANGUAGE_FRENCH", "フランス語" },
    { "LANGUAGE_SPANISH", "スペイン語" },
    { "LANGUAGE_GERMAN", "ドイツ語" },
    { "LANGUAGE_ITALIAN", "イタリア語" },
    { "LANGUAGE_DUTCH", "オランダ語" },
    { "LANGUAGE_PORTUGUESE", "ポルトガル語" },
    { "ASPECT_STANDARD", "標準（4:3）" },
    { "ASPECT_WIDESCREEN", "ワイド（16:9）" },
    { "TIME_FORMAT_24_HOUR", "24時間表示" },
    { "TIME_FORMAT_12_HOUR", "12時間表示" },
    { "DATE_FORMAT_YEAR_FIRST", "年/月/日" },
    { "DATE_FORMAT_MONTH_FIRST", "月/日/年" },
    { "DATE_FORMAT_DAY_FIRST", "日/月/年" },
    { "ACCENT_TEAL", "ティール" },
    { "ACCENT_BLUE", "ブルー" },
    { "ACCENT_PURPLE", "パープル" },
    { "ACCENT_PINK", "ピンク" },
    { "ACCENT_AMBER", "アンバー" },
    { "ACCENT_GREEN", "グリーン" },
    { "ACCENT_SILVER", "シルバー" },

    { "INFO_VERSION", "バージョン" },
    { "INFO_REGION", "地域" },
    { "INFO_TYPE", "種別" },
    { "INFO_BUILD_DATE", "ビルド日" },
    { "INFO_REVISION", "リビジョン" },
    { "INFO_VIDEO", "映像出力" },
    { "INFO_VIDEO_MODE", "640x480 プログレッシブ" },
    { "LICENCE_TEAL_BIOS", "TealBiosはMIT-0ライセンスで公開されています。" },
    { "LICENCE_FONT", "Zen Maru Gothic フォント: SIL Open Font License 1.1" },
    { "UNKNOWN", "不明" },
    { "REGION_JAPAN", "日本" },
    { "REGION_NORTH_AMERICA", "北米" },
    { "REGION_EUROPE", "ヨーロッパ" },
    { "REGION_ASIA", "アジア" },
    { "REGION_CHINA", "中国" },
    { "TYPE_CONSOLE", "製品版" },
    { "TYPE_DEVELOPMENT", "開発機" },

    { "MEMORY_CARD", "メモリーカード" },
    { "NO_SAVES", "セーブデータがありません" },
    { "NO_MEMORY_CARD", "メモリーカードが挿さっていません" },
    { "DELETE_QUESTION", "このセーブデータを削除しますか？" },
    { "COPY_QUESTION", "このセーブデータをメモリーカード#にコピーしますか？" },
    { "DELETE", "削除する" },
    { "COPY", "コピーする" },
    { "CANCEL", "キャンセル" },
    { "DELETING", "削除中…" },
    { "COPYING", "コピー中…" },
    { "SAVE_COPIED", "メモリーカード#にコピーしました" },
    { "SAVE_DELETED", "セーブデータを削除しました" },
    { "CARD_ERROR_NO_CARD", "スロット#にメモリーカードが挿さっていません" },
    { "CARD_ERROR_UNFORMATTED", "メモリーカード#はフォーマットされていません" },
    { "CARD_ERROR_FULL", "メモリーカード#の空き容量が足りません" },
    { "CARD_ERROR_EXISTS", "メモリーカード#には同じセーブデータがあります" },
    { "CARD_ERROR_TOO_MANY_FILES", "このセーブデータはファイルが多すぎるためコピーできません" },
    { "COPY_FAILED", "セーブデータをコピーできませんでした" },
    { "DELETE_FAILED", "セーブデータを削除できませんでした" },
    { "SAVE_SIZE", "サイズ:" },
    { "SAVE_MODIFIED", "最終更新:" },
    { "CARD_FREE", "空き容量:" },
    { "UNAVAILABLE", "取得できません" },
    { "CHECKING", "確認中…" },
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

// Whether two sorted tables have the same keys.
template <usize Count, usize OtherCount>
static constexpr bool HasSameKeys(const TextTable<Count>& table, const TextTable<OtherCount>& other)
{
    if (Count != OtherCount)
    {
        return false;
    }

    for (usize index = 0; index < Count; ++index)
    {
        if (table.m_hashes[index] != other.m_hashes[index])
        {
            return false;
        }
    }

    return true;
}

static constexpr auto english_table = SortByHash(english);
static_assert(HasUniqueHashes(english_table), "A text key is repeated or shares another's hash");
static constexpr auto japanese_table = SortByHash(japanese);
static_assert(HasSameKeys(japanese_table, english_table),
              "The Japanese table's keys differ from the English table's");

static UiLanguage g_ui_language = UiLanguage::English;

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

void SetUiLanguage(UiLanguage language)
{
    g_ui_language = language;
}

StringView Tr(TextKey key)
{
    const StringView* text = nullptr;

    if (g_ui_language == UiLanguage::Japanese)
    {
        text = FindText(japanese_table, key.m_hash);
    }

    if (text == nullptr)
    {
        text = FindText(english_table, key.m_hash);
    }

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
