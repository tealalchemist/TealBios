// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/thread.hpp>

#include <ee/osdsys/memory_resource.hpp>
#include <common/log.h>
#include <ee/kernel/syscall.h>

static constexpr usize stack_alignment = 16;
static constexpr u32 minimum_stack_size = 1024;

Thread::Thread(MemoryResource& resource)
    : m_resource{ resource }
{
}

Thread::~Thread()
{
    if (IsJoinable())
    {
        panic("Thread destroyed before Join");
    }
}

bool Thread::Start(ee_thread_entry entry, void* argument,
                   u32 priority, u32 stack_size)
{
    const bool priority_valid = priority != 0 && priority < EE_THREAD_PRIORITY_COUNT;
    const bool stack_valid = stack_size >= minimum_stack_size && stack_size <= 0x7fffffffu;

    if (IsJoinable() || entry == nullptr || !priority_valid || !stack_valid)
    {
        return false;
    }

    m_completion = ee_kernel_create_semaphore(0, 1);

    if (m_completion < 0)
    {
        log_error("Failed to create thread completion semaphore (%d)", m_completion);
        return false;
    }

    m_stack = m_resource.Allocate(stack_size, stack_alignment);
    m_stack_size = stack_size;
    m_entry = entry;
    m_argument = argument;
    m_thread_id = ee_kernel_create_thread(Run, m_stack, m_stack_size, priority);

    if (m_thread_id < 0)
    {
        log_error("Failed to create thread (%d)", m_thread_id);
        Release();
        return false;
    }

    const s32 result = ee_kernel_start_thread(m_thread_id, this);

    if (result < 0)
    {
        log_error("Failed to start thread %d (%d)", m_thread_id, result);
        Release();
        return false;
    }

    return true;
}

bool Thread::IsJoinable() const
{
    return m_thread_id >= 0;
}

void Thread::Join()
{
    if (!IsJoinable() || ee_kernel_get_thread_id() == m_thread_id)
    {
        panic("Invalid thread join");
    }

    if (ee_kernel_wait_semaphore(m_completion) < 0)
    {
        panic("Failed to wait for thread completion");
    }

    // A higher-priority joiner can wake before the entry trampoline returns.
    // The callback has completed, so it is safe to stop the trampoline here.
    ee_kernel_terminate_thread(m_thread_id);
    Release();
}

void Thread::Run(void* argument)
{
    Thread& thread = *static_cast<Thread*>(argument);
    thread.m_entry(thread.m_argument);

    if (ee_kernel_signal_semaphore(thread.m_completion) < 0)
    {
        panic("Failed to signal thread completion");
    }
}

void Thread::Release()
{
    if (IsJoinable() && ee_kernel_delete_thread(m_thread_id) < 0)
    {
        panic("Failed to delete thread");
    }

    if (ee_kernel_delete_semaphore(m_completion) < 0)
    {
        panic("Failed to delete thread completion semaphore");
    }

    m_resource.Deallocate(m_stack, m_stack_size, stack_alignment);
    m_thread_id = -1;
    m_completion = -1;
}
