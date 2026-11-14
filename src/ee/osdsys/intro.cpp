// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/intro.hpp>

#include <ee/osdsys/math.hpp>
#include <ee/osdsys/osd_scene.hpp>
#include <ee/osdsys/osd_ui.hpp>
#include <ee/osdsys/renderer.hpp>

struct IntroHeader
{
    u32 m_magic;
    u32 m_version;
    u32 m_size;
    u32 m_vertices;
    u32 m_faces;
    u32 m_columns;
    u32 m_column_count;
    u32 m_shots;
    u32 m_shot_count;
    u16 m_settle_begin;
    u16 m_settle_end;
    float m_settled_height;
};

struct IntroVertex
{
    float m_x;
    float m_y;
    float m_z;
};

struct IntroFace
{
    u8 m_indices[4];
    float m_brightness;
};

struct IntroColumn
{
    float m_x;
    float m_z;
    float m_width;
    float m_base_height;
    float m_phase;
    float m_amplitude;
    float m_speed;
    Color m_color;
};

struct IntroShot
{
    u32 m_frames;
    IntroVertex m_eye[2];
    IntroVertex m_target[2];
    IntroVertex m_up;
};

static_assert(sizeof(IntroHeader) == 44);
static_assert(sizeof(IntroVertex) == 12);
static_assert(sizeof(IntroFace) == 8);
static_assert(sizeof(IntroColumn) == 32);
static_assert(sizeof(IntroShot) == 64);

template<typename T>
static T ReadRecord(const u8* data, u32 offset, u32 index = 0)
{
    T record;
    __builtin_memcpy(&record, data + offset + index * static_cast<u32>(sizeof(T)), sizeof(T));
    return record;
}

static constexpr usize vertex_count = 8;
static constexpr usize face_count = 6;

static bool IsSectionValid(u32 offset, u32 count, u32 stride, u32 size)
{
    return offset >= sizeof(IntroHeader) && (offset & 15) == 0
        && offset <= size && count <= (size - offset) / stride;
}

static bool InRange(float value, float minimum, float maximum)
{
    return value >= minimum && value <= maximum;
}

static bool IsPositionValid(const IntroVertex& vertex)
{
    return InRange(vertex.m_x, -128.0f, 128.0f)
        && InRange(vertex.m_y, -128.0f, 128.0f)
        && InRange(vertex.m_z, -128.0f, 128.0f);
}

// Limits on a baked scene, well above what the intro uses.
constexpr u32 intro_column_limit = 256;
constexpr u32 intro_shot_limit = 16;
constexpr u32 intro_shot_frame_limit = 600;

static bool ValidateScene(const u8* data, u32 size, const IntroHeader& header)
{
    // Written by tools/bake_intro.py.
    constexpr u32 magic = 0x4944534f; // OSDI
    constexpr u32 version = 3;
    const bool identity_valid = header.m_magic == magic && header.m_version == version && header.m_size == size;
    const bool settle_valid = header.m_settle_begin < header.m_settle_end
                           && InRange(header.m_settled_height, 0.05f, 16.0f);
    const bool columns_valid = header.m_column_count != 0 && header.m_column_count <= intro_column_limit;
    const bool shots_valid = header.m_shot_count != 0 && header.m_shot_count <= intro_shot_limit;
    const bool sections_valid =
        IsSectionValid(header.m_vertices, vertex_count, sizeof(IntroVertex), size)
        && IsSectionValid(header.m_faces, face_count, sizeof(IntroFace), size)
        && IsSectionValid(header.m_columns, header.m_column_count, sizeof(IntroColumn), size)
        && IsSectionValid(header.m_shots, header.m_shot_count, sizeof(IntroShot), size);
    const bool sections_ordered =
        header.m_faces >= header.m_vertices + vertex_count * sizeof(IntroVertex)
        && header.m_columns >= header.m_faces + face_count * sizeof(IntroFace)
        && header.m_shots >= header.m_columns + header.m_column_count * sizeof(IntroColumn);
    const bool header_valid = identity_valid && settle_valid && columns_valid && shots_valid
                           && sections_valid && sections_ordered;

    if (!header_valid)
    {
        return false;
    }

    for (u32 index = 0; index < vertex_count; ++index)
    {
        const auto vertex = ReadRecord<IntroVertex>(data, header.m_vertices, index);
        const bool vertex_valid = InRange(vertex.m_x, -0.5f, 0.5f)
                               && InRange(vertex.m_y, 0.0f, 1.0f)
                               && InRange(vertex.m_z, -0.5f, 0.5f);

        if (!vertex_valid)
        {
            return false;
        }
    }

    for (u32 index = 0; index < face_count; ++index)
    {
        const auto face = ReadRecord<IntroFace>(data, header.m_faces, index);

        if (!InRange(face.m_brightness, 0.0f, 1.0f))
        {
            return false;
        }

        for (u8 vertex : face.m_indices)
        {
            if (vertex >= vertex_count)
            {
                return false;
            }
        }
    }

    for (u32 index = 0; index < header.m_column_count; ++index)
    {
        const auto column = ReadRecord<IntroColumn>(data, header.m_columns, index);
        const bool position_valid = InRange(column.m_x, -64.0f, 64.0f) && InRange(column.m_z, -64.0f, 64.0f);
        const bool size_valid = InRange(column.m_width, 0.01f, 8.0f)
                             && InRange(column.m_base_height, 0.01f, 16.0f);
        const bool motion_valid = InRange(column.m_phase, 0.0f, 6.284f)
                               && InRange(column.m_amplitude, 0.0f, column.m_base_height - 0.05f)
                               && InRange(column.m_speed, 0.0f, 0.10f);
        const bool column_valid = position_valid && size_valid && motion_valid;

        if (!column_valid)
        {
            return false;
        }
    }

    u32 total_frames = 0;

    for (u32 index = 0; index < header.m_shot_count; ++index)
    {
        const auto shot = ReadRecord<IntroShot>(data, header.m_shots, index);
        const bool world_up = shot.m_up.m_y == 1.0f && shot.m_up.m_z == 0.0f;
        const bool overhead_up = shot.m_up.m_y == 0.0f && shot.m_up.m_z == -1.0f;
        const bool frames_valid = shot.m_frames >= 2 && shot.m_frames <= intro_shot_frame_limit;
        const bool up_valid = shot.m_up.m_x == 0.0f && (world_up || overhead_up);

        if (!frames_valid || !up_valid)
        {
            return false;
        }

        total_frames += shot.m_frames;

        for (u32 endpoint = 0; endpoint < ARRAY_SIZE(shot.m_eye); ++endpoint)
        {
            const IntroVertex& eye = shot.m_eye[endpoint];
            const IntroVertex& target = shot.m_target[endpoint];
            const bool positions_valid = IsPositionValid(eye) && IsPositionValid(target);
            const bool above_target = eye.m_y - target.m_y >= 0.1f;
            const bool behind_target = !world_up || eye.m_z - target.m_z >= 0.1f;

            if (!positions_valid || !above_target || !behind_target)
            {
                return false;
            }
        }
    }

    return header.m_settle_end <= total_frames;
}

static IntroVertex Interpolate(const IntroVertex (&endpoints)[2], float time)
{
    const auto& first = endpoints[0];
    const auto& second = endpoints[1];

    return IntroVertex
    {
        .m_x = first.m_x + (second.m_x - first.m_x) * time,
        .m_y = first.m_y + (second.m_y - first.m_y) * time,
        .m_z = first.m_z + (second.m_z - first.m_z) * time,
    };
}

static float Dot(IntroVertex first, IntroVertex second)
{
    return first.m_x * second.m_x + first.m_y * second.m_y + first.m_z * second.m_z;
}

static IntroVertex Cross(IntroVertex first, IntroVertex second)
{
    return IntroVertex
    {
        .m_x = first.m_y * second.m_z - first.m_z * second.m_y,
        .m_y = first.m_z * second.m_x - first.m_x * second.m_z,
        .m_z = first.m_x * second.m_y - first.m_y * second.m_x,
    };
}

static IntroVertex Normalize(IntroVertex vector)
{
    const float inverse = 1.0f / SquareRoot(Dot(vector, vector));

    return IntroVertex
    {
        .m_x = vector.m_x * inverse,
        .m_y = vector.m_y * inverse,
        .m_z = vector.m_z * inverse,
    };
}

struct IntroCamera
{
    IntroVertex m_eye;
    IntroVertex m_right;
    IntroVertex m_up;
    IntroVertex m_forward;
};

static IntroCamera EvaluateCamera(const IntroShot& shot, u32 frame)
{
    const float time = OsdSmoothStep(static_cast<float>(frame) / (shot.m_frames - 1));
    const IntroVertex eye = Interpolate(shot.m_eye, time);
    const IntroVertex target = Interpolate(shot.m_target, time);

    const IntroVertex direction =
    {
        .m_x = target.m_x - eye.m_x,
        .m_y = target.m_y - eye.m_y,
        .m_z = target.m_z - eye.m_z,
    };

    const IntroVertex forward = Normalize(direction);
    const IntroVertex right = Normalize(Cross(forward, shot.m_up));

    return IntroCamera
    {
        .m_eye = eye,
        .m_right = right,
        .m_up = Cross(right, forward),
        .m_forward = forward,
    };
}

static bool ProjectIntroVertex(const IntroCamera& camera, IntroVertex point,
                               SolidVertex& output)
{
    const IntroVertex relative =
    {
        .m_x = point.m_x - camera.m_eye.m_x,
        .m_y = point.m_y - camera.m_eye.m_y,
        .m_z = point.m_z - camera.m_eye.m_z,
    };

    const float depth = Dot(camera.m_forward, relative);

    if (depth < 0.5f)
    {
        return false;
    }

    const float inverse_depth = 1.0f / depth;
    const float x = 320.0f + Dot(camera.m_right, relative) * 430.0f * inverse_depth;
    // The scene uses the same GS field coordinates as the menu's 3D geometry.
    const float y = 112.0f - Dot(camera.m_up, relative) * 201.0f * inverse_depth;

    if (!InRange(x, -1024.0f, 1024.0f) || !InRange(y, -1024.0f, 1024.0f))
    {
        return false;
    }

    output = SolidVertex
    {
        .m_x = static_cast<s32>(x * 16.0f),
        .m_y = static_cast<s32>(y * 16.0f),
        .m_z = static_cast<u32>(268435456.0f * inverse_depth),
    };

    return true;
}

class IntroLighting
{
public:
    IntroLighting();
    void Draw(const IntroCamera& camera, const IntroColumn* columns, const float* heights,
              u32 column_count, float motion, float opacity) const;

private:
    static constexpr u16 width = 64;
    static constexpr u16 height = 32;

    void DrawLight(u32 texture, const IntroCamera& camera, IntroVertex point,
                   float radius_x, float radius_y, Color color) const;

    alignas(16) u32 m_pixels[width * height];
};

IntroLighting::IntroLighting()
{
    for (u32 y = 0; y < height; ++y)
    {
        const float dy = (static_cast<float>(y) * 2.0f + 1.0f) / height - 1.0f;

        for (u32 x = 0; x < width; ++x)
        {
            const float dx = (static_cast<float>(x) * 2.0f + 1.0f) / width - 1.0f;
            const float radius_squared = dx * dx + dy * dy;
            float falloff = 0.0f;

            if (radius_squared < 1.0f)
            {
                falloff = 1.0f - radius_squared;
            }

            const u32 alpha = static_cast<u32>(falloff * falloff * 128.0f);
            m_pixels[y * width + x] = 0x00808080 | (alpha << 24);
        }
    }
}

void IntroLighting::DrawLight(u32 texture, const IntroCamera& camera, IntroVertex point,
                              float radius_x, float radius_y, Color color) const
{
    SolidVertex center;

    if (!ProjectIntroVertex(camera, point, center))
    {
        return;
    }

    const float inverse_depth = static_cast<float>(center.m_z) / 268435456.0f;
    const s32 half_width = static_cast<s32>(radius_x * 430.0f * inverse_depth);
    const s32 half_height = static_cast<s32>(radius_y * 201.0f * inverse_depth);
    const s32 x = center.m_x / GS_FIXED_ONE - half_width;
    const s32 y = center.m_y / GS_FIXED_ONE - half_height;
    const auto& display = g_renderer->Display();
    const s32 right = x + 2 * half_width;
    const s32 bottom = y + 2 * half_height;
    const bool has_size = half_width > 0 && half_height > 0;
    const bool on_screen = x < display.width && y < OsdTop(display) + OsdHeight(display) && right > 0 && bottom > 0;
    const bool in_gs_range = x >= -1024 && y >= -1024 && right <= 1024 && bottom <= 1024;

    if (!has_size || !on_screen || !in_gs_range)
    {
        return;
    }

    BlitTexture(&display, texture, width, height, 0, 0,
                static_cast<u16>(2 * half_width), static_cast<u16>(2 * half_height),
                color, true, true, true, static_cast<s16>(GS_FIXED(x)), static_cast<s16>(GS_FIXED(y)));
}

void IntroLighting::Draw(const IntroCamera& camera, const IntroColumn* columns, const float* heights,
                         u32 column_count, float motion, float opacity) const
{
    const u32 texture = g_renderer->UploadTexture(width, height, GS_PSMCT32, m_pixels);
    SetAdditiveBlending();
    const float floor_tilt = -camera.m_forward.m_y;

    for (u32 index = 0; index < column_count; ++index)
    {
        const auto& column = columns[index];
        const float column_height = heights[index];
        const float radius = 1.40f + column_height * 0.24f;
        const u8 spill_alpha = static_cast<u8>((19.0f + 22.0f * motion) * opacity / (1.0f + column_height * 0.15f));

        const IntroVertex floor =
        {
            .m_x = column.m_x,
            .m_y = 0.0f,
            .m_z = column.m_z,
        };

        const Color spill =
        {
            .m_red = 0,
            .m_green = 103,
            .m_blue = 118,
            .m_alpha = spill_alpha,
        };

        DrawLight(texture, camera, floor, radius, radius * floor_tilt, spill);

        const u8 halo_alpha = static_cast<u8>((9.0f + 23.0f * motion) * opacity);
        const float halo_radius = motion * 0.47f + 0.61f;

        const IntroVertex top =
        {
            .m_x = column.m_x,
            .m_y = column_height - 0.12f,
            .m_z = column.m_z,
        };

        const Color halo =
        {
            .m_red = 0,
            .m_green = 112,
            .m_blue = 120,
            .m_alpha = halo_alpha,
        };

        DrawLight(texture, camera, top, halo_radius, halo_radius, halo);
    }

    if (motion > 0.0f)
    {
        const u8 haze_alpha = static_cast<u8>(motion * 15.0f * opacity);

        for (u32 index = 0; index < column_count; index += 5)
        {
            const auto& column = columns[index];

            const IntroVertex middle =
            {
                .m_x = column.m_x,
                .m_y = heights[index] * 0.65f,
                .m_z = column.m_z,
            };

            const Color haze =
            {
                .m_red = 1,
                .m_green = 63,
                .m_blue = 78,
                .m_alpha = haze_alpha,
            };

            DrawLight(texture, camera, middle, 2.9f, 2.3f, haze);
        }
    }
}

class IntroBatch
{
public:
    void DrawBox(const IntroCamera& camera, const IntroVertex* vertices, const IntroFace* faces,
                 float x, float z, float width, float height, float depth, Color color);
    void Flush();

private:
    SolidTriangle m_triangles[64];
    usize m_count{};
};

void IntroBatch::DrawBox(const IntroCamera& camera, const IntroVertex* vertices, const IntroFace* faces,
                        float x, float z, float width, float height, float depth, Color color)
{
    SolidVertex projected[vertex_count];

    for (usize index = 0; index < vertex_count; ++index)
    {
        const auto& vertex = vertices[index];

        const IntroVertex point =
        {
            .m_x = x + vertex.m_x * width,
            .m_y = vertex.m_y * height,
            .m_z = z + vertex.m_z * depth,
        };

        if (!ProjectIntroVertex(camera, point, projected[index]))
        {
            return;
        }
    }

    for (usize index = 0; index < face_count; ++index)
    {
        const auto& face = faces[index];
        const auto& a = projected[face.m_indices[0]];
        const auto& b = projected[face.m_indices[1]];
        const auto& c = projected[face.m_indices[2]];
        const auto& d = projected[face.m_indices[3]];

        if ((b.m_x - a.m_x) * (c.m_y - a.m_y) - (b.m_y - a.m_y) * (c.m_x - a.m_x) >= 0)
        {
            continue;
        }

        const Color face_color =
        {
            .m_red = static_cast<u8>(color.m_red * face.m_brightness),
            .m_green = static_cast<u8>(color.m_green * face.m_brightness),
            .m_blue = static_cast<u8>(color.m_blue * face.m_brightness),
            .m_alpha = color.m_alpha,
        };

        m_triangles[m_count++] = SolidTriangle
        {
            .m_vertices = {a, b, c},
            .m_color = face_color,
        };

        m_triangles[m_count++] = SolidTriangle
        {
            .m_vertices = {a, c, d},
            .m_color = face_color,
        };

        if (m_count == ARRAY_SIZE(m_triangles))
        {
            Flush();
        }
    }
}

void IntroBatch::Flush()
{
    if (m_count != 0)
    {
        DrawSolidTriangles(g_renderer->Display(), m_triangles, m_count,
                           m_triangles[0].m_color.m_alpha < 0x80);
    }

    m_count = 0;
}

static float FadeIn(u32 frame, u32 start, u32 end)
{
    if (frame <= start)
    {
        return 0.0f;
    }

    if (frame >= end)
    {
        return 1.0f;
    }

    return OsdSmoothStep(static_cast<float>(frame - start) / (end - start));
}

bool PlayIntro(const u8* data, usize size, OsdUi& ui)
{
    if (size < sizeof(IntroHeader) || size > intro_capacity)
    {
        return false;
    }

    const auto header = ReadRecord<IntroHeader>(data, 0);

    if (!ValidateScene(data, static_cast<u32>(size), header))
    {
        return false;
    }

    IntroVertex vertices[vertex_count];
    IntroFace faces[face_count];
    IntroColumn columns[256];

    for (u32 index = 0; index < vertex_count; ++index)
    {
        vertices[index] = ReadRecord<IntroVertex>(data, header.m_vertices, index);
    }

    for (u32 index = 0; index < face_count; ++index)
    {
        faces[index] = ReadRecord<IntroFace>(data, header.m_faces, index);
    }

    for (u32 index = 0; index < header.m_column_count; ++index)
    {
        columns[index] = ReadRecord<IntroColumn>(data, header.m_columns, index);
    }

    const auto& display = g_renderer->Display();
    const IntroLighting lighting;
    float heights[256];
    u32 elapsed_frames = 0;

    for (u32 index = 0; index < header.m_shot_count; ++index)
    {
        const auto shot = ReadRecord<IntroShot>(data, header.m_shots, index);
        constexpr u32 transition_frames = 60;
        const bool final_shot = index + 1 == header.m_shot_count;
        u32 audio_lead = 60;

        if (shot.m_frames < 60)
        {
            audio_lead = shot.m_frames;
        }

        u32 end = shot.m_frames;

        if (final_shot)
        {
            end += transition_frames;
        }

        for (u32 frame = 0; frame < end; ++frame, ++elapsed_frames)
        {
            const bool transitioning = frame >= shot.m_frames;
            u32 transition = 0;
            u32 camera_frame = frame;

            if (transitioning)
            {
                transition = frame - shot.m_frames + 1;
                camera_frame = shot.m_frames - 1;
            }

            const IntroCamera camera = EvaluateCamera(shot, camera_frame);
            const float glow = 1.0f - FadeIn(transition, 10, 50);
            const u8 column_alpha = static_cast<u8>(0x80 * (1.0f - FadeIn(transition, 0, 30)));
            const float cube = FadeIn(transition, 20, 53);
            const float text = FadeIn(transition, 37, transition_frames);
            const float settle = static_cast<float>(static_cast<s32>(elapsed_frames) - header.m_settle_begin)
                               / (header.m_settle_end - header.m_settle_begin);
            float settle_progress = settle;

            if (settle_progress < 0.0f)
            {
                settle_progress = 0.0f;
            }
            else if (settle_progress > 1.0f)
            {
                settle_progress = 1.0f;
            }

            const float motion = 1.0f - OsdSmoothStep(settle_progress);

            for (u32 column_index = 0; column_index < header.m_column_count; ++column_index)
            {
                const auto& column = columns[column_index];
                float height = header.m_settled_height;

                if (motion > 0.0f)
                {
                    const float unsettled_height = column.m_base_height + column.m_amplitude
                                                 * Sin(column.m_phase + elapsed_frames * column.m_speed);
                    height += motion * (unsettled_height - height);
                }

                heights[column_index] = height;
            }

            constexpr u32 audio_fade_end = 50;
            u32 audio_fade = 0;

            if (final_shot && frame == shot.m_frames - audio_lead)
            {
                audio_fade = audio_lead + audio_fade_end;
            }

            ui.AdvanceIntroAudio(audio_fade);
            g_renderer->BeginFrame();
            const u8 background_blue = static_cast<u8>(5.0f + 3.0f * cube);

            const Color background =
            {
                .m_red = 0,
                .m_green = 1,
                .m_blue = background_blue,
                .m_alpha = 0x80,
            };

            DrawSprite(display, 0, OsdTop(display), display.width, OsdTop(display) + OsdHeight(display), background);

            if (glow > 0.0f)
            {
                lighting.Draw(camera, columns, heights, header.m_column_count, motion, glow);
            }

            if (column_alpha != 0)
            {
                if (column_alpha < 0x80)
                {
                    SetAlphaBlending();
                }

                g_renderer->BeginDepthPass();
                IntroBatch batch;

                for (u32 column_index = 0; column_index < header.m_column_count; ++column_index)
                {
                    const auto& column = columns[column_index];
                    Color color = column.m_color;
                    color.m_alpha = column_alpha;
                    batch.DrawBox(camera, vertices, faces, column.m_x, column.m_z,
                                  column.m_width, heights[column_index], column.m_width, color);
                }

                batch.Flush();
                g_renderer->EndDepthPass();
            }

            if (transitioning)
            {
                ui.DrawEntrance(cube, text);
            }

            g_renderer->Present();

            if (transitioning)
            {
                ui.AfterPresent(false);
            }
        }
    }

    return true;
}
