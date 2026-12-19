// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// Fields decoded from rom0:ROMVER, as text for the System Info page.
struct SystemInfo
{
    char m_version[8];
    char m_region[16];
    char m_type[12];
    char m_date[11];
    // The ROMVER region letter, or 0 when ROMVER is unreadable.
    char m_region_code;
};

// Fills every field with "Unknown" when the data is not a ROMVER record.
SystemInfo ParseRomVersion(const volatile u8* data, s32 size);
