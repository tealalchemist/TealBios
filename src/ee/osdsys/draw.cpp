// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/draw.hpp>

#include <ee/hw/gif.h>
#include <ee/shared/gif.h>

void SpritePacket(qword *packet,
                      u16 x0, s32 y0, u16 x1, s32 y1, Color color, bool alpha_blend)
{
    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_SPRITE;
    primitive.alpha_blend = alpha_blend;
    gs_rgbaq rgbaq{};
    rgbaq.red = color.m_red;
    rgbaq.green = color.m_green;
    rgbaq.blue = color.m_blue;
    rgbaq.alpha = color.m_alpha;
    rgbaq.q = 0x3f800000;
    gs_xyz top_left{};
    top_left.x = x0;
    top_left.y = y0;
    gs_xyz bottom_right{};
    bottom_right.x = x1;
    bottom_right.y = y1;

    packet[0] = gif_tag(4, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(primitive.value, GS_REG_PRIM);
    packet[2] = gif_ad(rgbaq.value, GS_REG_RGBAQ);
    packet[3] = gif_ad(top_left.value, GS_REG_XYZ2);
    packet[4] = gif_ad(bottom_right.value, GS_REG_XYZ2);
}

void TrianglePacket(qword *packet,
                        u16 x0, u16 y0, u16 x1, u16 y1,
                        u16 x2, u16 y2, u32 z, Color color,
                        bool alpha_blend)
{
    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_TRIANGLE;
    primitive.alpha_blend = alpha_blend;
    gs_rgbaq rgbaq{};
    rgbaq.red = color.m_red;
    rgbaq.green = color.m_green;
    rgbaq.blue = color.m_blue;
    rgbaq.alpha = color.m_alpha;
    rgbaq.q = 0x3f800000;
    gs_xyz first{};
    first.x = x0;
    first.y = y0;
    first.z = z;
    gs_xyz second{};
    second.x = x1;
    second.y = y1;
    second.z = z;
    gs_xyz third{};
    third.x = x2;
    third.y = y2;
    third.z = z;

    packet[0] = gif_tag(5, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(primitive.value, GS_REG_PRIM);
    packet[2] = gif_ad(rgbaq.value, GS_REG_RGBAQ);
    packet[3] = gif_ad(first.value, GS_REG_XYZ2);
    packet[4] = gif_ad(second.value, GS_REG_XYZ2);
    packet[5] = gif_ad(third.value, GS_REG_XYZ2);
}

void GradientTrianglePacket(qword *packet,
                                 u16 x0, u16 y0, Color color0,
                                 u16 x1, u16 y1, Color color1,
                                 u16 x2, u16 y2, Color color2,
                                 u32 z)
{
    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_TRIANGLE;
    primitive.gouraud = true;
    primitive.alpha_blend = true;

    gs_rgbaq colors[3] =
    {
        {
            .red = color0.m_red, .green = color0.m_green, .blue = color0.m_blue,
            .alpha = color0.m_alpha, .q = 0x3f800000
        },
        {
            .red = color1.m_red, .green = color1.m_green, .blue = color1.m_blue,
            .alpha = color1.m_alpha, .q = 0x3f800000
        },
        {
            .red = color2.m_red, .green = color2.m_green, .blue = color2.m_blue,
            .alpha = color2.m_alpha, .q = 0x3f800000
        },
    };

    gs_xyz positions[3]{};
    positions[0].x = x0;
    positions[0].y = y0;
    positions[0].z = z;
    positions[1].x = x1;
    positions[1].y = y1;
    positions[1].z = z;
    positions[2].x = x2;
    positions[2].y = y2;
    positions[2].z = z;

    packet[0] = gif_tag(7, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(primitive.value, GS_REG_PRIM);
    packet[2] = gif_ad(colors[0].value, GS_REG_RGBAQ);
    packet[3] = gif_ad(positions[0].value, GS_REG_XYZ2);
    packet[4] = gif_ad(colors[1].value, GS_REG_RGBAQ);
    packet[5] = gif_ad(positions[1].value, GS_REG_XYZ2);
    packet[6] = gif_ad(colors[2].value, GS_REG_RGBAQ);
    packet[7] = gif_ad(positions[2].value, GS_REG_XYZ2);
}

void TexturedTrianglePacket(qword *packet,
                                 const TexturedVertex *vertices,
                                 u32 texture_address)
{
    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_TRIANGLE;
    primitive.gouraud = true;
    primitive.textured = true;
    primitive.fixed_uv = true;
    gs_tex0 texture{};
    texture.tbp0 = texture_address / 256;
    texture.tbw = 2;
    texture.psm = GS_PSMCT16;
    texture.tw = 7;
    texture.th = 7;
    texture.tcc = false;
    texture.tfx = 0;
    gs_tex1 filtering{};
    filtering.mmag = true;
    filtering.mmin = true;
    gs_clamp clamp{};
    clamp.wms = 1;
    clamp.wmt = 1;
    clamp.maxu = 127;
    clamp.maxv = 127;

    packet[0] = gif_tag(13, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(primitive.value, GS_REG_PRIM);
    packet[2] = gif_ad(texture.value, GS_REG_TEX0_1);
    packet[3] = gif_ad(filtering.value, GS_REG_TEX1_1);
    packet[4] = gif_ad(clamp.value, GS_REG_CLAMP_1);

    for (u32 index = 0; index < 3; ++index)
    {
        const TexturedVertex *vertex = &vertices[index];
        gs_rgbaq color{};
        color.red = vertex->m_color.m_red;
        color.green = vertex->m_color.m_green;
        color.blue = vertex->m_color.m_blue;
        color.alpha = vertex->m_color.m_alpha;
        color.q = 0x3f800000;
        gs_uv uv{};
        uv.u = vertex->m_u;
        uv.v = vertex->m_v;
        gs_xyz position{};
        position.x = vertex->m_x;
        position.y = vertex->m_y;
        position.z = vertex->m_z >> 16;
        const u32 base = 5 + index * 3;
        packet[base] = gif_ad(color.value, GS_REG_RGBAQ);
        packet[base + 1] = gif_ad(uv.value, GS_REG_UV);
        packet[base + 2] = gif_ad(position.value, GS_REG_XYZ2);
    }
}

static void SetBlending(bool additive)
{
    qword packet[2] ALIGN(16);
    gs_alpha alpha{};
    alpha.a = 0;
    alpha.b = 1;

    if (additive)
    {
        alpha.b = 2;
    }

    alpha.c = 0;
    alpha.d = 1;
    packet[0] = gif_tag(1, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(alpha.value, GS_REG_ALPHA_1);
    gif_path3_submit(packet, 2);
}

void SetAdditiveBlending()
{
    SetBlending(true);
}

void SetAlphaBlending()
{
    SetBlending(false);
}

enum
{
    GS_TEXTURE_BLOCK_BYTES = 256,
    GS_TEXTURE_BUFFER_WIDTH_PIXELS = 64,
    GS_BLIT_PACKET_QWORDS = 11,
};

static u8 DimensionExponent(u16 dimension)
{
    u8 exponent = 0;

    for (u16 value = 1; value < dimension; value <<= 1)
    {
        ++exponent;
    }

    return exponent;
}

void BlitTexture(const gs_display_config *display,
                     u32 texture_address, u16 texture_width,
                     u16 texture_height, u16 x, u16 y,
                     u16 width, u16 height, Color color,
                     bool alpha_blend, bool bilinear,
                     bool use_texture_alpha,
                     s16 x_offset, s16 y_offset, u32 depth)
{
    BlitTextureRegion(display, texture_address,
                           texture_width, texture_height,
                           0, 0, texture_width, texture_height,
                           x, y, width, height, color,
                           alpha_blend, bilinear, use_texture_alpha,
                           x_offset, y_offset, depth);
}

void BlitTextureRegion(const gs_display_config *display,
                            u32 texture_address, u16 texture_width,
                            u16 texture_height, u16 source_x,
                            u16 source_y, u16 source_width,
                            u16 source_height, u16 x, u16 y,
                            u16 width, u16 height, Color color,
                            bool alpha_blend, bool bilinear,
                            bool use_texture_alpha,
                            s16 x_offset, s16 y_offset, u32 depth)
{
    qword packet[GS_BLIT_PACKET_QWORDS] ALIGN(16);
    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_SPRITE;
    primitive.textured = true;
    primitive.alpha_blend = alpha_blend;
    primitive.fixed_uv = true;
    gs_rgbaq rgbaq{};
    rgbaq.red = color.m_red;
    rgbaq.green = color.m_green;
    rgbaq.blue = color.m_blue;
    rgbaq.alpha = color.m_alpha;
    rgbaq.q = 0x3f800000;
    gs_tex0 texture{};
    texture.tbp0 = texture_address / GS_TEXTURE_BLOCK_BYTES;
    texture.tbw = texture_width / GS_TEXTURE_BUFFER_WIDTH_PIXELS;
    texture.psm = GS_PSMCT32;
    texture.tw = DimensionExponent(texture_width);
    texture.th = DimensionExponent(texture_height);
    texture.tcc = use_texture_alpha;
    gs_tex1 filtering{};
    filtering.mmag = bilinear;
    filtering.mmin = bilinear;
    gs_clamp clamp{};
    clamp.wms = 1;
    clamp.wmt = 1;
    clamp.maxu = texture_width - 1;
    clamp.maxv = texture_height - 1;
    gs_uv uv0{};
    uv0.u = GS_FIXED(source_x) + GS_TEXEL_CENTER;
    uv0.v = GS_FIXED(source_y) + GS_TEXEL_CENTER;
    gs_uv uv1{};
    uv1.u = GS_FIXED(source_x + source_width) - GS_TEXEL_CENTER;
    uv1.v = GS_FIXED(source_y + source_height) - GS_TEXEL_CENTER;
    gs_xyz xy0{};
    xy0.x = (u16)(display->draw_x + GS_FIXED(x) + x_offset);
    xy0.y = OsdDrawY(*display, GS_FIXED(y) + y_offset);
    xy0.z = depth;
    gs_xyz xy1{};
    xy1.x = (u16)(display->draw_x + GS_FIXED(x + width) + x_offset);
    xy1.y = OsdDrawY(*display, GS_FIXED(y + height) + y_offset);
    xy1.z = depth;

    packet[0] = gif_tag(10, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(0, GS_REG_TEXFLUSH);
    packet[2] = gif_ad(primitive.value, GS_REG_PRIM);
    packet[3] = gif_ad(rgbaq.value, GS_REG_RGBAQ);
    packet[4] = gif_ad(texture.value, GS_REG_TEX0_1);
    packet[5] = gif_ad(filtering.value, GS_REG_TEX1_1);
    packet[6] = gif_ad(clamp.value, GS_REG_CLAMP_1);
    packet[7] = gif_ad(uv0.value, GS_REG_UV);
    packet[8] = gif_ad(xy0.value, GS_REG_XYZ2);
    packet[9] = gif_ad(uv1.value, GS_REG_UV);
    packet[10] = gif_ad(xy1.value, GS_REG_XYZ2);
    gif_path3_submit(packet, GS_BLIT_PACKET_QWORDS);
}

void DrawSprite(const gs_display_config& display,
                u16 x0, s32 y0, u16 x1, s32 y1, Color color, bool alpha_blend)
{
    qword packet[GS_SPRITE_PACKET_QWORDS] ALIGN(16);
    SpritePacket(packet,
                     display.draw_x + GS_FIXED(x0),
                     OsdDrawY(display, GS_FIXED(y0)),
                     display.draw_x + GS_FIXED(x1),
                     OsdDrawY(display, GS_FIXED(y1)),
                     color, alpha_blend);
    gif_path3_submit(packet, GS_SPRITE_PACKET_QWORDS);
}

void DrawTriangle(const gs_display_config& display,
                  const ScreenVertex& first,
                  const ScreenVertex& second,
                  const ScreenVertex& third, Color color,
                  bool alpha_blend)
{
    qword packet[GS_TRIANGLE_PACKET_QWORDS] ALIGN(16);
    TrianglePacket(packet,
                       display.draw_x + first.m_x,
                       OsdDrawY(display, first.m_y),
                       display.draw_x + second.m_x,
                       OsdDrawY(display, second.m_y),
                       display.draw_x + third.m_x,
                       OsdDrawY(display, third.m_y),
                       0, color, alpha_blend);
    gif_path3_submit(packet, GS_TRIANGLE_PACKET_QWORDS);
}

void DrawGradientTriangle(const gs_display_config& display,
                          const ScreenVertex& first, Color first_color,
                          const ScreenVertex& second, Color second_color,
                          const ScreenVertex& third, Color third_color)
{
    qword packet[GS_GRADIENT_TRIANGLE_PACKET_QWORDS] ALIGN(16);
    GradientTrianglePacket(
        packet,
        display.draw_x + first.m_x,
        OsdDrawY(display, first.m_y), first_color,
        display.draw_x + second.m_x,
        OsdDrawY(display, second.m_y), second_color,
        display.draw_x + third.m_x,
        OsdDrawY(display, third.m_y), third_color, 0);
    gif_path3_submit(packet, GS_GRADIENT_TRIANGLE_PACKET_QWORDS);
}

void DrawSolidTriangles(const gs_display_config& display,
                        const SolidTriangle* triangles, usize count, bool alpha_blend)
{
    constexpr usize batch_size = 64;
    qword packet[2 + batch_size * 4] ALIGN(16);
    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_TRIANGLE;
    primitive.alpha_blend = alpha_blend;
    packet[1] = gif_ad(primitive.value, GS_REG_PRIM);

    while (count != 0)
    {
        usize batch = batch_size;

        if (count < batch_size)
        {
            batch = count;
        }

        packet[0] = gif_tag(1 + batch * 4, true, false, 0,
                            GIF_FORMAT_PACKED, 1, GIF_REG_A_D);
        usize next = 2;

        for (usize index = 0; index < batch; ++index)
        {
            const SolidTriangle& triangle = triangles[index];
            gs_rgbaq color{};
            color.red = triangle.m_color.m_red;
            color.green = triangle.m_color.m_green;
            color.blue = triangle.m_color.m_blue;
            color.alpha = triangle.m_color.m_alpha;
            color.q = 0x3f800000;
            packet[next++] = gif_ad(color.value, GS_REG_RGBAQ);

            for (const SolidVertex& vertex : triangle.m_vertices)
            {
                gs_xyz position{};
                position.x = static_cast<u16>(display.draw_x + vertex.m_x);
                position.y = OsdDrawY(display, vertex.m_y);
                position.z = vertex.m_z >> 16;
                packet[next++] = gif_ad(position.value, GS_REG_XYZ2);
            }
        }

        gif_path3_submit(packet, next);
        triangles += batch;
        count -= batch;
    }
}

void SetFogColor(Color color)
{
    qword packet[2] ALIGN(16);
    gs_fogcol fog{};
    fog.red = color.m_red;
    fog.green = color.m_green;
    fog.blue = color.m_blue;
    packet[0] = gif_tag(1, true, false, 0, GIF_FORMAT_PACKED, 1,
                        GIF_REG_A_D);
    packet[1] = gif_ad(fog.value, GS_REG_FOGCOL);
    gif_path3_submit(packet, 2);
}

void DrawShadedTriangles(const gs_display_config& display,
                         const ShadedTriangle* triangles, usize count,
                         bool alpha_blend, bool fogged)
{
    constexpr usize batch_size = 32;
    qword packet[2 + batch_size * 6] ALIGN(16);
    gs_prim primitive{};
    primitive.primitive = GS_PRIMITIVE_TRIANGLE;
    primitive.gouraud = true;
    primitive.alpha_blend = alpha_blend;
    primitive.fog = fogged;
    packet[1] = gif_ad(primitive.value, GS_REG_PRIM);

    while (count != 0)
    {
        usize batch = batch_size;

        if (count < batch_size)
        {
            batch = count;
        }

        packet[0] = gif_tag(1 + batch * 6, true, false, 0,
                            GIF_FORMAT_PACKED, 1, GIF_REG_A_D);
        usize next = 2;

        for (usize index = 0; index < batch; ++index)
        {
            const ShadedTriangle& triangle = triangles[index];

            for (u32 corner = 0; corner < 3; ++corner)
            {
                const Color& vertex_color = triangle.m_colors[corner];
                const SolidVertex& vertex = triangle.m_vertices[corner];
                gs_rgbaq color{};
                color.red = vertex_color.m_red;
                color.green = vertex_color.m_green;
                color.blue = vertex_color.m_blue;
                color.alpha = vertex_color.m_alpha;
                color.q = 0x3f800000;
                packet[next++] = gif_ad(color.value, GS_REG_RGBAQ);
                gs_xyzf position{};
                position.x = static_cast<u16>(display.draw_x + vertex.m_x);
                position.y = OsdDrawY(display, vertex.m_y);
                position.z = vertex.m_z >> 16;
                position.f = triangle.m_fog[corner];
                packet[next++] = gif_ad(position.value, GS_REG_XYZF2);
            }
        }

        gif_path3_submit(packet, next);
        triangles += batch;
        count -= batch;
    }
}
