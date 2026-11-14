// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once
#include <ee/osdsys/panic.hpp>
#include <common/types.h>

template<typename T, usize Capacity>
struct StaticArray
{
    [[nodiscard]] static consteval usize Size() noexcept;
    [[nodiscard]] static consteval bool IsEmpty() noexcept;
    [[nodiscard]] constexpr T* Data() noexcept;
    [[nodiscard]] constexpr const T* Data() const noexcept;
    [[nodiscard]] constexpr T* Begin() noexcept;
    [[nodiscard]] constexpr const T* Begin() const noexcept;
    [[nodiscard]] constexpr T* End() noexcept;
    [[nodiscard]] constexpr const T* End() const noexcept;
    [[nodiscard]] constexpr T& operator[](usize index);
    [[nodiscard]] constexpr const T& operator[](usize index) const;
    [[nodiscard]] constexpr T& Front();
    [[nodiscard]] constexpr const T& Front() const;
    [[nodiscard]] constexpr T& Back();
    [[nodiscard]] constexpr const T& Back() const;
    T m_elements[Capacity];
};

template<typename T>
struct StaticArray<T, 0>
{
    [[nodiscard]] static consteval usize Size() noexcept;
    [[nodiscard]] static consteval bool IsEmpty() noexcept;
    [[nodiscard]] constexpr T* Data() noexcept;
    [[nodiscard]] constexpr const T* Data() const noexcept;
    [[nodiscard]] constexpr T* Begin() noexcept;
    [[nodiscard]] constexpr const T* Begin() const noexcept;
    [[nodiscard]] constexpr T* End() noexcept;
    [[nodiscard]] constexpr const T* End() const noexcept;
    [[nodiscard]] T& operator[](usize index);
    [[nodiscard]] const T& operator[](usize index) const;
    [[nodiscard]] T& Front();
    [[nodiscard]] const T& Front() const;
    [[nodiscard]] T& Back();
    [[nodiscard]] const T& Back() const;
};

template<typename T, usize Capacity>
consteval usize StaticArray<T, Capacity>::Size() noexcept
{
    return Capacity;
}

template<typename T, usize Capacity>
consteval bool StaticArray<T, Capacity>::IsEmpty() noexcept
{
    return false;
}

template<typename T, usize Capacity>
constexpr T* StaticArray<T, Capacity>::Data() noexcept
{
    return m_elements;
}

template<typename T, usize Capacity>
constexpr const T* StaticArray<T, Capacity>::Data() const noexcept
{
    return m_elements;
}

template<typename T, usize Capacity>
constexpr T* StaticArray<T, Capacity>::Begin() noexcept
{
    return m_elements;
}

template<typename T, usize Capacity>
constexpr const T* StaticArray<T, Capacity>::Begin() const noexcept
{
    return m_elements;
}

template<typename T, usize Capacity>
constexpr T* StaticArray<T, Capacity>::End() noexcept
{
    return m_elements + Capacity;
}

template<typename T, usize Capacity>
constexpr const T* StaticArray<T, Capacity>::End() const noexcept
{
    return m_elements + Capacity;
}

template<typename T, usize Capacity>
constexpr T& StaticArray<T, Capacity>::Front()
{
    return (*this)[0];
}

template<typename T, usize Capacity>
constexpr const T& StaticArray<T, Capacity>::Front() const
{
    return (*this)[0];
}

template<typename T, usize Capacity>
constexpr T& StaticArray<T, Capacity>::Back()
{
    return (*this)[Capacity - 1];
}

template<typename T, usize Capacity>
constexpr const T& StaticArray<T, Capacity>::Back() const
{
    return (*this)[Capacity - 1];
}

template<typename T, usize Capacity>
constexpr T& StaticArray<T, Capacity>::operator[](usize index)
{
    if (index >= Capacity)
    {
        panic("StaticArray index out of bounds");
    }

    return m_elements[index];
}

template<typename T, usize Capacity>
constexpr const T& StaticArray<T, Capacity>::operator[](usize index) const
{
    if (index >= Capacity)
    {
        panic("StaticArray index out of bounds");
    }

    return m_elements[index];
}

template<typename T>
consteval usize StaticArray<T, 0>::Size() noexcept
{
    return 0;
}

template<typename T>
consteval bool StaticArray<T, 0>::IsEmpty() noexcept
{
    return true;
}

template<typename T>
constexpr T* StaticArray<T, 0>::Data() noexcept
{
    return nullptr;
}

template<typename T>
constexpr const T* StaticArray<T, 0>::Data() const noexcept
{
    return nullptr;
}

template<typename T>
constexpr T* StaticArray<T, 0>::Begin() noexcept
{
    return nullptr;
}

template<typename T>
constexpr const T* StaticArray<T, 0>::Begin() const noexcept
{
    return nullptr;
}

template<typename T>
constexpr T* StaticArray<T, 0>::End() noexcept
{
    return nullptr;
}

template<typename T>
constexpr const T* StaticArray<T, 0>::End() const noexcept
{
    return nullptr;
}

template<typename T>
T& StaticArray<T, 0>::operator[](usize)
{
    panic("StaticArray index out of bounds");
}

template<typename T>
const T& StaticArray<T, 0>::operator[](usize) const
{
    panic("StaticArray index out of bounds");
}

template<typename T>
T& StaticArray<T, 0>::Front()
{
    panic("StaticArray is empty");
}

template<typename T>
const T& StaticArray<T, 0>::Front() const
{
    panic("StaticArray is empty");
}

template<typename T>
T& StaticArray<T, 0>::Back()
{
    panic("StaticArray is empty");
}

template<typename T>
const T& StaticArray<T, 0>::Back() const
{
    panic("StaticArray is empty");
}
