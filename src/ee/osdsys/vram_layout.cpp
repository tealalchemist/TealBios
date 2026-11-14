// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/vram_layout.hpp>

bool VramAllocation::IsValid() const noexcept
{
    return m_size != 0;
}

VramAllocation VramLayout::Allocate(
    u16 width, u16 height, gs_pixel_format format, u32 alignment) noexcept
{
    const u32 size = StorageSize(width, height, format);

    if (size == 0 || alignment == 0 || (alignment & (alignment - 1)) != 0)
    {
        m_exhausted = true;
        return {};
    }

    const u32 address = AlignUp(m_cursor, alignment);

    if (address > Capacity || size > Capacity - address)
    {
        m_exhausted = true;
        return {};
    }

    m_cursor = address + size;

    return
    {
        .m_address = address,
        .m_size = size,
        .m_width = width,
        .m_height = height,
        .m_format = format,
    };
}

u32 VramLayout::Used() const noexcept
{
    return m_cursor;
}

u32 VramLayout::Available() const noexcept
{
    return Capacity - m_cursor;
}

bool VramLayout::Exhausted() const noexcept
{
    return m_exhausted;
}

void VramLayout::Reset(u32 cursor) noexcept
{
    if (cursor <= Capacity)
    {
        m_cursor = cursor;
    }
    else
    {
        m_cursor = Capacity;
    }

    m_exhausted = cursor > Capacity;
}

u32 VramLayout::StorageSize(
    u16 width, u16 height, gs_pixel_format format) noexcept
{
    if (width == 0 || height == 0)
    {
        return 0;
    }

    u32 storageWidth = width;
    u32 storageHeight = height;
    u32 bytes = 0;

    switch (format)
    {
    case GS_PSMCT32:
    case GS_PSMCT24:
    case GS_PSMZ32:
    case GS_PSMZ24:
        storageWidth = AlignUp(storageWidth, 8);
        storageHeight = AlignUp(storageHeight, 8);
        bytes = storageWidth * storageHeight * 4;
        break;
    case GS_PSMCT16:
    case GS_PSMCT16S:
    case GS_PSMZ16:
    case GS_PSMZ16S:
        storageWidth = AlignUp(storageWidth, 16);
        storageHeight = AlignUp(storageHeight, 8);
        bytes = storageWidth * storageHeight * 2;
        break;
    case GS_PSMT8:
        storageWidth = AlignUp(storageWidth, 128);
        storageHeight = AlignUp(storageHeight, 64);
        bytes = storageWidth * storageHeight;
        break;
    case GS_PSMT8H:
        storageWidth = AlignUp(storageWidth, 64);
        storageHeight = AlignUp(storageHeight, 32);
        bytes = storageWidth * storageHeight * 4;
        break;
    case GS_PSMT4:
        storageWidth = AlignUp(storageWidth, 128);
        storageHeight = AlignUp(storageHeight, 128);
        bytes = storageWidth * storageHeight / 2;
        break;
    case GS_PSMT4HL:
    case GS_PSMT4HH:
        storageWidth = AlignUp(storageWidth, 64);
        storageHeight = AlignUp(storageHeight, 32);
        bytes = storageWidth * storageHeight * 4;
        break;
    default:
        return 0;
    }

    return AlignUp(bytes, BlockAlignment);
}

u32 VramLayout::AlignUp(u32 value, u32 alignment) noexcept
{
    return (value + alignment - 1) & ~(alignment - 1);
}
