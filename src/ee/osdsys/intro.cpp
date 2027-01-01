// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/accent.hpp>
#include <ee/osdsys/gamepad.hpp>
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

// Which ends of a shot's camera move ease. Moves between cuts stay at speed.
constexpr u16 intro_ease_none = 0;
constexpr u16 intro_ease_in = 1;
constexpr u16 intro_ease_out = 2;
constexpr u16 intro_ease_both = 3;

struct IntroShot
{
    u16 m_frames;
    u16 m_easing;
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
    constexpr u32 version = 4;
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
        const bool easing_valid = shot.m_easing <= intro_ease_both;

        if (!frames_valid || !up_valid || !easing_valid)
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

static IntroVertex Interpolate(IntroVertex first, IntroVertex second, float time)
{
    return IntroVertex
    {
        .m_x = first.m_x + (second.m_x - first.m_x) * time,
        .m_y = first.m_y + (second.m_y - first.m_y) * time,
        .m_z = first.m_z + (second.m_z - first.m_z) * time,
    };
}

static IntroVertex Interpolate(const IntroVertex (&endpoints)[2], float time)
{
    return Interpolate(endpoints[0], endpoints[1], time);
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
    // Distance from the eye to the point the camera looks at.
    float m_focus;
};

// Progress along a shot's camera move. An eased end uses half of a smooth
// step, so the camera leaves the other end at speed instead of stopping.
static float ShotProgress(const IntroShot& shot, u32 frame)
{
    const float progress = static_cast<float>(frame) / (shot.m_frames - 1);

    switch (shot.m_easing)
    {
    case intro_ease_in:
        return 2.0f * OsdSmoothStep(progress * 0.5f);
    case intro_ease_out:
        return 2.0f * OsdSmoothStep(0.5f + progress * 0.5f) - 1.0f;
    case intro_ease_both:
        return OsdSmoothStep(progress);
    case intro_ease_none:
    default:
        return progress;
    }
}

static IntroCamera EvaluateCamera(const IntroShot& shot, u32 frame)
{
    const float time = ShotProgress(shot, frame);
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
        .m_focus = SquareRoot(Dot(direction, direction)),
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
    const float y = 240.0f - Dot(camera.m_up, relative) * 402.0f * inverse_depth;

    if (!InRange(x, -1024.0f, 1024.0f) || !InRange(y, -2048.0f, 2048.0f))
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

static float Saturate(float value)
{
    if (value < 0.0f)
    {
        return 0.0f;
    }

    if (value > 1.0f)
    {
        return 1.0f;
    }

    return value;
}

static u8 AddChannel(u8 base, u8 light, float amount)
{
    const float sum = base + light * amount;
    u8 result = 255;

    if (sum < 255.0f)
    {
        result = static_cast<u8>(sum);
    }

    return result;
}

// A band of light passing diagonally across the formation once it settles.
struct IntroSweep
{
    // Where the band's centre lies along the sweep's slanted axis.
    float m_position;
    // 0 while no sweep is passing.
    float m_strength;
};

// Fake light scattering. Whatever lies beyond the camera's focus fades into
// the background through the GS's vertex fog, a lit mist on the floor
// brightens the column bases, and the sweep whitens what it passes over.
class IntroAtmosphere
{
public:
    static constexpr float mist_height = 1.6f;
    // How far the sweep's axis leans into depth, for a diagonal band.
    static constexpr float sweep_slant = 0.8f;
    static constexpr float sweep_half_width = 3.0f;

    IntroAtmosphere(const IntroCamera& camera, Color mist, IntroSweep sweep)
      : m_camera{camera}
      , m_mist{mist}
      , m_sweep{sweep}
    {
    }

    // How much of a point the haze hides, from 0 to 1.
    float Fog(IntroVertex point) const;
    // The GS fog coefficient: 255 is clear, 0 is all fog colour.
    u8 FogCoefficient(IntroVertex point) const;
    // Adds the mist and the sweep to a column's colour at point.
    Color Light(IntroVertex point, Color color) const;
    // How strongly the sweep lights point, from 0 to its strength.
    float Sweep(IntroVertex point) const;

private:
    static constexpr float fog_range = 4.0f;
    static constexpr float fog_limit = 0.95f;
    static constexpr float mist_strength = 0.7f;

    const IntroCamera& m_camera;
    Color m_mist;
    IntroSweep m_sweep;
};

float IntroAtmosphere::Fog(IntroVertex point) const
{
    const IntroVertex relative =
    {
        .m_x = point.m_x - m_camera.m_eye.m_x,
        .m_y = point.m_y - m_camera.m_eye.m_y,
        .m_z = point.m_z - m_camera.m_eye.m_z,
    };

    const float beyond = Dot(m_camera.m_forward, relative) - m_camera.m_focus;
    return OsdSmoothStep(Saturate(beyond / fog_range)) * fog_limit;
}

u8 IntroAtmosphere::FogCoefficient(IntroVertex point) const
{
    return static_cast<u8>(255.0f * (1.0f - Fog(point)));
}

float IntroAtmosphere::Sweep(IntroVertex point) const
{
    const float offset = (point.m_x + point.m_z * sweep_slant - m_sweep.m_position) / sweep_half_width;
    const float inside = Saturate(1.0f - offset * offset);
    return inside * inside * m_sweep.m_strength;
}

static u8 Whiten(u8 channel, float amount)
{
    return static_cast<u8>(channel + (255.0f - channel) * amount);
}

Color IntroAtmosphere::Light(IntroVertex point, Color color) const
{
    const float low = Saturate(1.0f - point.m_y / mist_height);
    const float mist = low * low * mist_strength;
    const float sweep = Sweep(point);

    return Color
    {
        .m_red = Whiten(AddChannel(color.m_red, m_mist.m_red, mist), sweep),
        .m_green = Whiten(AddChannel(color.m_green, m_mist.m_green, mist), sweep),
        .m_blue = Whiten(AddChannel(color.m_blue, m_mist.m_blue, mist), sweep),
        .m_alpha = color.m_alpha,
    };
}

static Color ScaleAlpha(Color color, float scale)
{
    color.m_alpha = static_cast<u8>(color.m_alpha * scale);
    return color;
}

// Spreads value's bits so nearby inputs give unrelated outputs.
static u32 Hash(u32 value)
{
    value ^= value >> 16;
    value *= 0x7feb352d;
    value ^= value >> 15;
    value *= 0x846ca68b;
    value ^= value >> 16;
    return value;
}

// A number in [0, 1) fixed by its inputs, so every playback looks the same.
static float Random(u32 mote, u32 cycle, u32 salt)
{
    const u32 bits = Hash(Hash(Hash(mote) + cycle) + salt);
    return static_cast<float>(bits >> 8) / 16777216.0f;
}

// Small lights drifting up through the columns. Their parallax shows depth
// while the camera pans.
class IntroMotes
{
public:
    static constexpr u32 count = 40;

    IntroMotes(const IntroColumn* columns, u32 column_count);
    // Where a mote is at frame, and its brightness from 0 to 1.
    float Evaluate(u32 index, u32 frame, IntroVertex& position);

private:
    // 16 bytes, so indexing needs no 64-bit multiply, which OSDSYS lacks.
    struct Mote
    {
        IntroVertex m_origin;
        float m_brightness;
    };

    static_assert(sizeof(Mote) == 16);

    void Spawn(u32 index, u32 cycle);

    static constexpr u32 unspawned = 0xffffffff;

    const IntroColumn* m_columns;
    u32 m_column_count;
    float m_minimum_x;
    float m_maximum_x;
    float m_minimum_z;
    float m_maximum_z;
    Mote m_motes[count];
    // The life each mote was last placed for.
    u32 m_cycles[count];
};

IntroMotes::IntroMotes(const IntroColumn* columns, u32 column_count)
  : m_columns{columns}
  , m_column_count{column_count}
  , m_minimum_x{columns[0].m_x}
  , m_maximum_x{columns[0].m_x}
  , m_minimum_z{columns[0].m_z}
  , m_maximum_z{columns[0].m_z}
{
    for (u32 index = 1; index < column_count; ++index)
    {
        const auto& column = columns[index];

        if (column.m_x < m_minimum_x)
        {
            m_minimum_x = column.m_x;
        }

        if (column.m_x > m_maximum_x)
        {
            m_maximum_x = column.m_x;
        }

        if (column.m_z < m_minimum_z)
        {
            m_minimum_z = column.m_z;
        }

        if (column.m_z > m_maximum_z)
        {
            m_maximum_z = column.m_z;
        }
    }

    for (auto& cycle : m_cycles)
    {
        cycle = unspawned;
    }
}

// Places a mote for one life, brighter the closer it starts to a column.
void IntroMotes::Spawn(u32 index, u32 cycle)
{
    constexpr float margin = 0.6f;
    auto& mote = m_motes[index];
    const float x_span = m_maximum_x - m_minimum_x + 2.0f * margin;
    const float z_span = m_maximum_z - m_minimum_z;

    mote.m_origin =
    {
        .m_x = m_minimum_x - margin + Random(index, cycle, 0) * x_span,
        .m_y = 0.15f + Random(index, cycle, 1) * 1.6f,
        .m_z = m_minimum_z + Random(index, cycle, 2) * z_span,
    };

    float nearest = 1.0e9f;

    for (u32 column = 0; column < m_column_count; ++column)
    {
        const float dx = m_columns[column].m_x - mote.m_origin.m_x;
        const float dz = m_columns[column].m_z - mote.m_origin.m_z;
        const float distance = dx * dx + dz * dz;

        if (distance < nearest)
        {
            nearest = distance;
        }
    }

    mote.m_brightness = 0.35f + 0.65f / (1.0f + nearest * 2.0f);
    m_cycles[index] = cycle;
}

float IntroMotes::Evaluate(u32 index, u32 frame, IntroVertex& position)
{
    constexpr float full_turn = 6.283185307f;
    constexpr float rise = 1.6f;
    constexpr float sway = 0.16f;
    const u32 life = 240 + static_cast<u32>(Random(index, 0, 3) * 180.0f);
    const u32 age_frames = frame + static_cast<u32>(Random(index, 0, 4) * static_cast<float>(life));
    const u32 cycle = age_frames / life;
    const float age = static_cast<float>(age_frames % life) / static_cast<float>(life);

    if (m_cycles[index] != cycle)
    {
        Spawn(index, cycle);
    }

    const auto& mote = m_motes[index];
    const float sway_angle = Random(index, 0, 5) * full_turn + static_cast<float>(frame) * 0.021f;

    position =
    {
        .m_x = mote.m_origin.m_x + Sin(sway_angle) * sway,
        .m_y = mote.m_origin.m_y + age * rise,
        .m_z = mote.m_origin.m_z + Cos(sway_angle * 0.8f) * sway * 0.7f,
    };

    return mote.m_brightness * Sin(age * full_turn * 0.5f);
}

class IntroLighting
{
public:
    IntroLighting();
    // Draws the floor and column glows. Returns the light texture, which
    // stays valid until the frame is presented.
    u32 Draw(const IntroCamera& camera, const IntroAtmosphere& atmosphere, const IntroColumn* columns, const float* heights,
             u32 column_count, float motion, float opacity) const;
    // Drawn in the column depth pass, so columns hide the motes behind them.
    void DrawMotes(u32 texture, const IntroCamera& camera, const IntroAtmosphere& atmosphere, IntroMotes& motes, u32 frame,
                   float opacity) const;

private:
    static constexpr u16 width = 64;
    static constexpr u16 height = 32;

    void DrawLight(u32 texture, const IntroCamera& camera, const IntroAtmosphere& atmosphere, IntroVertex point,
                   float radius_x, float radius_y, Color color, bool depth_tested = false) const;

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

void IntroLighting::DrawLight(u32 texture, const IntroCamera& camera, const IntroAtmosphere& atmosphere, IntroVertex point,
                              float radius_x, float radius_y, Color color, bool depth_tested) const
{
    // Lights fade into the haze like the columns around them.
    color = ScaleAlpha(color, 1.0f - atmosphere.Fog(point));
    SolidVertex center;

    if (!ProjectIntroVertex(camera, point, center))
    {
        return;
    }

    const float inverse_depth = static_cast<float>(center.m_z) / 268435456.0f;
    const s32 half_width = static_cast<s32>(radius_x * 430.0f * inverse_depth);
    const s32 half_height = static_cast<s32>(radius_y * 402.0f * inverse_depth);
    const s32 x = center.m_x / GS_FIXED_ONE - half_width;
    const s32 y = center.m_y / GS_FIXED_ONE - half_height;
    const auto& display = g_renderer->Display();
    const s32 right = x + 2 * half_width;
    const s32 bottom = y + 2 * half_height;
    const bool has_size = half_width > 0 && half_height > 0;
    const bool on_screen = x < display.width && y < display.height && right > 0 && bottom > 0;
    const bool in_gs_range = x >= -1024 && y >= -1024 && right <= 1024 && bottom <= 1024;

    if (!has_size || !on_screen || !in_gs_range)
    {
        return;
    }

    u32 depth = 0;

    // The depth buffer is 16-bit; scale like DrawShadedTriangles does for the
    // columns, or every mote would pass the test as the nearest point.
    if (depth_tested)
    {
        depth = center.m_z >> 16;
    }

    BlitTexture(&display, texture, width, height, 0, 0,
                static_cast<u16>(2 * half_width), static_cast<u16>(2 * half_height),
                color, true, true, true, static_cast<s16>(GS_FIXED(x)), static_cast<s16>(GS_FIXED(y)), depth);
}

u32 IntroLighting::Draw(const IntroCamera& camera, const IntroAtmosphere& atmosphere, const IntroColumn* columns, const float* heights,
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

        const Color spill = OsdAccent(110, spill_alpha);

        DrawLight(texture, camera, atmosphere, floor, radius, radius * floor_tilt, spill);

        const float halo_radius = motion * 0.47f + 0.61f;

        const IntroVertex top =
        {
            .m_x = column.m_x,
            .m_y = column_height - 0.12f,
            .m_z = column.m_z,
        };

        // The sweep makes the halos bloom as it passes.
        constexpr float sweep_bloom = 60.0f;
        const float halo_level = (9.0f + 23.0f * motion) * opacity + atmosphere.Sweep(top) * sweep_bloom;
        const u8 halo_alpha = static_cast<u8>(halo_level);

        const Color halo = OsdAccent(116, halo_alpha);

        DrawLight(texture, camera, atmosphere, top, halo_radius, halo_radius, halo);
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

            const Color haze = OsdAccent(70, haze_alpha);

            DrawLight(texture, camera, atmosphere, middle, 2.9f, 2.3f, haze);
        }
    }

    return texture;
}

void IntroLighting::DrawMotes(u32 texture, const IntroCamera& camera, const IntroAtmosphere& atmosphere, IntroMotes& motes, u32 frame,
                              float opacity) const
{
    SetAdditiveBlending();

    for (u32 index = 0; index < IntroMotes::count; ++index)
    {
        IntroVertex position;
        const float brightness = motes.Evaluate(index, frame, position);
        const u8 alpha = static_cast<u8>(brightness * 128.0f * opacity);

        if (alpha == 0)
        {
            continue;
        }

        const Color mote = OsdAccent(230, alpha);

        DrawLight(texture, camera, atmosphere, position, 0.09f, 0.09f, mote, true);
    }
}

// One corner of a column face, in the world and on screen. 32 bytes, so
// indexing needs no 64-bit multiply, which OSDSYS lacks.
struct IntroCorner
{
    SolidVertex m_vertex;
    IntroVertex m_point;
};

static_assert(sizeof(IntroCorner) == 32);

// Whether a face starts with a floor corner followed by a raised one.
static bool RisesFromFloor(const IntroCorner (&quad)[4])
{
    const bool floor = quad[0].m_point.m_y == 0.0f;
    const bool raised = quad[1].m_point.m_y > 0.0f;
    return floor && raised;
}

static bool MakeCorner(const IntroCamera& camera, IntroVertex point, IntroCorner& corner)
{
    corner.m_point = point;
    return ProjectIntroVertex(camera, point, corner.m_vertex);
}

class IntroBatch
{
public:
    explicit IntroBatch(const IntroAtmosphere& atmosphere)
      : m_atmosphere{atmosphere}
    {
    }

    void DrawBox(const IntroCamera& camera, const IntroVertex* vertices, const IntroFace* faces,
                 float x, float z, float width, float height, float depth, Color color);
    void Flush();

private:
    // A split side face adds four triangles.
    static constexpr usize face_triangles = 4;

    void AddQuad(const IntroCorner& first, const IntroCorner& second, const IntroCorner& third,
                 const IntroCorner& fourth, Color color);

    const IntroAtmosphere& m_atmosphere;
    ShadedTriangle m_triangles[64];
    usize m_count{};
};

void IntroBatch::AddQuad(const IntroCorner& first, const IntroCorner& second, const IntroCorner& third,
                         const IntroCorner& fourth, Color color)
{
    const Color colors[] =
    {
        m_atmosphere.Light(first.m_point, color),
        m_atmosphere.Light(second.m_point, color),
        m_atmosphere.Light(third.m_point, color),
        m_atmosphere.Light(fourth.m_point, color),
    };

    const u8 fog[] =
    {
        m_atmosphere.FogCoefficient(first.m_point),
        m_atmosphere.FogCoefficient(second.m_point),
        m_atmosphere.FogCoefficient(third.m_point),
        m_atmosphere.FogCoefficient(fourth.m_point),
    };

    m_triangles[m_count++] = ShadedTriangle
    {
        .m_vertices = {first.m_vertex, second.m_vertex, third.m_vertex},
        .m_colors = {colors[0], colors[1], colors[2]},
        .m_fog = {fog[0], fog[1], fog[2]},
    };

    m_triangles[m_count++] = ShadedTriangle
    {
        .m_vertices = {first.m_vertex, third.m_vertex, fourth.m_vertex},
        .m_colors = {colors[0], colors[2], colors[3]},
        .m_fog = {fog[0], fog[2], fog[3]},
    };
}

void IntroBatch::DrawBox(const IntroCamera& camera, const IntroVertex* vertices, const IntroFace* faces,
                        float x, float z, float width, float height, float depth, Color color)
{
    IntroCorner corners[vertex_count];

    for (usize index = 0; index < vertex_count; ++index)
    {
        const auto& vertex = vertices[index];

        const IntroVertex point =
        {
            .m_x = x + vertex.m_x * width,
            .m_y = vertex.m_y * height,
            .m_z = z + vertex.m_z * depth,
        };

        if (!MakeCorner(camera, point, corners[index]))
        {
            return;
        }
    }

    // Side faces split at the top of the mist, so it stays a band on the
    // floor instead of a gradient up the whole column.
    const bool misty = height > IntroAtmosphere::mist_height;
    const float mist_fraction = IntroAtmosphere::mist_height / height;

    for (usize index = 0; index < face_count; ++index)
    {
        const auto& face = faces[index];

        IntroCorner quad[] =
        {
            corners[face.m_indices[0]],
            corners[face.m_indices[1]],
            corners[face.m_indices[2]],
            corners[face.m_indices[3]],
        };

        const auto& a = quad[0].m_vertex;
        const auto& b = quad[1].m_vertex;
        const auto& c = quad[2].m_vertex;

        if ((b.m_x - a.m_x) * (c.m_y - a.m_y) - (b.m_y - a.m_y) * (c.m_x - a.m_x) >= 0)
        {
            continue;
        }

        if (m_count + face_triangles > ARRAY_SIZE(m_triangles))
        {
            Flush();
        }

        const Color face_color =
        {
            .m_red = static_cast<u8>(color.m_red * face.m_brightness),
            .m_green = static_cast<u8>(color.m_green * face.m_brightness),
            .m_blue = static_cast<u8>(color.m_blue * face.m_brightness),
            .m_alpha = color.m_alpha,
        };

        // Turn a side face so it starts with a floor corner followed by a top
        // one. Turning keeps the winding.
        u32 turns = 0;

        while (turns < 4 && !RisesFromFloor(quad))
        {
            const IntroCorner first = quad[0];
            quad[0] = quad[1];
            quad[1] = quad[2];
            quad[2] = quad[3];
            quad[3] = first;
            ++turns;
        }

        const bool side = turns < 4;
        IntroCorner middle[2];
        bool split = false;

        if (side && misty)
        {
            const IntroVertex first = Interpolate(quad[0].m_point, quad[1].m_point, mist_fraction);
            const IntroVertex second = Interpolate(quad[3].m_point, quad[2].m_point, mist_fraction);
            const bool first_made = MakeCorner(camera, first, middle[0]);
            const bool second_made = MakeCorner(camera, second, middle[1]);
            split = first_made && second_made;
        }

        if (split)
        {
            AddQuad(quad[0], middle[0], middle[1], quad[3], face_color);
            AddQuad(middle[0], quad[1], quad[2], middle[1], face_color);
        }
        else
        {
            AddQuad(quad[0], quad[1], quad[2], quad[3], face_color);
        }
    }
}

void IntroBatch::Flush()
{
    if (m_count != 0)
    {
        DrawShadedTriangles(g_renderer->Display(), m_triangles, m_count,
                            m_triangles[0].m_colors[0].m_alpha < 0x80, true);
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

// The sweep starts once the columns have settled into the logo and crosses
// it before the music fades.
constexpr u32 intro_sweep_begin = 410;
constexpr u32 intro_sweep_frames = 80;
constexpr float intro_sweep_strength = 0.75f;

// Where the sweep is at frame. reach is how far either side of the centre
// it starts and ends, past the formation's edges.
static IntroSweep SweepAt(u32 frame, float reach, float opacity)
{
    IntroSweep sweep{.m_position = 0.0f, .m_strength = 0.0f};
    const bool started = frame >= intro_sweep_begin;
    const bool finished = frame >= intro_sweep_begin + intro_sweep_frames;

    if (started && !finished)
    {
        const float progress = static_cast<float>(frame - intro_sweep_begin) / intro_sweep_frames;
        sweep.m_position = reach * (2.0f * progress - 1.0f);
        sweep.m_strength = intro_sweep_strength * opacity;
    }

    return sweep;
}

bool PlayIntro(const u8* data, usize size, OsdUi& ui, Gamepad& gamepad)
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
    IntroMotes motes{columns, header.m_column_count};
    float sweep_reach = 0.0f;

    for (u32 index = 0; index < header.m_column_count; ++index)
    {
        const auto& column = columns[index];
        float extent = column.m_x;

        if (extent < 0.0f)
        {
            extent = -extent;
        }

        if (extent > sweep_reach)
        {
            sweep_reach = extent;
        }
    }

    // Start and end with the slanted band wholly off the formation.
    sweep_reach += IntroAtmosphere::sweep_half_width + 3.0f * IntroAtmosphere::sweep_slant;
    float heights[256];
    constexpr u32 transition_frames = 60;
    constexpr u32 audio_fade_end = 50;
    u32 shot_index = 0;
    auto shot = ReadRecord<IntroShot>(data, header.m_shots, shot_index);
    u32 shot_frame = 0;
    // Frames into the fade to the menu, counted from 1, or 0 before it.
    u32 transition = 0;
    bool audio_fading = false;
    IntroCamera camera{};

    for (u32 elapsed_frames = 0; transition <= transition_frames; ++elapsed_frames)
    {
        const bool final_shot = shot_index + 1 == header.m_shot_count;
        u32 audio_fade = 0;

        // Read the pad on every frame, so presses during the intro are used
        // up here instead of reaching the menu.
        gamepad.Update();

        if (transition == 0)
        {
            camera = EvaluateCamera(shot, shot_frame);
            u32 audio_lead = 60;

            if (shot.m_frames < audio_lead)
            {
                audio_lead = shot.m_frames;
            }

            if (final_shot && shot_frame == shot.m_frames - audio_lead)
            {
                audio_fade = audio_lead + audio_fade_end;
                audio_fading = true;
            }

            const bool skipped = gamepad.WasPressed(Button::Start) || gamepad.WasPressed(ui.ConfirmButton());

            if (skipped && !audio_fading)
            {
                audio_fade = audio_fade_end;
                audio_fading = true;
            }

            if (skipped)
            {
                transition = 1;
            }
        }

        const bool transitioning = transition != 0;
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

        DrawSprite(display, 0, 0, display.width, display.height, background);
        // The mist is lit by the column glows, so it fades with them.
        const Color mist = OsdAccent(static_cast<u8>(90.0f * glow), 0x80);
        const IntroAtmosphere atmosphere{camera, mist, SweepAt(elapsed_frames, sweep_reach, glow)};
        SetFogColor(background);

        const bool lit = glow > 0.0f;
        u32 light_texture = 0;

        if (lit)
        {
            light_texture = lighting.Draw(camera, atmosphere, columns, heights, header.m_column_count, motion, glow);
        }

        if (column_alpha != 0)
        {
            if (column_alpha < 0x80)
            {
                SetAlphaBlending();
            }

            g_renderer->BeginDepthPass();
            IntroBatch batch{atmosphere};

            for (u32 column_index = 0; column_index < header.m_column_count; ++column_index)
            {
                const auto& column = columns[column_index];
                Color color = OsdAccentTint(column.m_color);
                color.m_alpha = column_alpha;
                batch.DrawBox(camera, vertices, faces, column.m_x, column.m_z,
                              column.m_width, heights[column_index], column.m_width, color);
            }

            batch.Flush();

            // The motes fade out as the columns settle into the logo.
            if (lit && motion > 0.0f)
            {
                lighting.DrawMotes(light_texture, camera, atmosphere, motes, elapsed_frames, motion * glow);
            }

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
            ++transition;
            continue;
        }

        ++shot_frame;

        if (shot_frame < shot.m_frames)
        {
            continue;
        }

        if (final_shot)
        {
            transition = 1;
            continue;
        }

        ++shot_index;
        shot = ReadRecord<IntroShot>(data, header.m_shots, shot_index);
        shot_frame = 0;
    }

    return true;
}
