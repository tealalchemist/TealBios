// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <ee/osdsys/draw.hpp>

typedef struct Font
{
    u32 m_texture_address;
    u32 m_clut_address;
    u16 m_atlas_width;
    u16 m_atlas_height;
    u16 m_cell_width;
    u16 m_cell_height;
    u16 m_columns;
    u16 m_glow_atlas_y;
    u16 m_glow_cell_width;
    u16 m_glow_cell_height;
    u16 m_glow_columns;
    u16 m_glyph_count;
    u8 m_vertical_scale;
    u8 m_texture_format;
    u8 m_glow_padding;
    const u8 *m_advances;
    const u32 *m_codepoints;
} Font;

// Give fullwidth Latin titles proportional ASCII metrics in the ring.
constexpr u32 FontDisplayCodepoint(u32 codepoint)
{
    if (codepoint == 0x3000)
    {
        return ' ';
    }

    const bool fullwidth_ascii = codepoint >= 0xff01 && codepoint <= 0xff5e;

    if (fullwidth_ascii)
    {
        return codepoint - 0xfee0;
    }

    return codepoint;
}

// Draws plain text brighter: colours move halfway to white and alpha rises
// by half, up to full. Glows and additive text are left alone.
void FontSetHighContrast(bool enabled);
u32 FontMeasureText(const Font *font,
                         const char *text, usize length);
bool FontDrawText(const gs_display_config *display,
                       const Font *font,
                       const char *text, usize length,
                       s16 x, u16 y, Color color, u8 scale_percent = 100);
bool FontDrawTextAdditive(const gs_display_config *display,
                                const Font *font,
                                const char *text, usize length,
                                s16 x, u16 y, Color color);
bool FontDrawTextGlow(const gs_display_config *display,
                            const Font *font,
                            const char *text, usize length,
                            s16 x, u16 y, Color color);
bool FontDrawTextFaded(const gs_display_config *display,
                             const Font *font,
                             const char *text, usize length,
                             s16 x, u16 y, u16 left, u16 right,
                             u16 fade_width, Color color);
bool FontDrawTextGlowFaded(const gs_display_config *display,
                                  const Font *font,
                                  const char *text, usize length,
                                  s16 x, u16 y, u16 left, u16 right,
                                  u16 fade_width, Color color);
