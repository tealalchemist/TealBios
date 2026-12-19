// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/types.h>
#include <ee/kernel/syscall.h>
#include <ee/shared/kernel.h>
#include <ee/shared/syscall.h>

void ee_kernel_print(const char *message)
{
    (void)ee_syscall1(EE_SYSCALL_PRINT, (uptr)message);
}

s32 ee_kernel_load_exec(const char *path, s32 argument_count, char **arguments)
{
    return ee_syscall3(EE_SYSCALL_LOAD_EXEC, (uptr)path, (uptr)argument_count, (uptr)arguments);
}

u32 ee_kernel_get_osd_config()
{
    u32 config = 0;
    (void)ee_syscall1(EE_SYSCALL_GET_OSD_CONFIG, (uptr)&config);
    return config;
}

void ee_kernel_set_osd_config(u32 config)
{
    (void)ee_syscall1(EE_SYSCALL_SET_OSD_CONFIG, (uptr)&config);
}

void ee_kernel_get_osd_config2(void *buffer, u32 size, u32 offset)
{
    (void)ee_syscall3(EE_SYSCALL_GET_OSD_CONFIG2, (uptr)buffer, (uptr)size, (uptr)offset);
}

void ee_kernel_set_osd_config2(const void *buffer, u32 size, u32 offset)
{
    (void)ee_syscall3(EE_SYSCALL_SET_OSD_CONFIG2, (uptr)buffer, (uptr)size, (uptr)offset);
}

s32 ee_kernel_exec(void *entry, void *global_pointer, s32 argument_count, char **arguments)
{
    return ee_syscall4(EE_SYSCALL_EXEC, (uptr)entry, (uptr)global_pointer, (uptr)argument_count, (uptr)arguments);
}

s32 ee_kernel_create_thread(ee_thread_entry entry, void *stack,
                            u32 stack_size, u32 priority)
{
    // The kernel descriptor uses 32-bit addresses even with the EE compiler ABI.
    const struct
    {
        u32 status;
        u32 entry;
        u32 stack;
        u32 stack_size;
        u32 gp;
        u32 initial_priority;
        u32 current_priority;
        u32 attributes;
        u32 option;
    } parameters =
    {
        .entry = (u32)(uptr)entry,
        .stack = (u32)(uptr)stack,
        .stack_size = stack_size,
        .initial_priority = priority,
    };

    return ee_syscall2(EE_SYSCALL_CREATE_THREAD, (uptr)&parameters, 0);
}

s32 ee_kernel_start_thread(s32 id, void *argument)
{
    return ee_syscall2(EE_SYSCALL_START_THREAD, (uptr)id, (uptr)argument);
}

s32 ee_kernel_terminate_thread(s32 id)
{
    return ee_syscall2(EE_SYSCALL_TERMINATE_THREAD, (uptr)id, 0);
}

s32 ee_kernel_delete_thread(s32 id)
{
    return ee_syscall2(EE_SYSCALL_DELETE_THREAD, (uptr)id, 0);
}

s32 ee_kernel_get_thread_id()
{
    return ee_syscall2(EE_SYSCALL_GET_THREAD_ID, 0, 0);
}

s32 ee_kernel_create_semaphore(u32 initial_count, u32 maximum_count)
{
    const u32 parameters[6] = { 0, maximum_count, initial_count, 0, 0, 0 };
    return ee_syscall2(EE_SYSCALL_CREATE_SEMAPHORE, (uptr)parameters, 0);
}

s32 ee_kernel_delete_semaphore(s32 id)
{
    return ee_syscall2(EE_SYSCALL_DELETE_SEMAPHORE, (uptr)id, 0);
}

s32 ee_kernel_signal_semaphore(s32 id)
{
    return ee_syscall2(EE_SYSCALL_SIGNAL_SEMAPHORE, (uptr)id, 0);
}

s32 ee_kernel_wait_semaphore(s32 id)
{
    return ee_syscall2(EE_SYSCALL_WAIT_SEMAPHORE, (uptr)id, 0);
}
