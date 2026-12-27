// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/accent.hpp>
#include <ee/osdsys/accessibility.hpp>
#include <ee/osdsys/osd_scene.hpp>

#include <ee/osdsys/renderer.hpp>

struct CubeFace
{
    u8 m_first;
    u8 m_second;
    u8 m_third;
    u8 m_fourth;
    Vector3 m_normal;
};

// Corners are numbered -x -y -z, +x -y -z, +x +y -z, -x +y -z, then the same
// at +z. Faces wind so that one turned away has a non-negative screen area.
constexpr CubeFace cube_faces[] =
{
    {.m_first = 0, .m_second = 1, .m_third = 2, .m_fourth = 3, .m_normal = {0.0f, 0.0f, -1.0f}},
    {.m_first = 5, .m_second = 4, .m_third = 7, .m_fourth = 6, .m_normal = {0.0f, 0.0f, 1.0f}},
    {.m_first = 4, .m_second = 0, .m_third = 3, .m_fourth = 7, .m_normal = {-1.0f, 0.0f, 0.0f}},
    {.m_first = 1, .m_second = 5, .m_third = 6, .m_fourth = 2, .m_normal = {1.0f, 0.0f, 0.0f}},
    {.m_first = 3, .m_second = 2, .m_third = 6, .m_fourth = 7, .m_normal = {0.0f, 1.0f, 0.0f}},
    {.m_first = 4, .m_second = 5, .m_third = 1, .m_fourth = 0, .m_normal = {0.0f, -1.0f, 0.0f}},
};

static s32 ScreenArea(const ScreenVertex& first, const ScreenVertex& second, const ScreenVertex& third)
{
    return (static_cast<s32>(second.m_x) - first.m_x) * (static_cast<s32>(third.m_y) - first.m_y)
         - (static_cast<s32>(second.m_y) - first.m_y) * (static_cast<s32>(third.m_x) - first.m_x);
}

ScreenVertex ProjectOsdPoint(const Vector3& point)
{
    // A long lens keeps the cube from skewing as it turns.
    constexpr float focal_length = 400.0f;
    const float inverse_depth = 1.0f / point.Z();

    return
    {
        .m_x = static_cast<u16>((320.0f
                              + point.X() * focal_length * inverse_depth)
                              * 16.0f),
        .m_y = static_cast<u16>((240.0f
                              - point.Y() * focal_length * inverse_depth)
                              * 16.0f),
        .m_depth = point.Z(),
    };
}

static float Dot(const Vector3& first, const Vector3& second)
{
    return first.X() * second.X() + first.Y() * second.Y() + first.Z() * second.Z();
}

// Shades a face from its camera-space normal and centre. A glow term keeps every face lit,
// a light from the upper left brightens faces turned toward it, and faces pointing at the
// viewer brighten so the cube looks lit from inside. Faces turned fully to the light pick
// up a little white.
static Color ShadeCubeFace(const Vector3& normal, const Vector3& center, u8 intensity, u8 alpha)
{
    constexpr float glow = 0.56f;
    constexpr float key = 0.36f;
    constexpr float facing = 0.28f;
    constexpr float highlight = 0.4f;
    constexpr Vector3 light{-0.4963f, 0.7444f, -0.4467f};

    const float inverse_distance = 1.0f / SquareRoot(Dot(center, center));
    float lit = Dot(normal, light);
    float toward_viewer = -Dot(normal, center) * inverse_distance;

    if (lit < 0.0f)
    {
        lit = 0.0f;
    }

    if (toward_viewer < 0.0f)
    {
        toward_viewer = 0.0f;
    }

    const float lit_cubed = lit * lit * lit;
    const float white = highlight * lit_cubed * lit_cubed;
    const float brightness = glow + key * lit + facing * toward_viewer;
    float shade = intensity * brightness;

    if (shade > 255.0f)
    {
        shade = 255.0f;
    }

    const Color accent = OsdAccent(static_cast<u8>(shade), alpha);
    const auto channel = [white](u8 value)
    {
        const float lit_value = value + 255.0f * white;
        return static_cast<u8>(Minimum(lit_value, 255.0f));
    };

    return Color
    {
        .m_red = channel(accent.m_red),
        .m_green = channel(accent.m_green),
        .m_blue = channel(accent.m_blue),
        .m_alpha = alpha,
    };
}

static void DrawCubeGeometry(const gs_display_config& display,
                      float x, float yaw, float pitch,
                      float bob, float scale, u8 intensity, u8 alpha,
                      bool alpha_blend)
{
    constexpr float half_size = 0.84f;
    constexpr Vector3 vertices[] =
    {
        {-half_size, -half_size, -half_size}, {half_size, -half_size, -half_size},
        {half_size, half_size, -half_size}, {-half_size, half_size, -half_size},
        {-half_size, -half_size, half_size}, {half_size, -half_size, half_size},
        {half_size, half_size, half_size}, {-half_size, half_size, half_size},
    };

    const Matrix4 rotation = Matrix4::RotationY(yaw) * Matrix4::RotationX(pitch);
    const Matrix4 transform = Matrix4::Translation(x, bob, osd_object_z)
                            * rotation
                            * Matrix4::Scaling(scale);
    ScreenVertex projected[8];

    for (u32 index = 0; index < ARRAY_SIZE(projected); ++index)
    {
        projected[index] = ProjectOsdPoint(transform.TransformPoint(vertices[index]));
    }

    for (const CubeFace& face : cube_faces)
    {
        const ScreenVertex& first = projected[face.m_first];
        const ScreenVertex& second = projected[face.m_second];
        const ScreenVertex& third = projected[face.m_third];

        if (ScreenArea(first, second, third) >= 0)
        {
            continue;
        }

        const Vector3 normal = rotation.TransformPoint(face.m_normal);
        const Vector3 center = transform.TransformPoint(Vector3
        {
            face.m_normal.X() * half_size,
            face.m_normal.Y() * half_size,
            face.m_normal.Z() * half_size,
        });
        const Color color = ShadeCubeFace(normal, center, intensity, alpha);

        DrawTriangle(display, first, second, third, color, alpha_blend);
        DrawTriangle(display, first, third, projected[face.m_fourth], color, alpha_blend);
    }
}

void DrawOsdVoxelIcon(const gs_display_config& display, const OsdVoxelIcon& icon,
                      float yaw, float pitch, float bob, float scale)
{
    // The longer side spans what a save icon does.
    constexpr float half_extent = 0.85f;
    constexpr u8 intensity = 0xe8;
    constexpr u8 alpha = 0x80;
    constexpr float depth_scale = 268435456.0f;

    const u32 width = icon.m_width;
    const u32 height = icon.m_height;
    u32 cells_across = width;

    if (height > cells_across)
    {
        cells_across = height;
    }

    const float cell_size = 2.0f * half_extent / static_cast<float>(cells_across);
    const Matrix4 rotation = Matrix4::RotationY(yaw) * Matrix4::RotationX(pitch);
    const Matrix4 transform = Matrix4::Translation(osd_object_x, bob, osd_object_z)
                            * rotation
                            * Matrix4::Scaling(cell_size * scale);

    // In cell units, centred on the icon; rows run downward.
    const float left = -0.5f * static_cast<float>(width);
    const float top = 0.5f * static_cast<float>(height);
    const float depth = static_cast<float>(icon.m_depth);
    const float front = -0.5f * depth;

    constexpr usize batch_size = 32;
    ShadedTriangle triangles[batch_size];
    usize triangle_count = 0;

    const auto solid = [&](const ScreenVertex& vertex)
    {
        u32 z = 0xffffffff;

        if (vertex.m_depth > 0.001f)
        {
            z = static_cast<u32>(depth_scale / vertex.m_depth);
        }

        return SolidVertex{.m_x = vertex.m_x, .m_y = vertex.m_y, .m_z = z};
    };

    const auto add_triangle = [&](const ScreenVertex& first, const ScreenVertex& second,
                                  const ScreenVertex& third, Color color)
    {
        triangles[triangle_count++] =
        {
            .m_vertices = {solid(first), solid(second), solid(third)},
            .m_colors = {color, color, color},
            .m_fog = {},
        };

        if (triangle_count == batch_size)
        {
            DrawShadedTriangles(display, triangles, triangle_count, false);
            triangle_count = 0;
        }
    };

    for (u32 row = 0; row < height; ++row)
    {
        for (u32 column = 0; column < width; ++column)
        {
            if (!icon.Filled(static_cast<s32>(column), static_cast<s32>(row)))
            {
                continue;
            }

            const float x0 = left + static_cast<float>(column);
            const float x1 = x0 + 1.0f;
            const float y1 = top - static_cast<float>(row);
            const float y0 = y1 - 1.0f;
            const float z1 = front + depth;
            const Vector3 corners[] =
            {
                {x0, y0, front}, {x1, y0, front}, {x1, y1, front}, {x0, y1, front},
                {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1},
            };

            ScreenVertex projected[ARRAY_SIZE(corners)];

            for (u32 corner = 0; corner < ARRAY_SIZE(corners); ++corner)
            {
                projected[corner] = ProjectOsdPoint(transform.TransformPoint(corners[corner]));
            }

            for (const CubeFace& face : cube_faces)
            {
                // A side against a filled neighbour is hidden. Columns run
                // with x; rows run against y.
                const s32 next_column = static_cast<s32>(column) + static_cast<s32>(face.m_normal.X());
                const s32 next_row = static_cast<s32>(row) - static_cast<s32>(face.m_normal.Y());
                const bool side = face.m_normal.Z() == 0.0f;

                if (side && icon.Filled(next_column, next_row))
                {
                    continue;
                }

                const ScreenVertex& first = projected[face.m_first];
                const ScreenVertex& second = projected[face.m_second];
                const ScreenVertex& third = projected[face.m_third];

                if (ScreenArea(first, second, third) >= 0)
                {
                    continue;
                }

                const Vector3 center = transform.TransformPoint(Vector3
                {
                    x0 + 0.5f + face.m_normal.X() * 0.5f,
                    y0 + 0.5f + face.m_normal.Y() * 0.5f,
                    front + depth * (0.5f + face.m_normal.Z() * 0.5f),
                });

                const Color color = ShadeCubeFace(rotation.TransformPoint(face.m_normal), center,
                                                  intensity, alpha);
                add_triangle(first, second, third, color);
                add_triangle(first, third, projected[face.m_fourth], color);
            }
        }
    }

    if (triangle_count != 0)
    {
        DrawShadedTriangles(display, triangles, triangle_count, false);
    }
}

static void DrawRadialLight(const gs_display_config& display,
                     u16 center_x, u16 center_y,
                     u16 radius_x, u16 radius_y, u8 alpha)
{
    // A unit circle in 30-degree steps, scaled by unit_scale.
    constexpr s32 unit_scale = 1024;
    constexpr s16 unit_x[] =
    {
        1024, 887, 512, 0, -512, -887,
        -1024, -887, -512, 0, 512, 887, 1024,
    };

    constexpr s16 unit_y[] =
    {
        0, 512, 887, 1024, 887, 512,
        0, -512, -887, -1024, -887, -512, 0,
    };

    const ScreenVertex center =
    {
        .m_x = center_x,
        .m_y = center_y,
        .m_depth = 0.0f,
    };

    const Color center_color = OsdAccent(0xa0, alpha);

    const Color edge_color =
    {
        .m_red = 0,
        .m_green = 0,
        .m_blue = 0,
        .m_alpha = 0,
    };

    for (u32 index = 0; index < ARRAY_SIZE(unit_x) - 1; ++index)
    {
        const ScreenVertex first =
        {
            .m_x = static_cast<u16>(center_x
                + GS_FIXED(static_cast<s32>(unit_x[index]) * radius_x) / unit_scale),
            .m_y = static_cast<u16>(center_y
                + GS_FIXED(static_cast<s32>(unit_y[index]) * radius_y) / unit_scale),
            .m_depth = 0.0f,
        };

        const ScreenVertex second =
        {
            .m_x = static_cast<u16>(center_x
                + GS_FIXED(static_cast<s32>(unit_x[index + 1]) * radius_x) / unit_scale),
            .m_y = static_cast<u16>(center_y
                + GS_FIXED(static_cast<s32>(unit_y[index + 1]) * radius_y) / unit_scale),
            .m_depth = 0.0f,
        };

        DrawGradientTriangle(display, center, center_color,
                             first, edge_color, second, edge_color);
    }
}

// Scales a light's alpha, which may pass 0x80 for a light brighter than its source.
static u8 LightAlpha(float alpha)
{
    if (alpha > 255.0f)
    {
        return 255;
    }

    return static_cast<u8>(alpha);
}

static void DrawCubeLight(const gs_display_config& display, float x, float bob, float opacity,
                          float glow)
{
    // Stronger glows also spread, but less than they brighten.
    const float spread = 1.0f + (glow - 1.0f) * 0.35f;
    const ScreenVertex cube_center = ProjectOsdPoint(Vector3{x, bob, osd_object_z});
    const ScreenVertex floor_center = ProjectOsdPoint(Vector3{x, -2.0f, osd_object_z});
    DrawRadialLight(display, floor_center.m_x, floor_center.m_y, static_cast<u16>(120 * spread),
                    static_cast<u16>(48 * spread), LightAlpha(0x30 * opacity * glow));
    DrawRadialLight(display, cube_center.m_x, cube_center.m_y, static_cast<u16>(87 * spread),
                    static_cast<u16>(87 * spread), LightAlpha(0x24 * opacity * glow));
}

float OsdRingVisibility(float distance)
{
    if (distance < 2.0f)
    {
        return 1.0f - distance * 0.45f;
    }

    return 0.1f;
}

float OsdRingCutoff(float distance)
{
    const float fade = 3.0f - distance;

    if (fade < 0.0f)
    {
        return 0.0f;
    }

    return Minimum(fade, 1.0f);
}

// Rows sit on an arc: flat beside the selection, bending away further out,
// then continuing straight once the arc turns vertical.
float OsdRingOffset(float distance)
{
    constexpr float radius = 240.0f;
    constexpr float step = 0.30f;
    constexpr float quarter_turn = 1.57079632679f;
    const float angle = distance * step;

    if (angle < quarter_turn)
    {
        return radius * (1.0f - Cos(angle));
    }

    return radius + (angle - quarter_turn) * radius;
}

float OsdSmoothStep(float value)
{
    return value * value * (3.0f - 2.0f * value);
}

float OsdBobOffset(float phase)
{
    float direction;

    if (phase < 0.5f)
    {
        direction = phase * 2.0f;
    }
    else
    {
        direction = (1.0f - phase) * 2.0f;
    }

    return (OsdSmoothStep(direction) * 2.0f - 1.0f) * 0.22f;
}

void DrawCenteredText(const gs_display_config& display, const Font& font,
                      StringView text, u16 center_x, u16 y, Color color)
{
    const u32 text_width = FontMeasureText(&font, text.Data(),
                                               text.Size());
    u16 text_x;

    if (text_width < center_x * 2)
    {
        text_x = center_x - text_width / 2;
    }
    else
    {
        text_x = 0;
    }

    if (!FontDrawText(&display, &font, text.Data(), text.Size(), text_x, y, color))
    {
        panic("Failed to draw menu text");
    }
}

static void DrawTextGlow(const gs_display_config& display, const Font& font,
                  StringView text, u16 center_x, u16 y, u8 alpha)
{
    const u32 text_width = FontMeasureText(&font, text.Data(),
                                               text.Size());

    const Color neutral =
    {
        .m_red = 0x80,
        .m_green = 0x80,
        .m_blue = 0x80,
        .m_alpha = alpha,
    };

    if (!FontDrawTextGlow(&display, &font, text.Data(), text.Size(), center_x - text_width / 2, y, neutral))
    {
        panic("Failed to draw text glow");
    }
}

void DrawMenuEntry(const gs_display_config& display, const Font& font,
                   StringView text, u16 x, u16 y, bool selected,
                   Color selected_color, Color normal_color, u8 glow_alpha)
{
    if (selected)
    {
        DrawTextGlow(display, font, text, x + 1, y, glow_alpha);
        DrawCenteredText(display, font, text, x + 1, y, selected_color);
    }
    else
    {
        DrawCenteredText(display, font, text, x + 1, y, normal_color);
    }
}

float OsdRingRowHeight(const OsdRingEntry& entry, float row_spacing)
{
    if (entry.m_second.IsEmpty())
    {
        return row_spacing;
    }

    return row_spacing + osd_ring_line_spacing;
}

// Draws one line of a ring row, with the glow first when glow_alpha is set. A
// line too long for the ring fades out at the edge of a clipped area that
// starts where short lines do; nothing scrolls.
static void DrawRingLine(const OsdRing& ring, StringView line, u16 x, u16 y, Color color,
                         u8 glow_alpha)
{
    constexpr u16 fade_width = 32;
    constexpr u16 viewport_width = 280;
    constexpr u16 content_width = viewport_width - fade_width * 2;

    const gs_display_config& display = ring.m_display;
    const Font& font = ring.m_font;
    const Color glow =
    {
        .m_red = 0x80,
        .m_green = 0x80,
        .m_blue = 0x80,
        .m_alpha = glow_alpha,
    };

    if (FontMeasureText(&font, line.Data(), line.Size()) <= content_width)
    {
        if (glow_alpha > 0 && !FontDrawTextGlow(&display, &font, line.Data(), line.Size(), x, y, glow))
        {
            panic("Failed to draw ring glow");
        }

        if (!FontDrawText(&display, &font, line.Data(), line.Size(), x, y, color))
        {
            panic("Failed to draw ring text");
        }

        return;
    }

    const u16 viewport_left = static_cast<u16>(osd_ring_left - fade_width + ring.m_shift);
    const u16 viewport_right = viewport_left + viewport_width;
    const s16 arc_offset = static_cast<s16>(x) - osd_ring_left - ring.m_shift;
    const s16 line_x = static_cast<s16>(viewport_left + fade_width) + arc_offset;
    gs_set_scissor(viewport_left, 0, viewport_right, display.height - 1);

    if (glow_alpha > 0 && !FontDrawTextGlowFaded(&display, &font, line.Data(), line.Size(), line_x, y,
                                                 viewport_left, viewport_right, fade_width, glow))
    {
        panic("Failed to draw ring glow");
    }

    if (!FontDrawTextFaded(&display, &font, line.Data(), line.Size(), line_x, y, viewport_left,
                           viewport_right, fade_width, color))
    {
        panic("Failed to draw ring text");
    }

    gs_set_scissor(0, 0, display.width - 1, display.height - 1);
}

void DrawOsdRingRow(const OsdRing& ring, u32 index, const OsdRingEntry& entry, float offset)
{
    // Fading and the arc follow how far a row is on screen, in one-line rows.
    const float distance = Absolute(offset) / ring.m_row_spacing;
    const float cutoff = OsdRingCutoff(distance);

    if (cutoff <= 0.0f)
    {
        return;
    }

    const float visibility = OsdRingVisibility(distance) * cutoff;
    const float opacity = ring.m_opacity;
    Color color =
    {
        .m_red = 0x78,
        .m_green = 0x78,
        .m_blue = 0x78,
        .m_alpha = static_cast<u8>(0x60 * visibility * opacity),
    };

    u8 glow_alpha = 0;

    if (!entry.m_enabled)
    {
        color =
        {
            .m_red = 0x38,
            .m_green = 0x38,
            .m_blue = 0x38,
            .m_alpha = static_cast<u8>(0x40 * visibility * opacity),
        };
    }

    if (index == ring.m_selection)
    {
        color =
        {
            .m_red = 0xff,
            .m_green = 0xff,
            .m_blue = 0xff,
            .m_alpha = static_cast<u8>(0x80 * opacity),
        };

        glow_alpha = static_cast<u8>(0x80 * opacity);
    }

    // A disabled row can be selected to read why; its highlight stays muted.
    if (index == ring.m_selection && !entry.m_enabled)
    {
        color =
        {
            .m_red = 0x90,
            .m_green = 0x90,
            .m_blue = 0x90,
            .m_alpha = static_cast<u8>(0x70 * opacity),
        };

        glow_alpha = static_cast<u8>(0x30 * opacity);
    }

    const u16 x = static_cast<u16>(osd_ring_left + ring.m_shift + OsdRingOffset(distance));
    const u16 y = static_cast<u16>(osd_ring_y + offset);
    DrawRingLine(ring, entry.m_first, x, y, color, glow_alpha);

    if (!entry.m_second.IsEmpty())
    {
        DrawRingLine(ring, entry.m_second, x, static_cast<u16>(y + osd_ring_line_spacing), color, glow_alpha);
    }
}

void DrawOsdCube(const gs_display_config& display, float yaw, float pitch,
                 float bob, float scale, float opacity, float x, float glow)
{
    if (opacity <= 0.0f)
    {
        return;
    }

    SetAdditiveBlending();
    DrawCubeLight(display, x, bob, opacity, glow);

    if (scale > 1.0f - 0.999f)
    {
        const bool blend = opacity < 1.0f;

        if (blend)
        {
            SetAlphaBlending();
        }

        DrawCubeGeometry(display, x, yaw, pitch, bob, scale, 0xe8,
                         static_cast<u8>(0x80 * opacity), blend);
    }
}

void DrawOsdBackdrop(const gs_display_config& display, float yaw, float pitch,
                     float bob, float icon_transition, float x, float glow)
{
    constexpr Color background =
    {
        .m_red = 0,
        .m_green = 0x01,
        .m_blue = 0x08,
        .m_alpha = 0x80,
    };

    DrawSprite(display, 0, 0, display.width, display.height, background);
    DrawOsdCube(display, yaw, pitch, bob, 1.0f - icon_transition, 1.0f, x, glow);
}

Font UploadOsdFont(float pulse_phase, float glow_opacity)
{
    float pulse_direction = (1.0f - pulse_phase) * 2.0f;

    if (pulse_phase < 0.5f)
    {
        pulse_direction = pulse_phase * 2.0f;
    }

    const u8 glow_intensity = static_cast<u8>(
        (0x30 + OsdSmoothStep(pulse_direction) * 0x50) * glow_opacity);

    const Color glyph = OsdAccent(0xff, 0x80);

    return g_renderer->UploadFont(glyph, glow_intensity);
}

// The corners step in by two pixels, then one.
static void DrawRoundedSquare(const gs_display_config& display, u16 x, u16 y,
                              u16 size, Color color)
{
    DrawSprite(display, x + 2, y, x + size - 2, y + size, color, true);
    DrawSprite(display, x + 1, y + 1, x + 2, y + size - 1, color, true);
    DrawSprite(display, x + size - 2, y + 1, x + size - 1, y + size - 1, color, true);
    DrawSprite(display, x, y + 2, x + 1, y + size - 2, color, true);
    DrawSprite(display, x + size - 1, y + 2, x + size, y + size - 2, color, true);
}

// One sprite per corner row; a pixel is inside when its centre is within the radius.
static void DrawRoundedGlow(const gs_display_config& display, u16 x, u16 y,
                            u16 size, u16 radius, Color color)
{
    for (u16 row = 0; row < radius; row++)
    {
        const s32 dy = 2 * (radius - row) - 1;
        u16 inset = 0;

        while (inset < radius)
        {
            const s32 dx = 2 * (radius - inset) - 1;

            if (dx * dx + dy * dy <= 4 * radius * radius)
            {
                break;
            }

            inset++;
        }

        DrawSprite(display, x + inset, y + row, x + size - inset, y + row + 1, color, true);
        DrawSprite(display, x + inset, y + size - row - 1, x + size - inset, y + size - row, color, true);
    }

    DrawSprite(display, x, y + radius, x + size, y + size - radius, color, true);
}

static void DrawRoundedOutline(const gs_display_config& display, u16 x, u16 y,
                               u16 size, Color color)
{
    DrawSprite(display, x + 2, y, x + size - 2, y + 1, color, true);
    DrawSprite(display, x + 2, y + size - 1, x + size - 2, y + size, color, true);
    DrawSprite(display, x, y + 2, x + 1, y + size - 2, color, true);
    DrawSprite(display, x + size - 1, y + 2, x + size, y + size - 2, color, true);
    DrawSprite(display, x + 1, y + 1, x + 2, y + 2, color, true);
    DrawSprite(display, x + size - 2, y + 1, x + size - 1, y + 2, color, true);
    DrawSprite(display, x + 1, y + size - 2, x + 2, y + size - 1, color, true);
    DrawSprite(display, x + size - 2, y + size - 2, x + size - 1, y + size - 1, color, true);
}

static void DrawPortSquare(const gs_display_config& display, u16 x, u16 y,
                           bool present, float opacity)
{
    constexpr u16 size = 10;

    if (!present)
    {
        Color empty =
        {
            .m_red = 0x78,
            .m_green = 0x96,
            .m_blue = 0xa0,
            .m_alpha = static_cast<u8>(0x3c * opacity),
        };

        if (OsdHighContrast())
        {
            empty =
            {
                .m_red = 0xc0,
                .m_green = 0xd0,
                .m_blue = 0xd8,
                .m_alpha = static_cast<u8>(0x78 * opacity),
            };
        }

        DrawRoundedOutline(display, x, y, size, empty);
        return;
    }

    SetAdditiveBlending();

    for (u16 spread = 4; spread > 0; spread--)
    {
        const Color glow = OsdAccent(0xe8, static_cast<u8>(0x06 * (5 - spread) * opacity));

        DrawRoundedGlow(display, x - spread, y - spread, size + spread * 2, 3 + spread, glow);
    }

    SetAlphaBlending();

    const Color fill = OsdAccent(0xe8, static_cast<u8>(0x7a * opacity));

    DrawRoundedSquare(display, x, y, size, fill);
}

void DrawConnectionIndicator(const gs_display_config& display, const Font& font,
                             const bool pads[2], const bool cards[2], float opacity)
{
    const Color icon =
    {
        .m_red = 0x60,
        .m_green = 0x70,
        .m_blue = 0x70,
        .m_alpha = static_cast<u8>(0x60 * opacity),
    };

    const Color label =
    {
        .m_red = 0x50,
        .m_green = 0x60,
        .m_blue = 0x60,
        .m_alpha = static_cast<u8>(0x50 * opacity),
    };

    // Sprite glyphs sit on line 24 of their font cell.
    const u16 left = display.width - 112;
    const u16 squares = left + 28;
    constexpr u16 spacing = 15;

    FontDrawText(&display, &font, "1", 1, squares + 2, 40, label, 60);
    FontDrawText(&display, &font, "2", 1, squares + spacing + 2, 40, label, 60);
    FontDrawText(&display, &font, "\uF003", 3, left, 44, icon);
    FontDrawText(&display, &font, "\uF004", 3, left + 4, 62, icon);

    for (u32 port = 0; port < 2; port++)
    {
        DrawPortSquare(display, squares + port * spacing, 57, pads[port], opacity);
        DrawPortSquare(display, squares + port * spacing, 74, cards[port], opacity);
    }
}

void DrawScreenTitle(const gs_display_config& display, const Font& font, StringView text,
                     float opacity, u16 shift)
{
    const Color color =
    {
        .m_red = 0xff,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = static_cast<u8>(0x80 * opacity),
    };

    FontDrawText(&display, &font, text.Data(), text.Size(), osd_ring_left + shift, 100, color);
}

static float Saturate(float value)
{
    return Clamp(value, 0.0f, 1.0f);
}

OsdSubmenuFade OsdSubmenuTransition(u32 frame)
{
    constexpr float slide = 32.0f;
    const float progress = static_cast<float>(frame) / osd_submenu_frames;
    const float inner = OsdSmoothStep(Saturate(progress * 2.0f - 1.0f));

    u16 shift = static_cast<u16>(slide * (1.0f - inner));

    if (OsdReducedMotion())
    {
        shift = 0;
    }

    return
    {
        .m_outer = OsdSmoothStep(Saturate(1.0f - progress * 2.0f)),
        .m_inner = inner,
        .m_shift = shift,
    };
}

void DrawHintBar(const gs_display_config& display, const Font& font, StringView hint,
                 float opacity, u16 shift, StringView upper)
{
    const Color color =
    {
        .m_red = 0xa0,
        .m_green = 0xa0,
        .m_blue = 0xa0,
        .m_alpha = static_cast<u8>(0x78 * opacity),
    };

    const u16 x = osd_ring_left + shift;
    FontDrawText(&display, &font, hint.Data(), hint.Size(), x, 420, color);

    if (upper.Size() != 0)
    {
        FontDrawText(&display, &font, upper.Data(), upper.Size(), x, 392, color);
    }
}
