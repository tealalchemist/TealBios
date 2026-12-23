// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

class Vector3
{
public:
    constexpr Vector3() noexcept = default;
    constexpr Vector3(float x, float y, float z) noexcept;

    [[nodiscard]] constexpr float X() const noexcept;
    [[nodiscard]] constexpr float Y() const noexcept;
    [[nodiscard]] constexpr float Z() const noexcept;

private:
    float m_x{};
    float m_y{};
    float m_z{};
};

class Matrix4
{
public:
    constexpr Matrix4() noexcept = default;

    [[nodiscard]] static constexpr Matrix4 Identity() noexcept;
    [[nodiscard]] static Matrix4 Translation(float x, float y,
                                             float z) noexcept;
    [[nodiscard]] static Matrix4 Scaling(float scale) noexcept;
    [[nodiscard]] static Matrix4 RotationX(float angle) noexcept;
    [[nodiscard]] static Matrix4 RotationY(float angle) noexcept;

    [[nodiscard]] constexpr Matrix4 operator*(const Matrix4& other) const
        noexcept;
    [[nodiscard]] constexpr Vector3 TransformPoint(const Vector3& point) const
        noexcept;

private:
    float m_values[4][4]{};
};

[[nodiscard]] float Sin(float angle) noexcept;
[[nodiscard]] float Cos(float angle) noexcept;
[[nodiscard]] float SquareRoot(float value) noexcept;

constexpr Vector3::Vector3(float x, float y, float z) noexcept
  : m_x{x}
  , m_y{y}
  , m_z{z}
{
}

constexpr float Vector3::X() const noexcept
{
    return m_x;
}

constexpr float Vector3::Y() const noexcept
{
    return m_y;
}

constexpr float Vector3::Z() const noexcept
{
    return m_z;
}

constexpr Matrix4 Matrix4::Identity() noexcept
{
    Matrix4 result;
    result.m_values[0][0] = 1.0f;
    result.m_values[1][1] = 1.0f;
    result.m_values[2][2] = 1.0f;
    result.m_values[3][3] = 1.0f;
    return result;
}

constexpr Matrix4 Matrix4::operator*(const Matrix4& other) const noexcept
{
    Matrix4 result;

    for (u32 row = 0; row < 4; ++row)
    {
        for (u32 column = 0; column < 4; ++column)
        {
            for (u32 index = 0; index < 4; ++index)
            {
                result.m_values[row][column] +=
                    m_values[row][index] * other.m_values[index][column];
            }
        }
    }

    return result;
}

constexpr Vector3 Matrix4::TransformPoint(const Vector3& point) const noexcept
{
    return
    {
        m_values[0][0] * point.X() + m_values[0][1] * point.Y()
            + m_values[0][2] * point.Z() + m_values[0][3],
        m_values[1][0] * point.X() + m_values[1][1] * point.Y()
            + m_values[1][2] * point.Z() + m_values[1][3],
        m_values[2][0] * point.X() + m_values[2][1] * point.Y()
            + m_values[2][2] * point.Z() + m_values[2][3],
    };
}

template <typename T>
constexpr T Absolute(T value) noexcept
{
    if (value < 0)
    {
        return -value;
    }

    return value;
}

template <typename T>
constexpr T Minimum(T first, T second) noexcept
{
    if (second < first)
    {
        return second;
    }

    return first;
}

template <typename T>
constexpr T Clamp(T value, T low, T high) noexcept
{
    if (value < low)
    {
        return low;
    }

    if (value > high)
    {
        return high;
    }

    return value;
}

inline float Sin(float angle) noexcept
{
    constexpr float pi = 3.14159265358979323846f;
    constexpr float halfPi = pi * 0.5f;
    constexpr float twoPi = pi * 2.0f;

    while (angle > pi)
    {
        angle -= twoPi;
    }

    while (angle < -pi)
    {
        angle += twoPi;
    }

    if (angle > halfPi)
    {
        angle = pi - angle;
    }
    else if (angle < -halfPi)
    {
        angle = -pi - angle;
    }

    const float squared = angle * angle;
    return angle * (1.0f - squared / 6.0f
                    + squared * squared / 120.0f
                    - squared * squared * squared / 5040.0f);
}

inline float Cos(float angle) noexcept
{
    constexpr float halfPi = 1.57079632679489661923f;
    return Sin(angle + halfPi);
}

inline float SquareRoot(float value) noexcept
{
    if (value <= 0.0f)
    {
        return 0.0f;
    }

    float result;

    if (value > 1.0f)
    {
        result = value;
    }
    else
    {
        result = 1.0f;
    }

    for (u32 iteration = 0; iteration < 8; ++iteration)
    {
        result = 0.5f * (result + value / result);
    }

    return result;
}

inline Matrix4 Matrix4::Translation(float x, float y, float z) noexcept
{
    Matrix4 result = Identity();
    result.m_values[0][3] = x;
    result.m_values[1][3] = y;
    result.m_values[2][3] = z;
    return result;
}

inline Matrix4 Matrix4::Scaling(float scale) noexcept
{
    Matrix4 result = Identity();
    result.m_values[0][0] = scale;
    result.m_values[1][1] = scale;
    result.m_values[2][2] = scale;
    return result;
}

inline Matrix4 Matrix4::RotationX(float angle) noexcept
{
    Matrix4 result = Identity();
    const float sine = Sin(angle);
    const float cosine = Cos(angle);
    result.m_values[1][1] = cosine;
    result.m_values[1][2] = -sine;
    result.m_values[2][1] = sine;
    result.m_values[2][2] = cosine;
    return result;
}

inline Matrix4 Matrix4::RotationY(float angle) noexcept
{
    Matrix4 result = Identity();
    const float sine = Sin(angle);
    const float cosine = Cos(angle);
    result.m_values[0][0] = cosine;
    result.m_values[0][2] = sine;
    result.m_values[2][0] = -sine;
    result.m_values[2][2] = cosine;
    return result;
}
