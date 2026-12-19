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

StringView GameLanguageName(GameLanguage language);
// Turns the saved setting, a language code or auto, into the code games see.
// Auto picks Japanese for Japanese ROMs and English otherwise.
GameLanguage ResolveGameLanguage(u8 setting, char region_code);
// Stores the language and screen type (OSD_ASPECT_*) in the system
// configuration read by GetOsdConfigParam.
void ApplyGameConfig(GameLanguage language, u8 aspect);
