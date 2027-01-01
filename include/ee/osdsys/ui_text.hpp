// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <ee/osdsys/string_view.hpp>

// FNV-1a, 32-bit.
constexpr u32 HashTextKey(const char* name, usize length)
{
    u32 hash = 2166136261u;

    for (usize index = 0; index < length; ++index)
    {
        hash ^= static_cast<u8>(name[index]);
        hash *= 16777619u;
    }

    return hash;
}

// Names a piece of menu text, such as "MEMORY_CARDS". The name is hashed when
// compiling; it is kept only to show in place of text no table has.
struct TextKey
{
    template <usize Count>
    consteval TextKey(const char (&name)[Count])
      : m_hash{HashTextKey(name, Count - 1)}
      , m_name{name}
    {
    }

    u32 m_hash;
    const char* m_name;
};

// The languages the menus are translated into.
enum class UiLanguage : u8
{
    English,
    Japanese,
};

void SetUiLanguage(UiLanguage language);

// The text key names in the UI language. Text the language lacks falls back
// to English, and text English lacks shows the key's name.
StringView Tr(TextKey key);

// Copies key's text into buffer with each '#' replaced by argument.
StringView TrFormat(TextKey key, StringView argument, char* buffer, usize capacity);
