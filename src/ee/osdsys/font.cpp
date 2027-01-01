// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/font.hpp>
#include <ee/osdsys/draw.hpp>
#include <ee/osdsys/glyph_cache.hpp>
#include <ee/osdsys/strings.hpp>
#include <ee/hw/gif.h>
#include <ee/hw/gs.h>
#include <ee/shared/gif.h>

enum
{
    GS_TEXTURE_BLOCK_BYTES = 256,
    GS_TEXTURE_BUFFER_WIDTH_PIXELS = 64,
    GS_FONT_CONTEXT_PACKET_QWORDS = 6,
    GS_FONT_GLYPH_PACKET_QWORDS = 7,
    GS_CLAMP_REGION = 2,
};

static constexpr u8 TextureDimensionExponent(u16 dimension)
{
    u8 exponent = 0;

    while ((1u << exponent) < dimension)
    {
        ++exponent;
    }

    return exponent;
}

static constexpr u8 atlas_width_exponent = TextureDimensionExponent(FONT_ATLAS_WIDTH);
static constexpr u8 atlas_height_exponent = TextureDimensionExponent(glyph_atlas_height);
static_assert(FONT_ATLAS_WIDTH % GS_TEXTURE_BUFFER_WIDTH_PIXELS == 0);
static_assert(atlas_width_exponent <= 10 && atlas_height_exponent <= 10);

// Where a glyph's body or glow sits in the atlas, and how far the glow
// reaches past the glyph's origin.
struct GlyphSource
{
    u16 m_x;
    u16 m_y;
    u16 m_width;
    u16 m_height;
    u16 m_padding;
};

static GlyphSource FindGlyphSource(u16 cell, bool glow)
{
    const u16 x = cell % FONT_ATLAS_COLUMNS * FONT_CELL_STRIDE_X;
    const u16 y = cell / FONT_ATLAS_COLUMNS * FONT_CELL_STRIDE_Y;

    if (glow)
    {
        return
        {
            .m_x = x,
            .m_y = y,
            .m_width = FONT_CELL_WIDTH + FONT_GLOW_PADDING * 2,
            .m_height = FONT_CELL_HEIGHT + FONT_GLOW_PADDING * 2,
            .m_padding = FONT_GLOW_PADDING,
        };
    }

    return
    {
        .m_x = static_cast<u16>(x + FONT_GLOW_PADDING),
        .m_y = static_cast<u16>(y + FONT_GLOW_PADDING),
        .m_width = FONT_CELL_WIDTH,
        .m_height = FONT_CELL_HEIGHT,
        .m_padding = 0,
    };
}

// Glyph bodies are the atlas's low nibbles and glows its high nibbles, each
// with its own CLUT.
static void SubmitFontContext(const Font *font, bool glow, bool additive, bool bilinear)
{
    qword packet[GS_FONT_CONTEXT_PACKET_QWORDS] ALIGN(16);
    gs_tex0 texture{};
    texture.tbp0 = font->m_atlas_address / GS_TEXTURE_BLOCK_BYTES;
    texture.tbw = FONT_ATLAS_WIDTH / GS_TEXTURE_BUFFER_WIDTH_PIXELS;
    texture.psm = GS_PSMT4HL;
    texture.tw = atlas_width_exponent;
    texture.th = atlas_height_exponent;
    texture.tcc = true;
    texture.tfx = 0;
    texture.cbp = font->m_clut_address / GS_TEXTURE_BLOCK_BYTES;
    texture.cpsm = GS_PSMCT32;
    texture.csm = 0;
    texture.csa = 0;
    texture.cld = 1;

    if (glow)
    {
        texture.psm = GS_PSMT4HH;
        texture.cbp = font->m_glow_clut_address / GS_TEXTURE_BLOCK_BYTES;
    }

    // The atlas is smaller than its power-of-two texture size.
    gs_clamp clamp{};
    clamp.wms = GS_CLAMP_REGION;
    clamp.wmt = GS_CLAMP_REGION;
    clamp.maxu = FONT_ATLAS_WIDTH - 1;
    clamp.maxv = glyph_atlas_height - 1;
    gs_tex1 filtering{};
    filtering.mmag = bilinear;
    filtering.mmin = bilinear;
    gs_alpha alpha{};

    if (additive)
    {
        alpha.b = 2;
        alpha.d = 1;
    }
    else
    {
        alpha.b = 1;
        alpha.d = 1;
    }

    gs_test test{};
    test.zte = true;
    test.ztst = GS_DEPTH_TEST_ALWAYS;

    packet[0] = gif_tag(5, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(texture.value, GS_REG_TEX0_1);
    packet[2] = gif_ad(filtering.value, GS_REG_TEX1_1);
    packet[3] = gif_ad(clamp.value, GS_REG_CLAMP_1);
    packet[4] = gif_ad(alpha.value, GS_REG_ALPHA_1);
    packet[5] = gif_ad(test.value, GS_REG_TEST_1);
    gif_path3_submit(packet, GS_FONT_CONTEXT_PACKET_QWORDS);
}

static void SubmitGlyph(const gs_display_config *display, u16 cell,
                         s16 x, u16 y, Color color, bool glow, u8 scale_percent)
{
    qword packet[GS_FONT_GLYPH_PACKET_QWORDS] ALIGN(16);
    const GlyphSource source = FindGlyphSource(cell, glow);

    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_SPRITE;
    primitive.textured = true;
    primitive.alpha_blend = true;
    primitive.fixed_uv = true;
    gs_rgbaq rgbaq{};
    rgbaq.red = color.m_red;
    rgbaq.green = color.m_green;
    rgbaq.blue = color.m_blue;
    rgbaq.alpha = color.m_alpha;
    rgbaq.q = 1.0f;
    gs_uv top_left_uv{};
    top_left_uv.u = GS_FIXED(source.m_x) + GS_TEXEL_CENTER;
    top_left_uv.v = GS_FIXED(source.m_y) + GS_TEXEL_CENTER;
    gs_uv bottom_right_uv{};
    bottom_right_uv.u = GS_FIXED(source.m_x + source.m_width) - GS_TEXEL_CENTER;
    bottom_right_uv.v = GS_FIXED(source.m_y + source.m_height) - GS_TEXEL_CENTER;
    gs_xyz top_left{};
    top_left.x = display->draw_x + GS_FIXED((s32)x - source.m_padding);
    top_left.y = OsdDrawY(*display, GS_FIXED((s32)y - source.m_padding));
    gs_xyz bottom_right{};
    bottom_right.x = display->draw_x
           + GS_FIXED((s32)x - source.m_padding) + GS_FIXED(source.m_width) * scale_percent / 100;
    bottom_right.y = OsdDrawY(*display, GS_FIXED((s32)y - source.m_padding)
           + GS_FIXED(source.m_height) * scale_percent / 100);

    packet[0] = gif_tag(6, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(primitive.value, GS_REG_PRIM);
    packet[2] = gif_ad(rgbaq.value, GS_REG_RGBAQ);
    packet[3] = gif_ad(top_left_uv.value, GS_REG_UV);
    packet[4] = gif_ad(top_left.value, GS_REG_XYZ2);
    packet[5] = gif_ad(bottom_right_uv.value, GS_REG_UV);
    packet[6] = gif_ad(bottom_right.value, GS_REG_XYZ2);
    gif_path3_submit(packet, GS_FONT_GLYPH_PACKET_QWORDS);
}

static u8 FadedAlpha(u8 alpha, s32 x, u16 left, u16 right,
                      u16 fade_width)
{
    if (x <= left || x >= right)
    {
        return 0;
    }

    u32 scale = 256;

    if (fade_width != 0 && x < (s32)left + fade_width)
    {
        scale = (u32)(x - left) * 256 / fade_width;
    }

    if (fade_width != 0 && x > (s32)right - fade_width)
    {
        const u32 right_scale = (u32)(right - x) * 256 / fade_width;

        if (right_scale < scale)
        {
            scale = right_scale;
        }
    }

    return (u8)((u32)alpha * scale / 256);
}

static void SubmitFadedGlyph(const gs_display_config *display, u16 cell,
                               s16 x, u16 y, u16 left, u16 right,
                               u16 fade_width, Color color, bool glow)
{
    qword packet[14] ALIGN(16);
    const GlyphSource source = FindGlyphSource(cell, glow);
    const s32 left_x = (s32)x - source.m_padding;
    const s32 right_x = left_x + source.m_width;
    const u8 left_alpha = FadedAlpha(
        color.m_alpha, left_x, left, right, fade_width);
    const u8 right_alpha = FadedAlpha(
        color.m_alpha, right_x, left, right, fade_width);
    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_TRIANGLE_STRIP;
    primitive.gouraud = true;
    primitive.textured = true;
    primitive.alpha_blend = true;
    primitive.fixed_uv = true;

    gs_rgbaq colors[2] =
    {
        {
            .red = color.m_red, .green = color.m_green, .blue = color.m_blue,
            .alpha = left_alpha, .q = 1.0f
        },
        {
            .red = color.m_red, .green = color.m_green, .blue = color.m_blue,
            .alpha = right_alpha, .q = 1.0f
        },
    };

    const u16 source_left = source.m_x;
    const u16 source_top = source.m_y;
    const u16 source_right = source.m_x + source.m_width;
    const u16 source_bottom = source.m_y + source.m_height;
    gs_uv uv[4]{};
    uv[0].u = GS_FIXED(source_left) + GS_TEXEL_CENTER;
    uv[0].v = GS_FIXED(source_top) + GS_TEXEL_CENTER;
    uv[1].u = GS_FIXED(source_left) + GS_TEXEL_CENTER;
    uv[1].v = GS_FIXED(source_bottom) - GS_TEXEL_CENTER;
    uv[2].u = GS_FIXED(source_right) - GS_TEXEL_CENTER;
    uv[2].v = GS_FIXED(source_top) + GS_TEXEL_CENTER;
    uv[3].u = GS_FIXED(source_right) - GS_TEXEL_CENTER;
    uv[3].v = GS_FIXED(source_bottom) - GS_TEXEL_CENTER;
    const u16 top = OsdDrawY(*display, GS_FIXED((s32)y - source.m_padding));
    const u16 bottom = OsdDrawY(*display, GS_FIXED((s32)y - source.m_padding + source.m_height));
    gs_xyz positions[4]{};
    positions[0].x = display->draw_x + GS_FIXED(left_x);
    positions[0].y = top;
    positions[1].x = display->draw_x + GS_FIXED(left_x);
    positions[1].y = bottom;
    positions[2].x = display->draw_x + GS_FIXED(right_x);
    positions[2].y = top;
    positions[3].x = display->draw_x + GS_FIXED(right_x);
    positions[3].y = bottom;

    packet[0] = gif_tag(13, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(primitive.value, GS_REG_PRIM);

    for (u32 index = 0; index < ARRAY_SIZE(uv); ++index)
    {
        const u32 base = 2 + index * 3;
        packet[base] = gif_ad(colors[index >= 2].value, GS_REG_RGBAQ);
        packet[base + 1] = gif_ad(uv[index].value, GS_REG_UV);
        packet[base + 2] = gif_ad(positions[index].value, GS_REG_XYZ2);
    }

    gif_path3_submit(packet, 14);
}

// Loads the glyph into the atlas if it is not there yet.
static s32 FindGlyph(const Font *font, u32 codepoint)
{
    return font->m_glyphs->Find(FontDisplayCodepoint(codepoint));
}

static bool IsFontValid(const Font *font)
{
    if (font == nullptr || font->m_glyphs == nullptr)
    {
        return false;
    }

    const bool aligned = font->m_atlas_address % GS_TEXTURE_BLOCK_BYTES == 0
                      && font->m_clut_address % GS_TEXTURE_BLOCK_BYTES == 0
                      && font->m_glow_clut_address % GS_TEXTURE_BLOCK_BYTES == 0;
    return aligned;
}

u32 FontMeasureText(const Font *font,
                         const char *text, usize length)
{
    if (!IsFontValid(font) || text == nullptr)
    {
        return 0;
    }

    u32 width = 0;
    u32 maximum_width = 0;

    for (usize index = 0; index < length;)
    {
        usize consumed;
        const u32 character = DecodeUtf8(
            text + index, length - index, &consumed);
        index += consumed;

        if (character == '\n')
        {
            if (width > maximum_width)
            {
                maximum_width = width;
            }

            width = 0;
            continue;
        }

        const s32 glyph = FindGlyph(font, character);

        if (glyph < 0)
        {
            continue;
        }

        const u8 advance = font->m_glyphs->Advance(glyph);

        if (width > (u32)-1 - advance)
        {
            return (u32)-1;
        }

        width += advance;
    }

    if (width > maximum_width)
    {
        return width;
    }

    return maximum_width;
}

static bool DrawText(const gs_display_config *display,
                      const Font *font,
                      const char *text, usize length,
                      s16 x, u16 y, Color color,
                      bool additive, bool bilinear, bool glow, u8 scale_percent = 100)
{
    if (display == nullptr || !IsFontValid(font) || text == nullptr)
    {
        return false;
    }

    SubmitFontContext(font, glow, additive, bilinear);
    const u16 start_x = x;

    for (usize index = 0; index < length;)
    {
        usize consumed;
        const u32 character = DecodeUtf8(
            text + index, length - index, &consumed);
        index += consumed;

        if (character == '\n')
        {
            x = start_x;
            y += FONT_CELL_HEIGHT * scale_percent / 100;
            continue;
        }

        const s32 glyph = FindGlyph(font, character);

        if (glyph < 0)
        {
            continue;
        }

        SubmitGlyph(display, (u16)glyph, x, y, color, glow, scale_percent);
        x += (font->m_glyphs->Advance(glyph) * scale_percent + 50) / 100;
    }

    gif_path3_wait_idle();
    return true;
}

static bool DrawTextFaded(const gs_display_config *display,
                            const Font *font,
                            const char *text, usize length,
                            s16 x, u16 y, u16 left, u16 right,
                            u16 fade_width, Color color, bool glow)
{
    if (display == nullptr || !IsFontValid(font) || text == nullptr || left >= right)
    {
        return false;
    }

    SubmitFontContext(font, glow, glow, true);

    for (usize index = 0; index < length;)
    {
        usize consumed;
        const u32 character = DecodeUtf8(
            text + index, length - index, &consumed);
        index += consumed;
        const s32 glyph = FindGlyph(font, character);

        if (glyph < 0)
        {
            continue;
        }

        const u16 advance = font->m_glyphs->Advance(glyph);

        if ((s32)x + advance > left && x < (s32)right)
        {
            SubmitFadedGlyph(display, (u16)glyph, x, y,
                               left, right, fade_width, color, glow);
        }

        x += advance;
    }

    gif_path3_wait_idle();
    return true;
}

static bool g_high_contrast;

void FontSetHighContrast(bool enabled)
{
    g_high_contrast = enabled;
}

static u8 Brighten(u8 channel)
{
    return static_cast<u8>(channel + (0xff - channel) / 2);
}

static Color ContrastColor(Color color)
{
    constexpr u32 full_alpha = 0x80;

    if (!g_high_contrast)
    {
        return color;
    }

    u32 alpha = color.m_alpha * 3u / 2u;

    if (alpha > full_alpha)
    {
        alpha = full_alpha;
    }

    return Color
    {
        .m_red = Brighten(color.m_red),
        .m_green = Brighten(color.m_green),
        .m_blue = Brighten(color.m_blue),
        .m_alpha = static_cast<u8>(alpha),
    };
}

bool FontDrawText(const gs_display_config *display,
                       const Font *font,
                       const char *text, usize length,
                       s16 x, u16 y, Color color, u8 scale_percent)
{
    color = ContrastColor(color);
    return DrawText(display, font, text, length, x, y, color,
                     false, true, false, scale_percent);
}

bool FontDrawTextGlow(const gs_display_config *display,
                            const Font *font,
                            const char *text, usize length,
                            s16 x, u16 y, Color color)
{
    return DrawText(display, font, text, length, x, y, color,
                     true, true, true);
}

bool FontDrawTextFaded(const gs_display_config *display,
                             const Font *font,
                             const char *text, usize length,
                             s16 x, u16 y, u16 left, u16 right,
                             u16 fade_width, Color color)
{
    color = ContrastColor(color);
    return DrawTextFaded(display, font, text, length, x, y,
                           left, right, fade_width, color, false);
}

bool FontDrawTextGlowFaded(const gs_display_config *display,
                                  const Font *font,
                                  const char *text, usize length,
                                  s16 x, u16 y, u16 left, u16 right,
                                  u16 fade_width, Color color)
{
    return DrawTextFaded(display, font, text, length, x, y,
                           left, right, fade_width, color, true);
}
