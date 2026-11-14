// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/osdsys/panic.hpp>
#include <ee/osdsys/utility.hpp>

template<typename T>
class Optional
{
public:
    constexpr Optional() noexcept = default;
    constexpr Optional(const T& value);
    constexpr Optional(T&& value);
    constexpr Optional(const Optional& other);
    constexpr Optional(Optional&& other);
    constexpr ~Optional();
    constexpr Optional& operator=(const Optional& other);
    constexpr Optional& operator=(Optional&& other);
    template<typename... Arguments>
    constexpr T& Emplace(Arguments&&... arguments);
    constexpr void Reset() noexcept;
    [[nodiscard]] constexpr bool HasValue() const noexcept;
    [[nodiscard]] constexpr explicit operator bool() const noexcept;
    [[nodiscard]] constexpr T& Value();
    [[nodiscard]] constexpr const T& Value() const;
    [[nodiscard]] constexpr T& operator*();
    [[nodiscard]] constexpr const T& operator*() const;
    [[nodiscard]] constexpr T* operator->();
    [[nodiscard]] constexpr const T* operator->() const;

private:
    union Storage
    {
        constexpr Storage() noexcept;
        constexpr ~Storage();
        char m_empty;
        T m_value;
    } m_storage;
    bool m_engaged{};
};

template<typename T>
constexpr Optional<T>::Storage::Storage() noexcept
  : m_empty{}
{
}

template<typename T>
constexpr Optional<T>::Storage::~Storage()
{
}

template<typename T>
constexpr Optional<T>::Optional(const T& value)
  : m_engaged{true}
{
    ConstructAt(&m_storage.m_value, value);
}

template<typename T>
constexpr Optional<T>::Optional(T&& value)
  : m_engaged{true}
{
    ConstructAt(&m_storage.m_value, Move(value));
}

template<typename T>
constexpr Optional<T>::Optional(const Optional& other)
  : m_engaged{other.m_engaged}
{
    if (m_engaged)
    {
        ConstructAt(&m_storage.m_value, other.m_storage.m_value);
    }
}

template<typename T>
constexpr Optional<T>::Optional(Optional&& other)
  : m_engaged{other.m_engaged}
{
    if (m_engaged)
    {
        ConstructAt(&m_storage.m_value, Move(other.m_storage.m_value));
    }
}

template<typename T>
constexpr Optional<T>::~Optional()
{
    Reset();
}

template<typename T>
constexpr Optional<T>& Optional<T>::operator=(const Optional& other)
{
    if (this == &other)
    {
        return *this;
    }

    Reset();

    if (other.m_engaged)
    {
        ConstructAt(&m_storage.m_value, other.m_storage.m_value);
        m_engaged = true;
    }

    return *this;
}

template<typename T>
constexpr Optional<T>& Optional<T>::operator=(Optional&& other)
{
    if (this == &other)
    {
        return *this;
    }

    Reset();

    if (other.m_engaged)
    {
        ConstructAt(&m_storage.m_value, Move(other.m_storage.m_value));
        m_engaged = true;
    }

    return *this;
}

template<typename T>
template<typename... Arguments>
constexpr T& Optional<T>::Emplace(Arguments&&... arguments)
{
    Reset();
    T* result = ConstructAt(&m_storage.m_value,
                            Forward<Arguments>(arguments)...);
    m_engaged = true;
    return *result;
}

template<typename T>
constexpr void Optional<T>::Reset() noexcept
{
    if (m_engaged)
    {
        DestroyAt(&m_storage.m_value);
        m_engaged = false;
    }
}

template<typename T>
constexpr bool Optional<T>::HasValue() const noexcept
{
    return m_engaged;
}

template<typename T>
constexpr Optional<T>::operator bool() const noexcept
{
    return m_engaged;
}

template<typename T>
constexpr T& Optional<T>::Value()
{
    if (!m_engaged)
    {
        panic("Optional has no value");
    }

    return m_storage.m_value;
}

template<typename T>
constexpr const T& Optional<T>::Value() const
{
    if (!m_engaged)
    {
        panic("Optional has no value");
    }

    return m_storage.m_value;
}

template<typename T>
constexpr T& Optional<T>::operator*()
{
    return Value();
}

template<typename T>
constexpr const T& Optional<T>::operator*() const
{
    return Value();
}

template<typename T>
constexpr T* Optional<T>::operator->()
{
    return &Value();
}

template<typename T>
constexpr const T* Optional<T>::operator->() const
{
    return &Value();
}
