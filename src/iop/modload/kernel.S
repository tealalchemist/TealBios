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

.globl modload_call_entry
.type modload_call_entry, @function
modload_call_entry:
    lw $t1, 16($sp)
    addiu $sp, $sp, -24
    sw $ra, 20($sp)
    sw $gp, 16($sp)
    or $t0, $a0, $zero
    or $gp, $a1, $zero
    or $a0, $a2, $zero
    or $a1, $a3, $zero
    or $a2, $zero, $zero
    jalr $t0
    or $a3, $t1, $zero
    lw $gp, 16($sp)
    lw $ra, 20($sp)
    jr $ra
    addiu $sp, $sp, 24
.size modload_call_entry, . - modload_call_entry
