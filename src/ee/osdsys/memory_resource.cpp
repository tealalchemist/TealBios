// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/memory_resource.hpp>

static constexpr bool IsPowerOfTwo(usize value)
{
    return value != 0 && (value & (value - 1)) == 0;
}

static constexpr usize AlignUp(usize value, usize alignment)
{
    return (value + alignment - 1) & ~(alignment - 1);
}

static constexpr usize AlignDown(usize value, usize alignment)
{
    return value & ~(alignment - 1);
}

void* MemoryResource::Allocate(usize size, usize alignment)
{
    if (!IsPowerOfTwo(alignment))
    {
        panic("Allocation alignment must be a power of two");
    }

    void* memory = DoAllocate(size, alignment);

    if (memory == nullptr)
    {
        panic("Memory resource exhausted");
    }

    return memory;
}

void MemoryResource::Deallocate(void* memory, usize size, usize alignment)
{
    if (memory == nullptr)
    {
        return;
    }

    if (!IsPowerOfTwo(alignment))
    {
        panic("Deallocation alignment must be a power of two");
    }

    DoDeallocate(memory, size, alignment);
}

FreeListMemoryResource::FreeListMemoryResource(void* memory, usize size)
  : m_freeBlocks{nullptr}
  , m_capacity{0}
  , m_available{0}
{
    const usize begin = reinterpret_cast<usize>(memory);
    const usize alignedBegin = AlignUp(begin, alignof(FreeBlock));

    if (alignedBegin < begin || size < alignedBegin - begin)
    {
        panic("Memory resource buffer is too small");
    }

    const usize adjustment = alignedBegin - begin;
    const usize alignedSize = AlignDown(size - adjustment, alignof(FreeBlock));

    if (alignedSize < sizeof(FreeBlock))
    {
        panic("Memory resource buffer is too small");
    }

    m_freeBlocks = reinterpret_cast<FreeBlock*>(alignedBegin);
    m_freeBlocks->size = alignedSize;
    m_freeBlocks->next = nullptr;
    m_capacity = alignedSize;
    m_available = alignedSize;
}

usize FreeListMemoryResource::Capacity() const noexcept
{
    return m_capacity;
}

usize FreeListMemoryResource::Available() const noexcept
{
    return m_available;
}

void* FreeListMemoryResource::DoAllocate(usize size, usize alignment)
{
    if (size == 0)
    {
        size = 1;
    }

    FreeBlock* previous = nullptr;
    FreeBlock* block = m_freeBlocks;

    while (block != nullptr)
    {
        const usize blockAddress = reinterpret_cast<usize>(block);
        const usize headerAddress = AlignUp(
            blockAddress + sizeof(AllocationHeader), alignment)
            - sizeof(AllocationHeader);
        const usize memoryAddress = headerAddress + sizeof(AllocationHeader);

        if (memoryAddress < blockAddress || size > static_cast<usize>(-1) - memoryAddress)
        {
            return nullptr;
        }

        const usize requestedEnd = memoryAddress + size;
        const usize allocationEnd = AlignUp(requestedEnd, alignof(FreeBlock));

        if (allocationEnd < requestedEnd)
        {
            return nullptr;
        }

        const usize usedSize = allocationEnd - blockAddress;

        if (usedSize <= block->size)
        {
            usize consumedSize = usedSize;
            const usize remainingSize = block->size - usedSize;

            if (remainingSize >= sizeof(FreeBlock))
            {
                auto* remaining = reinterpret_cast<FreeBlock*>(allocationEnd);
                remaining->size = remainingSize;
                remaining->next = block->next;

                if (previous != nullptr)
                {
                    previous->next = remaining;
                }
                else
                {
                    m_freeBlocks = remaining;
                }
            }
            else
            {
                consumedSize = block->size;

                if (previous != nullptr)
                {
                    previous->next = block->next;
                }
                else
                {
                    m_freeBlocks = block->next;
                }
            }

            auto* header = reinterpret_cast<AllocationHeader*>(headerAddress);
            header->offset = memoryAddress - blockAddress;
            header->size = consumedSize;
            m_available -= consumedSize;
            return reinterpret_cast<void*>(memoryAddress);
        }

        previous = block;
        block = block->next;
    }

    return nullptr;
}

void FreeListMemoryResource::DoDeallocate(void* memory, usize, usize)
{
    const usize memoryAddress = reinterpret_cast<usize>(memory);
    auto* header = reinterpret_cast<AllocationHeader*>(
        memoryAddress - sizeof(AllocationHeader));
    auto* block = reinterpret_cast<FreeBlock*>(memoryAddress - header->offset);
    block->size = header->size;
    block->next = nullptr;
    m_available += block->size;
    InsertFreeBlock(block);
}

void FreeListMemoryResource::InsertFreeBlock(FreeBlock* block)
{
    FreeBlock* previous = nullptr;
    FreeBlock* current = m_freeBlocks;

    while (current != nullptr && reinterpret_cast<usize>(current) < reinterpret_cast<usize>(block))
    {
        previous = current;
        current = current->next;
    }

    block->next = current;

    if (previous != nullptr)
    {
        previous->next = block;
    }
    else
    {
        m_freeBlocks = block;
    }

    if (current != nullptr && reinterpret_cast<usize>(block) + block->size == reinterpret_cast<usize>(current))
    {
        block->size += current->size;
        block->next = current->next;
    }

    if (previous != nullptr && reinterpret_cast<usize>(previous) + previous->size == reinterpret_cast<usize>(block))
    {
        previous->size += block->size;
        previous->next = block->next;
    }
}
