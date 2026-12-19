// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

EXTERN_C_BEGIN

typedef void (*ee_thread_entry)(void*);

s32 ee_kernel_create_thread(ee_thread_entry entry, void *stack,
                            u32 stack_size, u32 priority);
s32 ee_kernel_start_thread(s32 id, void *argument);
s32 ee_kernel_terminate_thread(s32 id);
s32 ee_kernel_delete_thread(s32 id);
s32 ee_kernel_get_thread_id();
s32 ee_kernel_create_semaphore(u32 initial_count, u32 maximum_count);
s32 ee_kernel_delete_semaphore(s32 id);
s32 ee_kernel_signal_semaphore(s32 id);
s32 ee_kernel_wait_semaphore(s32 id);

void ee_kernel_print(const char *message);
s32 ee_kernel_exec(void *entry, void *global_pointer,
                   s32 argument_count, char **arguments);
s32 ee_kernel_load_exec(const char *path, s32 argument_count,
                        char **arguments);
// The system configuration word (SetOsdConfigParam/GetOsdConfigParam).
u32 ee_kernel_get_osd_config();
void ee_kernel_set_osd_config(u32 config);
// The second configuration area: size bytes at offset, within 128 bytes.
void ee_kernel_get_osd_config2(void *buffer, u32 size, u32 offset);
void ee_kernel_set_osd_config2(const void *buffer, u32 size, u32 offset);

EXTERN_C_END
