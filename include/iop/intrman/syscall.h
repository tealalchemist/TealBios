// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// IOP syscall selectors, passed in $v0 and handled by INTRMAN. They are
// defines rather than an enum so assembly wrappers can use them.

// Clears the interrupt enable bits and returns their previous state.
#define IOP_SYSCALL_DISABLE_INTERRUPTS 4
#define IOP_SYSCALL_ENABLE_INTERRUPTS 8

// Calls the function in $a0 in kernel mode with $a1 to $a3 as arguments.
#define IOP_SYSCALL_CALL_KERNEL_MODE 12

// Returns the interrupt state and disables interrupts; resume restores the
// state that suspend returned.
#define IOP_SYSCALL_SUSPEND_INTERRUPTS 16
#define IOP_SYSCALL_RESUME_INTERRUPTS 20

// Hands the interrupted context to the scheduler THREADMAN registered.
#define IOP_SYSCALL_SCHEDULE 32
