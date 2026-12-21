// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/shared/gs.h>
#include <ee/types.h>

enum
{
    GS_SPRITE_PACKET_QWORDS = 5
};

// Layout Y coordinates are display lines.
inline constexpr u16 OsdDrawY(const gs_display_config& display, s32 fixed_y)
{
    return static_cast<u16>(display.draw_y + fixed_y);
}

typedef struct Color
{
    u8 m_red;
    u8 m_green;
    u8 m_blue;
    u8 m_alpha;
} Color;

/* Coordinates are GS 12.4 fixed-point values. */
void SpritePacket(qword *packet,
                      u16 x0, s32 y0, u16 x1, s32 y1, Color color,
                bool alpha_blend = false);

enum
{
    GS_TRIANGLE_PACKET_QWORDS = 6
};

void TrianglePacket(qword *packet,
                        u16 x0, u16 y0, u16 x1, u16 y1,
                        u16 x2, u16 y2, u32 z, Color color,
                        bool alpha_blend);

enum
{
    GS_GRADIENT_TRIANGLE_PACKET_QWORDS = 8
};

void GradientTrianglePacket(qword *packet,
                                 u16 x0, u16 y0, Color color0,
                                 u16 x1, u16 y1, Color color1,
                                 u16 x2, u16 y2, Color color2,
                                 u32 z);

typedef struct TexturedVertex
{
    u16 m_x;
    u16 m_y;
    u16 m_u;
    u16 m_v;
    u32 m_z;
    Color m_color;
} TexturedVertex;

enum
{
    GS_TEXTURED_TRIANGLE_PACKET_QWORDS = 14
};

void TexturedTrianglePacket(qword *packet,
                                 const TexturedVertex *vertices,
                                 u32 texture_address);

void SetAdditiveBlending();
void SetAlphaBlending();

void BlitTexture(const gs_display_config *display,
                     u32 texture_address, u16 texture_width,
                     u16 texture_height, u16 x, u16 y,
                     u16 width, u16 height, Color color,
                     bool alpha_blend, bool bilinear,
                     bool use_texture_alpha,
                     s16 x_offset, s16 y_offset, u32 depth = 0);
void BlitTextureRegion(const gs_display_config *display,
                            u32 texture_address, u16 texture_width,
                            u16 texture_height, u16 source_x,
                            u16 source_y, u16 source_width,
                            u16 source_height, u16 x, u16 y,
                            u16 width, u16 height, Color color,
                            bool alpha_blend, bool bilinear,
                            bool use_texture_alpha,
                            s16 x_offset, s16 y_offset, u32 depth = 0);

struct ScreenVertex
{
    u16 m_x;
    u16 m_y;
    float m_depth;
};

void DrawSprite(const gs_display_config& display,
                u16 x0, s32 y0, u16 x1, s32 y1, Color color,
                bool alpha_blend = false);
void DrawTriangle(const gs_display_config& display,
                  const ScreenVertex& first, const ScreenVertex& second,
                  const ScreenVertex& third, Color color,
                  bool alpha_blend = false);
void DrawGradientTriangle(const gs_display_config& display,
                          const ScreenVertex& first, Color first_color,
                          const ScreenVertex& second, Color second_color,
                          const ScreenVertex& third, Color third_color);

struct alignas(16) SolidVertex
{
    s32 m_x;
    s32 m_y;
    u32 m_z;
};

struct SolidTriangle
{
    SolidVertex m_vertices[3];
    Color m_color;
};

void DrawSolidTriangles(const gs_display_config& display,
                        const SolidTriangle* triangles, usize count, bool alpha_blend);

// A triangle with a colour and a fog coefficient at each vertex, both
// blended across it. Fog runs from 255, clear, to 0, all fog colour.
struct ShadedTriangle
{
    SolidVertex m_vertices[3];
    Color m_colors[3];
    u8 m_fog[3];
};

void SetFogColor(Color color);
void DrawShadedTriangles(const gs_display_config& display,
                         const ShadedTriangle* triangles, usize count,
                         bool alpha_blend, bool fogged = false);
