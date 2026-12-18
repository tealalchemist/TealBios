// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/osd_scene.hpp>

#include <ee/osdsys/renderer.hpp>

struct CubeFace
{
    u8 m_first;
    u8 m_second;
    u8 m_third;
    u8 m_fourth;
    Color m_color;
    bool m_visible;
    u8 padding[3];
};

ScreenVertex ProjectOsdPoint(const Vector3& point)
{
    // A long lens keeps the cube from skewing as it turns. Logical rows are
    // osd_vertical_scale display lines tall, so rows use a shorter focal length.
    constexpr float focal_length = 400.0f;
    constexpr float vertical_focal_length = focal_length / osd_vertical_scale;
    const float inverse_depth = 1.0f / point.Z();

    return
    {
        .m_x = static_cast<u16>((320.0f
                              + point.X() * focal_length * inverse_depth)
                              * 16.0f),
        .m_y = static_cast<u16>((112.0f
                              - point.Y() * vertical_focal_length * inverse_depth)
                              * 16.0f),
        .m_depth = point.Z(),
    };
}

static u8 Shade(u8 intensity, u8 numerator)
{
    return static_cast<u8>(static_cast<u32>(intensity) * numerator / 8);
}

static void DrawCubeGeometry(const gs_display_config& display,
                      float yaw, float pitch,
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

    const Matrix4 transform = Matrix4::Translation(osd_object_x, bob, osd_object_z)
                            * Matrix4::RotationY(yaw)
                            * Matrix4::RotationX(pitch)
                            * Matrix4::Scaling(scale);
    ScreenVertex projected[8];

    for (u32 index = 0; index < ARRAY_SIZE(projected); ++index)
    {
        projected[index] = ProjectOsdPoint(transform.TransformPoint(vertices[index]));
    }

    CubeFace faces[] =
    {
        {
            .m_first = 0,
            .m_second = 1,
            .m_third = 2,
            .m_fourth = 3,
            .m_color =
            {
                .m_red = 0x00,
                .m_green = Shade(intensity, 6),
                .m_blue = Shade(intensity, 6),
                .m_alpha = alpha,
            },
            .m_visible = false,
            .padding = {},
        },
        {
            .m_first = 5,
            .m_second = 4,
            .m_third = 7,
            .m_fourth = 6,
            .m_color =
            {
                .m_red = 0x00,
                .m_green = intensity,
                .m_blue = intensity,
                .m_alpha = alpha,
            },
            .m_visible = false,
            .padding = {},
        },
        {
            .m_first = 4,
            .m_second = 0,
            .m_third = 3,
            .m_fourth = 7,
            .m_color =
            {
                .m_red = 0x00,
                .m_green = Shade(intensity, 7),
                .m_blue = Shade(intensity, 7),
                .m_alpha = alpha,
            },
            .m_visible = false,
            .padding = {},
        },
        {
            .m_first = 1,
            .m_second = 5,
            .m_third = 6,
            .m_fourth = 2,
            .m_color =
            {
                .m_red = 0x00,
                .m_green = intensity,
                .m_blue = intensity,
                .m_alpha = alpha,
            },
            .m_visible = false,
            .padding = {},
        },
        {
            .m_first = 3,
            .m_second = 2,
            .m_third = 6,
            .m_fourth = 7,
            .m_color =
            {
                .m_red = Shade(intensity, 1),
                .m_green = intensity,
                .m_blue = intensity,
                .m_alpha = alpha,
            },
            .m_visible = false,
            .padding = {},
        },
        {
            .m_first = 4,
            .m_second = 5,
            .m_third = 1,
            .m_fourth = 0,
            .m_color =
            {
                .m_red = 0x00,
                .m_green = Shade(intensity, 6),
                .m_blue = Shade(intensity, 6),
                .m_alpha = alpha,
            },
            .m_visible = false,
            .padding = {},
        },
    };

    for (u32 index = 0; index < ARRAY_SIZE(faces); ++index)
    {
        CubeFace& face = faces[index];
        const ScreenVertex& first = projected[face.m_first];
        const ScreenVertex& second = projected[face.m_second];
        const ScreenVertex& third = projected[face.m_third];
        const s32 area = (static_cast<s32>(second.m_x) - first.m_x)
                       * (static_cast<s32>(third.m_y) - first.m_y)
                       - (static_cast<s32>(second.m_y) - first.m_y)
                       * (static_cast<s32>(third.m_x) - first.m_x);
        face.m_visible = area < 0;
    }

    for (const CubeFace& face : faces)
    {
        if (!face.m_visible)
        {
            continue;
        }

        DrawTriangle(display, projected[face.m_first], projected[face.m_second],
                     projected[face.m_third], face.m_color, alpha_blend);
        DrawTriangle(display, projected[face.m_first], projected[face.m_third],
                     projected[face.m_fourth], face.m_color, alpha_blend);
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

    const Color center_color =
    {
        .m_red = 0x00,
        .m_green = 0xa0,
        .m_blue = 0xa0,
        .m_alpha = alpha,
    };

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

static void DrawCubeLight(const gs_display_config& display, float bob, float opacity)
{
    const ScreenVertex cube_center = ProjectOsdPoint(Vector3{osd_object_x, bob, osd_object_z});
    const ScreenVertex floor_center = ProjectOsdPoint(Vector3{osd_object_x, -2.0f, osd_object_z});
    DrawRadialLight(display, floor_center.m_x, floor_center.m_y, 120, 24, static_cast<u8>(0x30 * opacity));
    DrawRadialLight(display, cube_center.m_x, cube_center.m_y,
                    87, 87 / osd_vertical_scale, static_cast<u8>(0x24 * opacity));
}

float OsdRingVisibility(float distance)
{
    if (distance < 2.0f)
    {
        return 1.0f - distance * 0.45f;
    }

    return 0.1f;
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

void DrawOsdCube(const gs_display_config& display, float yaw, float pitch,
                 float bob, float scale, float opacity)
{
    if (opacity <= 0.0f)
    {
        return;
    }

    SetAdditiveBlending();
    DrawCubeLight(display, bob, opacity);

    if (scale > 1.0f - 0.999f)
    {
        const bool blend = opacity < 1.0f;

        if (blend)
        {
            SetAlphaBlending();
        }

        DrawCubeGeometry(display, yaw, pitch, bob, scale, 0xe8,
                         static_cast<u8>(0x80 * opacity), blend);
    }
}

void DrawOsdBackdrop(const gs_display_config& display, float yaw, float pitch,
                     float bob, float icon_transition)
{
    constexpr Color background =
    {
        .m_red = 0,
        .m_green = 0x01,
        .m_blue = 0x08,
        .m_alpha = 0x80,
    };

    DrawSprite(display, 0, OsdTop(display), display.width, OsdTop(display) + OsdHeight(display), background);
    DrawOsdCube(display, yaw, pitch, bob, 1.0f - icon_transition, 1.0f);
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

    constexpr Color glyph =
    {
        .m_red = 0,
        .m_green = 0xff,
        .m_blue = 0xff,
        .m_alpha = 0x80,
    };

    return g_renderer->UploadFont(glyph, glow_intensity);
}
