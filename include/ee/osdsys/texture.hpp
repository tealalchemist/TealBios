// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/hw/gs.h>

// Describes storage allocated by the caller in GS local memory.
class Texture
{
public:
    Texture(u16 width, u16 height, gs_pixel_format format, u32 vram_address);

    bool Upload(const void *pixels) const;
    bool UploadRows(const void* pixels, u16 first_row, u16 row_count) const;
    // Four- and eight-bit uploads need a width in whole 8-pixel groups.
    bool UploadRect(const void* pixels, u16 x, u16 y, u16 width, u16 height) const;
    // Uploads a 16-entry CLUT for four-bit textures.
    static bool UploadClut(const u32 *colors, u32 vram_address);

private:
    u16 m_width;
    u16 m_height;
    gs_pixel_format m_format;
    u32 m_vram_address;
};
