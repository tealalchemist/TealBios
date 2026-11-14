// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once
#include <ee/osdsys/panic.hpp>
#include <common/types.h>

class StringView
{
public:
    constexpr StringView() noexcept = default;
    constexpr StringView(const char* data, usize size) noexcept;
    template<usize Count>
    constexpr StringView(const char (&text)[Count]) noexcept;
    explicit constexpr StringView(const char* text) noexcept;
    [[nodiscard]] constexpr const char* Data() const noexcept;
    [[nodiscard]] constexpr usize Size() const noexcept;
    [[nodiscard]] constexpr bool IsEmpty() const noexcept;
    [[nodiscard]] constexpr const char* Begin() const noexcept;
    [[nodiscard]] constexpr const char* End() const noexcept;
    [[nodiscard]] constexpr char operator[](usize index) const;
    [[nodiscard]] constexpr StringView Substr(usize offset, usize count) const;
    friend constexpr bool operator==(StringView left, StringView right) noexcept;
private:
    static constexpr usize Length(const char* text) noexcept;
    const char* m_data{};
    usize m_size{};
};

constexpr StringView::StringView(const char* data, usize size) noexcept
  : m_data{data}
  , m_size{size}
{
}

template<usize Count>
constexpr StringView::StringView(const char (&text)[Count]) noexcept
  : m_data{text}
  , m_size{Count - 1}
{
}
constexpr StringView::StringView(const char* text) noexcept
  : m_data{text}
  , m_size{Length(text)}
{
}

constexpr const char* StringView::Data() const noexcept
{
    return m_data;
}

constexpr usize StringView::Size() const noexcept
{
    return m_size;
}

constexpr bool StringView::IsEmpty() const noexcept
{
    return m_size == 0;
}

constexpr const char* StringView::Begin() const noexcept
{
    return m_data;
}

constexpr const char* StringView::End() const noexcept
{
    if (m_size == 0)
    {
        return m_data;
    }

    return m_data + m_size;
}

constexpr char StringView::operator[](usize index) const
{
    if (index >= m_size)
    {
        panic("StringView index out of bounds");
    }

    return m_data[index];
}

constexpr StringView StringView::Substr(usize offset, usize count) const
{
    if (offset > m_size || count > m_size - offset)
    {
        panic("StringView substring out of bounds");
    }

    return {m_data + offset, count};
}

constexpr bool operator==(StringView left, StringView right) noexcept
{
    if (left.m_size != right.m_size)
    {
        return false;
    }

    for (usize index = 0; index < left.m_size; ++index)
    {
        if (left.m_data[index] != right.m_data[index])
        {
            return false;
        }
    }

    return true;
}

constexpr usize StringView::Length(const char* text) noexcept
{
    if (text == nullptr)
    {
        return 0;
    }

    usize result = 0;

    while (text[result] != '\0')
    {
        ++result;
    }

    return result;
}
