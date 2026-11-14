// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>
#include <iop/intrman/interrupt_context.h>

enum
{
    THREAD_PRIORITY_IDLE = 127,
    THREAD_PRIORITY_COUNT = 128,
    THREAD_CONTEXT_RESERVATION = 0xb8,
};

struct list_node
{
    struct list_node *next;
    struct list_node *previous;
};

struct object_tag
{
    struct object_tag *next;
    int id;
    u16 type;
};

struct thread
{
    struct object_tag tag;
    struct list_node queue;
    u8 status;
    u8 reserved0;
    u16 priority;
    struct register_context *registers;
    u32 reserved1[2];
    u16 wait_type;
    u16 wakeup_count;
    void *wait_object;
    struct list_node all_threads;
    u32 event_bits;
    u16 event_mode;
    u16 initial_priority;
    void (*entry)(void *argument);
    void *stack;
    u32 stack_size;
    void *global_pointer;
    u32 attributes;
    u32 option;
};

struct threadman_state
{
    struct thread *current;
    struct thread *next;
    struct list_node ready;
    struct list_node all_threads;
    struct list_node dormant;
    struct list_node pending_delete;
    struct list_node alarms;
    struct thread *idle;
    void *heap;
    int system_status_flag;
    int timer;
    u32 time_high;
    u32 last_counter;
};

extern struct threadman_state threadman;

int threadman_initialize();
