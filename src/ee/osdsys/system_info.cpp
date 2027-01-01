// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/system_info.hpp>
#include <ee/osdsys/ui_text.hpp>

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

StringView SystemRegionName(const SystemInfo& info)
{
    switch (info.m_region_code)
    {
    case 0:
        return Tr("UNKNOWN");
    case 'J':
        return Tr("REGION_JAPAN");
    case 'A':
        return Tr("REGION_NORTH_AMERICA");
    case 'E':
        return Tr("REGION_EUROPE");
    case 'H':
        return Tr("REGION_ASIA");
    case 'C':
        return Tr("REGION_CHINA");
    default:
        return StringView{&info.m_region_code, 1};
    }
}

StringView SystemTypeName(const SystemInfo& info)
{
    switch (info.m_type_code)
    {
    case 'C':
        return Tr("TYPE_CONSOLE");
    case 'D':
        return Tr("TYPE_DEVELOPMENT");
    default:
        return Tr("UNKNOWN");
    }
}

SystemInfo ParseRomVersion(const volatile u8* data, s32 size)
{
    SystemInfo info{};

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
    info.m_type_code = static_cast<char>(text[5]);

    const char date[] = { static_cast<char>(text[6]), static_cast<char>(text[7]),
                          static_cast<char>(text[8]), static_cast<char>(text[9]), '-',
                          static_cast<char>(text[10]), static_cast<char>(text[11]), '-',
                          static_cast<char>(text[12]), static_cast<char>(text[13]), '\0' };
    CopyText(info.m_date, sizeof(info.m_date), date);
    return info;
}
