// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/system_info.hpp>

// ROMVER is "VVVVRTYYYYMMDD": version, region, console type and build date.
static constexpr s32 romver_length = 14;

static void CopyText(char* output, usize capacity, const char* text)
{
    usize index = 0;

    while (index + 1 < capacity && text[index] != '\0')
    {
        output[index] = text[index];
        ++index;
    }

    output[index] = '\0';
}

static bool IsDigit(u8 value)
{
    return value >= '0' && value <= '9';
}

static const char* RegionName(u8 region)
{
    switch (region)
    {
    case 'J':
        return "Japan";
    case 'A':
        return "North America";
    case 'E':
        return "Europe";
    case 'H':
        return "Asia";
    case 'C':
        return "China";
    default:
        return nullptr;
    }
}

SystemInfo ParseRomVersion(const volatile u8* data, s32 size)
{
    SystemInfo info{};
    CopyText(info.m_version, sizeof(info.m_version), "Unknown");
    CopyText(info.m_region, sizeof(info.m_region), "Unknown");
    CopyText(info.m_type, sizeof(info.m_type), "Unknown");
    CopyText(info.m_date, sizeof(info.m_date), "Unknown");

    if (data == nullptr || size < romver_length)
    {
        return info;
    }

    u8 text[romver_length];

    for (s32 index = 0; index < romver_length; ++index)
    {
        text[index] = data[index];
    }

    for (s32 index = 0; index < romver_length; ++index)
    {
        const bool letter = index == 4 || index == 5;

        if (!letter && !IsDigit(text[index]))
        {
            return info;
        }
    }

    const char version[] = { static_cast<char>(text[0]), static_cast<char>(text[1]), '.',
                             static_cast<char>(text[2]), static_cast<char>(text[3]), '\0' };
    CopyText(info.m_version, sizeof(info.m_version), version);

    info.m_region_code = static_cast<char>(text[4]);
    const char* region = RegionName(text[4]);

    if (region != nullptr)
    {
        CopyText(info.m_region, sizeof(info.m_region), region);
    }
    else
    {
        const char letter[] = { static_cast<char>(text[4]), '\0' };
        CopyText(info.m_region, sizeof(info.m_region), letter);
    }

    if (text[5] == 'C')
    {
        CopyText(info.m_type, sizeof(info.m_type), "Console");
    }
    else if (text[5] == 'D')
    {
        CopyText(info.m_type, sizeof(info.m_type), "Development");
    }

    const char date[] = { static_cast<char>(text[6]), static_cast<char>(text[7]),
                          static_cast<char>(text[8]), static_cast<char>(text[9]), '-',
                          static_cast<char>(text[10]), static_cast<char>(text[11]), '-',
                          static_cast<char>(text[12]), static_cast<char>(text[13]), '\0' };
    CopyText(info.m_date, sizeof(info.m_date), date);
    return info;
}
