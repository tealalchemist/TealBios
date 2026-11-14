// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

struct iop_thread_parameters
{
    u32 attributes;
    u32 option;
    void (*entry)(void *argument);
    u32 stack_size;
    u32 priority;
};

enum
{
    IOP_THREAD_ASSEMBLY = 0x01000000,
    IOP_THREAD_C = 0x02000000,
    IOP_THREAD_USER_MODE = 0x00000008,
    IOP_THREAD_NO_FILL_STACK = 0x00100000,
    IOP_THREAD_CLEAR_STACK = 0x00200000,
    IOP_THREAD_SELF = 0,
    IOP_THREAD_RUNNING = 0x01,
    IOP_THREAD_READY = 0x02,
    IOP_THREAD_WAITING = 0x04,
    IOP_THREAD_SUSPENDED = 0x08,
    IOP_THREAD_WAITING_SUSPENDED = 0x0c,
    IOP_THREAD_DORMANT = 0x10,
};

// Attributes shared by the wait objects. Waiters queue by thread priority
// rather than in arrival order; pools take their memory from the top of RAM.
enum
{
    IOP_ATTRIBUTE_WAIT_PRIORITY = 0x001,
    IOP_POOL_MEMORY_HIGH = 0x200,
};

// Priorities run from highest to lowest; the idle thread sits below them.
enum
{
    IOP_THREAD_PRIORITY_HIGHEST = 1,
    IOP_THREAD_PRIORITY_LOWEST = 126,
    IOP_THREAD_STACK_MINIMUM = 0x130,
};

struct iop_system_clock
{
    u32 low;
    u32 high;
};

struct iop_thread_status
{
    u32 attributes;
    u32 option;
    int status;
    void *entry;
    void *stack;
    int stack_size;
    void *global_pointer;
    int initial_priority;
    int current_priority;
    int wait_type;
    int wait_id;
    int wakeup_count;
    s32 *register_context;
    u32 reserved[4];
};

void *iop_get_threadman_data();
int iop_create_thread(struct iop_thread_parameters *parameters);
int iop_delete_thread(int thread_id);
int iop_start_thread(int thread_id, void *argument);
int iop_start_thread_args(int thread_id, int argument_size, void *arguments);
int iop_exit_thread();
int iop_exit_delete_thread();
int iop_terminate_thread(int thread_id);
int iop_terminate_thread_interrupt(int thread_id);
int iop_disable_thread_dispatch();
int iop_enable_thread_dispatch();
int iop_get_thread_id();
int iop_delay_thread(int microseconds);
int iop_change_thread_priority(int thread_id, int priority);
int iop_change_thread_priority_interrupt(int thread_id, int priority);
int iop_rotate_thread_ready_queue(int priority);
int iop_rotate_thread_ready_queue_interrupt(int priority);
int iop_release_wait_thread(int thread_id);
int iop_release_wait_thread_interrupt(int thread_id);
int iop_check_thread_stack();
int iop_reference_thread_status(int thread_id,
                                struct iop_thread_status *status);
int iop_reference_thread_status_interrupt(int thread_id,
                                          struct iop_thread_status *status);
int iop_sleep_thread();
int iop_wakeup_thread(int thread_id);
int iop_wakeup_thread_interrupt(int thread_id);
int iop_cancel_wakeup_thread(int thread_id);
int iop_cancel_wakeup_thread_interrupt(int thread_id);
int iop_suspend_thread(int thread_id);
int iop_suspend_thread_interrupt(int thread_id);
int iop_resume_thread(int thread_id);
int iop_resume_thread_interrupt(int thread_id);
int iop_get_system_time(struct iop_system_clock *clock);
int iop_set_alarm(struct iop_system_clock *clock,
                  u32 (*callback)(void *argument), void *argument);
int iop_set_alarm_interrupt(struct iop_system_clock *clock,
                            u32 (*callback)(void *argument), void *argument);
int iop_cancel_alarm(u32 (*callback)(void *argument), void *argument);
int iop_cancel_alarm_interrupt(u32 (*callback)(void *argument),
                               void *argument);
void iop_microseconds_to_system_clock(u32 microseconds,
                                      struct iop_system_clock *clock);
void iop_system_clock_to_microseconds(struct iop_system_clock *clock,
                                      u32 *seconds, u32 *microseconds);
int iop_get_system_status_flag();
