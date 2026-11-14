// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

#define IOP_INTERRUPT_DMA_LOW_BIT 0x100
#define IOP_INTERRUPT_DMA_ENABLE 0x200

typedef int (*iop_interrupt_handler)(void *argument);

int iop_register_interrupt_handler(int interrupt, int mode,
                                   iop_interrupt_handler handler,
                                   void *argument);
int iop_release_interrupt_handler(int interrupt);
int iop_enable_interrupt(int interrupt);
int iop_disable_interrupt(int interrupt, int *state);
int iop_cpu_disable_interrupts();
int iop_cpu_get_interrupt_control();
void iop_cpu_enable_interrupt_control();
// INTRMAN ordinals 17, 18 and 23 suspend interrupts and save state
// through a pointer, restore that state by value, and query context.
int iop_cpu_suspend_interrupts(int *state);
int iop_cpu_resume_interrupts(int state);
int iop_query_interrupt_context();
int iop_query_interrupt_stack(void *stack_pointer);
int iop_catch_nested_interrupt();
int iop_cpu_execute_kernel_mode(void *function, ...);
int iop_cpu_enable_interrupts();
void iop_disable_interrupt_dispatch(int interrupt);
void iop_enable_interrupt_dispatch(int interrupt);
void iop_set_dma2_interrupt_handler_mask(int mask);
void iop_set_new_context_callback(void *callback);
void iop_reset_new_context_callback();
void iop_set_preemption_callback(void *callback);
void iop_reset_preemption_callback();
