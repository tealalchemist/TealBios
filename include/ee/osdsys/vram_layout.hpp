// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <ee/hw/gs.h>

struct VramAllocation
{
    u32 m_address;
    u32 m_size;
    u16 m_width;
    u16 m_height;
    gs_pixel_format m_format;

    [[nodiscard]] bool IsValid() const noexcept;
};

class VramLayout
{
public:
    static constexpr u32 Capacity = 4 * 1024 * 1024;
    static constexpr u32 BlockAlignment = 256;
    static constexpr u32 PageAlignment = GS_FRAMEBUFFER_PAGE_BYTES;

    constexpr VramLayout() noexcept = default;

    [[nodiscard]] VramAllocation Allocate(
        u16 width, u16 height, gs_pixel_format format,
        u32 alignment = BlockAlignment) noexcept;

    [[nodiscard]] u32 Used() const noexcept;
    [[nodiscard]] u32 Available() const noexcept;
    [[nodiscard]] bool Exhausted() const noexcept;
    void Reset(u32 cursor = 0) noexcept;

private:
    [[nodiscard]] static u32 StorageSize(
        u16 width, u16 height, gs_pixel_format format) noexcept;
    [[nodiscard]] static u32 AlignUp(u32 value, u32 alignment) noexcept;

    u32 m_cursor{};
    bool m_exhausted{};
};
