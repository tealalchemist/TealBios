/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

#include <iop/intrman/syscall.h>

.set noreorder
.set nomacro
.set noat

.section .text, "ax"

.globl iop_cpu_execute_kernel_mode
.type iop_cpu_execute_kernel_mode, @function
iop_cpu_execute_kernel_mode:
    addiu $v0, $zero, IOP_SYSCALL_CALL_KERNEL_MODE
    syscall 0
    jr $ra
    sll $zero, $zero, 0
.size iop_cpu_execute_kernel_mode, . - iop_cpu_execute_kernel_mode
