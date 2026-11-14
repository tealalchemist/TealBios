// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/osdsys/panic.hpp>
#include <ee/osdsys/static_array.hpp>

#include <common/types.h>

template<typename T>
class Span
{
public:
    constexpr Span() noexcept = default;
    constexpr Span(T* data, usize size) noexcept;

    template<usize Count>
    constexpr Span(T (&array)[Count]) noexcept;

    template<typename U, usize Count>
    constexpr Span(StaticArray<U, Count>& array) noexcept;

    template<typename U, usize Count>
    constexpr Span(const StaticArray<U, Count>& array) noexcept;

    template<typename U>
    constexpr Span(const Span<U>& other) noexcept;

    [[nodiscard]] constexpr T* Data() const noexcept;
    [[nodiscard]] constexpr usize Size() const noexcept;
    [[nodiscard]] constexpr bool IsEmpty() const noexcept;
    [[nodiscard]] constexpr T* Begin() const noexcept;
    [[nodiscard]] constexpr T* End() const noexcept;
    [[nodiscard]] constexpr T& operator[](usize index) const;
    [[nodiscard]] constexpr Span Subspan(usize offset, usize count) const;

private:
    T* m_data{};
    usize m_size{};
};

template<typename T>
constexpr Span<T>::Span(T* data, usize size) noexcept
  : m_data{data}
  , m_size{size}
{
}

template<typename T>
template<usize Count>
constexpr Span<T>::Span(T (&array)[Count]) noexcept
  : m_data{array}
  , m_size{Count}
{
}

template<typename T>
template<typename U, usize Count>
constexpr Span<T>::Span(StaticArray<U, Count>& array) noexcept
  : m_data{array.Data()}
  , m_size{Count}
{
}

template<typename T>
template<typename U, usize Count>
constexpr Span<T>::Span(const StaticArray<U, Count>& array) noexcept
  : m_data{array.Data()}
  , m_size{Count}
{
}

template<typename T>
template<typename U>
constexpr Span<T>::Span(const Span<U>& other) noexcept
  : m_data{other.Data()}
  , m_size{other.Size()}
{
}

template<typename T>
constexpr T* Span<T>::Data() const noexcept
{
    return m_data;
}

template<typename T>
constexpr usize Span<T>::Size() const noexcept
{
    return m_size;
}

template<typename T>
constexpr bool Span<T>::IsEmpty() const noexcept
{
    return m_size == 0;
}

template<typename T>
constexpr T* Span<T>::Begin() const noexcept
{
    return m_data;
}

template<typename T>
constexpr T* Span<T>::End() const noexcept
{
    if (m_size == 0)
    {
        return m_data;
    }

    return m_data + m_size;
}

template<typename T>
constexpr T& Span<T>::operator[](usize index) const
{
    if (index >= m_size)
    {
        panic("Span index out of bounds");
    }

    return m_data[index];
}

template<typename T>
constexpr Span<T> Span<T>::Subspan(usize offset, usize count) const
{
    if (offset > m_size || count > m_size - offset)
    {
        panic("Span subspan out of bounds");
    }

    return {m_data + offset, count};
}
