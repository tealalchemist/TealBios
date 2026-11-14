// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

#include <ee/osdsys/panic.hpp>

class MemoryResource
{
public:
    [[nodiscard]] void* Allocate(usize size,
                                 usize alignment = alignof(void*));
    void Deallocate(void* memory, usize size = 0,
                    usize alignment = alignof(void*));

protected:
    MemoryResource() = default;
    ~MemoryResource() = default;

private:
    [[nodiscard]] virtual void* DoAllocate(usize size, usize alignment) = 0;
    virtual void DoDeallocate(void* memory, usize size,
                              usize alignment) = 0;
};

class FreeListMemoryResource final : public MemoryResource
{
public:
    FreeListMemoryResource(void* memory, usize size);

    FreeListMemoryResource(const FreeListMemoryResource&) = delete;
    FreeListMemoryResource& operator=(const FreeListMemoryResource&) = delete;

    [[nodiscard]] usize Capacity() const noexcept;
    [[nodiscard]] usize Available() const noexcept;

private:
    struct FreeBlock
    {
        usize size;
        FreeBlock* next;
    };

    struct AllocationHeader
    {
        usize offset;
        usize size;
    };

    [[nodiscard]] void* DoAllocate(usize size, usize alignment) override;
    void DoDeallocate(void* memory, usize size,
                      usize alignment) override;

    void InsertFreeBlock(FreeBlock* block);

    FreeBlock* m_freeBlocks;
    usize m_capacity;
    usize m_available;
};

template<typename T>
class PolymorphicAllocator
{
public:
    explicit PolymorphicAllocator(MemoryResource& resource) noexcept;

    template<typename U>
    PolymorphicAllocator(const PolymorphicAllocator<U>& other) noexcept;

    [[nodiscard]] T* Allocate(usize count);
    void Deallocate(T* memory, usize count);

    [[nodiscard]] MemoryResource& Resource() const noexcept;

private:
    template<typename>
    friend class PolymorphicAllocator;

    MemoryResource* m_resource;
};

template<typename T>
PolymorphicAllocator<T>::PolymorphicAllocator(MemoryResource& resource) noexcept
  : m_resource{&resource}
{
}

template<typename T>
template<typename U>
PolymorphicAllocator<T>::PolymorphicAllocator(
    const PolymorphicAllocator<U>& other) noexcept
  : m_resource{&other.Resource()}
{
}

template<typename T>
T* PolymorphicAllocator<T>::Allocate(usize count)
{
    if (count > static_cast<usize>(-1) / sizeof(T))
    {
        panic("Allocator size overflow");
    }

    return static_cast<T*>(
        m_resource->Allocate(count * sizeof(T), alignof(T)));
}

template<typename T>
void PolymorphicAllocator<T>::Deallocate(T* memory, usize count)
{
    if (count > static_cast<usize>(-1) / sizeof(T))
    {
        panic("Allocator size overflow");
    }

    m_resource->Deallocate(memory, count * sizeof(T), alignof(T));
}

template<typename T>
MemoryResource& PolymorphicAllocator<T>::Resource() const noexcept
{
    return *m_resource;
}
