// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <ee/osdsys/string_view.hpp>

// Fields decoded from rom0:ROMVER for the System Info page.
struct SystemInfo
{
    // The version and build date as text, empty when ROMVER is unreadable.
    char m_version[8];
    char m_date[11];
    // The ROMVER region and console type letters, or 0 when ROMVER is
    // unreadable.
    char m_region_code;
    char m_type_code;
};

// Leaves every field empty when the data is not a ROMVER record.
SystemInfo ParseRomVersion(const volatile u8* data, s32 size);

// The region's name in the UI language. A region without a name shows its
// letter.
StringView SystemRegionName(const SystemInfo& info);

// The console type's name in the UI language.
StringView SystemTypeName(const SystemInfo& info);
