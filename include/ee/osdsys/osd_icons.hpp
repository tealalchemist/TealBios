// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

#include <ee/osdsys/optional.hpp>
#include <ee/osdsys/string_view.hpp>

// The largest OSDICONS file read at startup.
inline constexpr usize osd_icons_capacity = 4096;
// Icons tip back a little so their tops catch the light.
inline constexpr float osd_icon_pitch = -0.18f;

// A small 3D icon built from cubes, one for each filled cell, like the logo's
// lettering. Baked from res/icons.json by tools/bake_icons.py.
struct OsdVoxelIcon
{
    // Rows top to bottom, each packed into whole bytes with the leftmost
    // cell in the top bit.
    const u8* m_rows;
    u8 m_width;
    u8 m_height;
    // How many cubes deep the icon is.
    u8 m_depth;

    // Cells outside the icon are empty.
    [[nodiscard]] bool Filled(s32 column, s32 row) const;
};

// Keeps the baked icons, which must stay in memory while any icon found in
// them is in use. An invalid file leaves no icons.
bool LoadOsdIcons(const u8* data, usize size);
[[nodiscard]] Optional<OsdVoxelIcon> FindOsdIcon(StringView name);
