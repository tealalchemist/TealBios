// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

template<typename T>
struct RemoveReference
{
    using Type = T;
};

template<typename T>
struct RemoveReference<T&>
{
    using Type = T;
};

template<typename T>
struct RemoveReference<T&&>
{
    using Type = T;
};

template<typename T>
using RemoveReferenceType = typename RemoveReference<T>::Type;

template<typename T>
constexpr RemoveReferenceType<T>&& Move(T&& value) noexcept
{
    return static_cast<RemoveReferenceType<T>&&>(value);
}

template<typename T>
constexpr T&& Forward(RemoveReferenceType<T>& value) noexcept
{
    return static_cast<T&&>(value);
}

template<typename T>
constexpr T&& Forward(RemoveReferenceType<T>&& value) noexcept
{
    return static_cast<T&&>(value);
}

inline void* operator new(usize, void* location) noexcept
{
    return location;
}

template<typename T, typename... Arguments>
constexpr T* ConstructAt(T* location, Arguments&&... arguments)
{
    return ::new (static_cast<void*>(location))
        T(Forward<Arguments>(arguments)...);
}

template<typename T>
constexpr void DestroyAt(T* object)
{
    object->~T();
}
