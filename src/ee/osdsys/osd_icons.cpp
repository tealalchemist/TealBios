// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/log.h>

#include <ee/osdsys/osd_icons.hpp>

// The layout tools/bake_icons.py writes.
struct IconsHeader
{
    char m_magic[4];
    u32 m_version;
    u32 m_size;
    u32 m_count;
};

struct IconsEntry
{
    char m_name[16];
    u8 m_width;
    u8 m_height;
    u8 m_depth;
    u8 m_reserved;
    u32 m_rows;
};

static_assert(sizeof(IconsHeader) == 16);
static_assert(sizeof(IconsEntry) == 24);

constexpr u32 icons_version = 1;
// Limits the baker enforces.
constexpr u32 icons_count_limit = 64;
constexpr u32 icon_side_limit = 32;
constexpr u32 icon_depth_limit = 8;

static const u8* g_icons_data = nullptr;
static u32 g_icons_count = 0;

template<typename T>
static T ReadRecord(const u8* data, u32 offset, u32 index = 0)
{
    T record;
    __builtin_memcpy(&record, data + offset + index * static_cast<u32>(sizeof(T)), sizeof(T));
    return record;
}

// OSDSYS has no memcmp.
static bool BytesEqual(const char* first, const char* second, usize count)
{
    for (usize index = 0; index < count; ++index)
    {
        if (first[index] != second[index])
        {
            return false;
        }
    }

    return true;
}

static u32 RowBytes(u32 width)
{
    return (width + 7) / 8;
}

static bool IsEntryValid(const IconsEntry& entry, u32 table_end, u32 size)
{
    const bool named = entry.m_name[0] != '\0' && entry.m_name[sizeof(entry.m_name) - 1] == '\0';
    const bool sized = entry.m_width >= 1 && entry.m_width <= icon_side_limit
                    && entry.m_height >= 1 && entry.m_height <= icon_side_limit
                    && entry.m_depth >= 1 && entry.m_depth <= icon_depth_limit;
    const u32 rows_size = RowBytes(entry.m_width) * entry.m_height;
    const bool rows_fit = entry.m_rows >= table_end && entry.m_rows <= size && rows_size <= size - entry.m_rows;
    return named && sized && rows_fit;
}

bool LoadOsdIcons(const u8* data, usize size)
{
    g_icons_data = nullptr;
    g_icons_count = 0;

    if (size < sizeof(IconsHeader))
    {
        log_warning("OSD icons file is too small");
        return false;
    }

    const auto header = ReadRecord<IconsHeader>(data, 0);
    const bool identified = BytesEqual(header.m_magic, "OSDV", sizeof(header.m_magic))
                         && header.m_version == icons_version && header.m_size == size;
    const bool counted = header.m_count >= 1 && header.m_count <= icons_count_limit;
    const u32 table_end = sizeof(IconsHeader) + header.m_count * sizeof(IconsEntry);

    if (!identified || !counted || table_end > size)
    {
        log_warning("OSD icons file is invalid");
        return false;
    }

    for (u32 index = 0; index < header.m_count; ++index)
    {
        if (!IsEntryValid(ReadRecord<IconsEntry>(data, sizeof(IconsHeader), index), table_end,
                          static_cast<u32>(size)))
        {
            log_warning("OSD icon %u is invalid", index);
            return false;
        }
    }

    g_icons_data = data;
    g_icons_count = header.m_count;
    return true;
}

Optional<OsdVoxelIcon> FindOsdIcon(StringView name)
{
    if (name.IsEmpty() || name.Size() >= sizeof(IconsEntry::m_name))
    {
        return {};
    }

    for (u32 index = 0; index < g_icons_count; ++index)
    {
        const auto entry = ReadRecord<IconsEntry>(g_icons_data, sizeof(IconsHeader), index);
        const bool matches = BytesEqual(entry.m_name, name.Data(), name.Size())
                          && entry.m_name[name.Size()] == '\0';

        if (matches)
        {
            return OsdVoxelIcon
            {
                .m_rows = g_icons_data + entry.m_rows,
                .m_width = entry.m_width,
                .m_height = entry.m_height,
                .m_depth = entry.m_depth,
            };
        }
    }

    return {};
}

bool OsdVoxelIcon::Filled(s32 column, s32 row) const
{
    const bool inside = column >= 0 && row >= 0 && column < m_width && row < m_height;

    if (!inside)
    {
        return false;
    }

    const u8 cells = m_rows[static_cast<u32>(row) * RowBytes(m_width) + static_cast<u32>(column) / 8];
    return (cells & (0x80 >> (column % 8))) != 0;
}
