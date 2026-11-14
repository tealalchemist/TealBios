// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

#include <ee/osdsys/memory_resource.hpp>
#include <ee/osdsys/panic.hpp>
#include <ee/osdsys/span.hpp>
#include <ee/osdsys/utility.hpp>

template<typename T>
class DynamicArray
{
public:
    explicit DynamicArray(MemoryResource& resource) noexcept;
    DynamicArray(MemoryResource& resource, usize size);
    DynamicArray(const DynamicArray& other);
    DynamicArray(DynamicArray&& other) noexcept;
    ~DynamicArray();

    DynamicArray& operator=(const DynamicArray& other);
    DynamicArray& operator=(DynamicArray&& other);

    [[nodiscard]] T* Data() noexcept;
    [[nodiscard]] const T* Data() const noexcept;
    [[nodiscard]] usize Size() const noexcept;
    [[nodiscard]] usize Capacity() const noexcept;
    [[nodiscard]] bool IsEmpty() const noexcept;
    [[nodiscard]] T* Begin() noexcept;
    [[nodiscard]] const T* Begin() const noexcept;
    [[nodiscard]] T* End() noexcept;
    [[nodiscard]] const T* End() const noexcept;
    [[nodiscard]] Span<T> AsSpan() noexcept;
    [[nodiscard]] Span<const T> AsSpan() const noexcept;

    [[nodiscard]] T& operator[](usize index);
    [[nodiscard]] const T& operator[](usize index) const;
    [[nodiscard]] T& Front();
    [[nodiscard]] const T& Front() const;
    [[nodiscard]] T& Back();
    [[nodiscard]] const T& Back() const;

    void Reserve(usize capacity);
    void Resize(usize size);
    void Clear() noexcept;
    void PushBack(const T& value);
    void PushBack(T&& value);

    template<typename... Arguments>
    T& EmplaceBack(Arguments&&... arguments);

    void PopBack();

private:
    [[nodiscard]] usize NextCapacity() const;
    void MoveFrom(DynamicArray& other);

    PolymorphicAllocator<T> m_allocator;
    T* m_data{};
    usize m_size{};
    usize m_capacity{};
};

template<typename T>
DynamicArray<T>::DynamicArray(MemoryResource& resource) noexcept
  : m_allocator{resource}
{
}

template<typename T>
DynamicArray<T>::DynamicArray(MemoryResource& resource, usize size)
  : m_allocator{resource}
{
    Resize(size);
}

template<typename T>
DynamicArray<T>::DynamicArray(const DynamicArray& other)
  : m_allocator{other.m_allocator}
{
    Reserve(other.m_size);

    for (usize index = 0; index < other.m_size; ++index)
    {
        ConstructAt(m_data + index, other.m_data[index]);
    }

    m_size = other.m_size;
}

template<typename T>
DynamicArray<T>::DynamicArray(DynamicArray&& other) noexcept
  : m_allocator{other.m_allocator}
  , m_data{other.m_data}
  , m_size{other.m_size}
  , m_capacity{other.m_capacity}
{
    other.m_data = nullptr;
    other.m_size = 0;
    other.m_capacity = 0;
}

template<typename T>
DynamicArray<T>::~DynamicArray()
{
    Clear();
    m_allocator.Deallocate(m_data, m_capacity);
}

template<typename T>
DynamicArray<T>& DynamicArray<T>::operator=(const DynamicArray& other)
{
    if (this == &other)
    {
        return *this;
    }

    Clear();
    Reserve(other.m_size);

    for (usize index = 0; index < other.m_size; ++index)
    {
        ConstructAt(m_data + index, other.m_data[index]);
    }

    m_size = other.m_size;
    return *this;
}

template<typename T>
DynamicArray<T>& DynamicArray<T>::operator=(DynamicArray&& other)
{
    if (this == &other)
    {
        return *this;
    }

    Clear();

    if (&m_allocator.Resource() == &other.m_allocator.Resource())
    {
        m_allocator.Deallocate(m_data, m_capacity);
        m_data = other.m_data;
        m_size = other.m_size;
        m_capacity = other.m_capacity;
        other.m_data = nullptr;
        other.m_size = 0;
        other.m_capacity = 0;
        return *this;
    }

    Reserve(other.m_size);
    MoveFrom(other);
    return *this;
}

template<typename T>
T* DynamicArray<T>::Data() noexcept
{
    return m_data;
}

template<typename T>
const T* DynamicArray<T>::Data() const noexcept
{
    return m_data;
}

template<typename T>
usize DynamicArray<T>::Size() const noexcept
{
    return m_size;
}

template<typename T>
usize DynamicArray<T>::Capacity() const noexcept
{
    return m_capacity;
}

template<typename T>
bool DynamicArray<T>::IsEmpty() const noexcept
{
    return m_size == 0;
}

template<typename T>
T* DynamicArray<T>::Begin() noexcept
{
    return m_data;
}

template<typename T>
const T* DynamicArray<T>::Begin() const noexcept
{
    return m_data;
}

template<typename T>
T* DynamicArray<T>::End() noexcept
{
    if (m_size == 0)
    {
        return m_data;
    }

    return m_data + m_size;
}

template<typename T>
const T* DynamicArray<T>::End() const noexcept
{
    if (m_size == 0)
    {
        return m_data;
    }

    return m_data + m_size;
}

template<typename T>
Span<T> DynamicArray<T>::AsSpan() noexcept
{
    return {m_data, m_size};
}

template<typename T>
Span<const T> DynamicArray<T>::AsSpan() const noexcept
{
    return {m_data, m_size};
}

template<typename T>
T& DynamicArray<T>::operator[](usize index)
{
    if (index >= m_size)
    {
        panic("DynamicArray index out of bounds");
    }

    return m_data[index];
}

template<typename T>
const T& DynamicArray<T>::operator[](usize index) const
{
    if (index >= m_size)
    {
        panic("DynamicArray index out of bounds");
    }

    return m_data[index];
}

template<typename T>
T& DynamicArray<T>::Front()
{
    if (m_size == 0)
    {
        panic("DynamicArray is empty");
    }

    return m_data[0];
}

template<typename T>
const T& DynamicArray<T>::Front() const
{
    if (m_size == 0)
    {
        panic("DynamicArray is empty");
    }

    return m_data[0];
}

template<typename T>
T& DynamicArray<T>::Back()
{
    if (m_size == 0)
    {
        panic("DynamicArray is empty");
    }

    return m_data[m_size - 1];
}

template<typename T>
const T& DynamicArray<T>::Back() const
{
    if (m_size == 0)
    {
        panic("DynamicArray is empty");
    }

    return m_data[m_size - 1];
}

template<typename T>
void DynamicArray<T>::Reserve(usize capacity)
{
    if (capacity <= m_capacity)
    {
        return;
    }

    T* data = m_allocator.Allocate(capacity);

    for (usize index = 0; index < m_size; ++index)
    {
        ConstructAt(data + index, Move(m_data[index]));
        DestroyAt(m_data + index);
    }

    m_allocator.Deallocate(m_data, m_capacity);
    m_data = data;
    m_capacity = capacity;
}

template<typename T>
void DynamicArray<T>::Resize(usize size)
{
    if (size < m_size)
    {
        while (m_size > size)
        {
            --m_size;
            DestroyAt(m_data + m_size);
        }

        return;
    }

    Reserve(size);

    while (m_size < size)
    {
        ConstructAt(m_data + m_size);
        ++m_size;
    }
}

template<typename T>
void DynamicArray<T>::Clear() noexcept
{
    while (m_size != 0)
    {
        --m_size;
        DestroyAt(m_data + m_size);
    }
}

template<typename T>
void DynamicArray<T>::PushBack(const T& value)
{
    if (m_size == m_capacity)
    {
        T preserved{value};
        Reserve(NextCapacity());
        EmplaceBack(Move(preserved));
        return;
    }

    EmplaceBack(value);
}

template<typename T>
void DynamicArray<T>::PushBack(T&& value)
{
    if (m_size == m_capacity)
    {
        T preserved{Move(value)};
        Reserve(NextCapacity());
        EmplaceBack(Move(preserved));
        return;
    }

    EmplaceBack(Move(value));
}

template<typename T>
template<typename... Arguments>
T& DynamicArray<T>::EmplaceBack(Arguments&&... arguments)
{
    if (m_size == m_capacity)
    {
        Reserve(NextCapacity());
    }

    T* value = ConstructAt(m_data + m_size,
                           Forward<Arguments>(arguments)...);
    ++m_size;
    return *value;
}

template<typename T>
void DynamicArray<T>::PopBack()
{
    if (m_size == 0)
    {
        panic("DynamicArray is empty");
    }

    --m_size;
    DestroyAt(m_data + m_size);
}

template<typename T>
usize DynamicArray<T>::NextCapacity() const
{
    constexpr usize maximum = static_cast<usize>(-1) / sizeof(T);

    if (m_capacity == 0)
    {
        return 4;
    }

    if (m_capacity > maximum / 2)
    {
        panic("DynamicArray capacity overflow");
    }

    return m_capacity * 2;
}

template<typename T>
void DynamicArray<T>::MoveFrom(DynamicArray& other)
{
    for (usize index = 0; index < other.m_size; ++index)
    {
        ConstructAt(m_data + index, Move(other.m_data[index]));
    }

    m_size = other.m_size;
    other.Clear();
}
