// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <ee/shared/kernel.h>

class MemoryResource;

class Thread
{
public:
    explicit Thread(MemoryResource& resource);
    ~Thread();

    Thread(const Thread&) = delete;
    Thread& operator=(const Thread&) = delete;

    [[nodiscard]] bool Start(ee_thread_entry entry, void* argument,
                             u32 priority, u32 stack_size);
    bool IsJoinable() const;
    void Join();

private:
    static void Run(void* argument);
    void Release();

    MemoryResource& m_resource;
    void* m_stack{};
    u32 m_stack_size{};
    ee_thread_entry m_entry{};
    void* m_argument{};
    s32 m_thread_id{ -1 };
    s32 m_completion{ -1 };
};
