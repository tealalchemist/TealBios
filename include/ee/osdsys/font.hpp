// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>
#include <ee/osdsys/draw.hpp>

class GlyphCache;

// The OSD font for one or more draws: the atlas in the framebuffers' alpha
// byte, and the CLUTs that colour the glyph bodies and their glows.
struct Font
{
    u32 m_atlas_address;
    u32 m_clut_address;
    u32 m_glow_clut_address;
    GlyphCache* m_glyphs;
};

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
