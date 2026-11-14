/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

#include <iop/hw/cop0_regs.h>
#include <iop/intrman/syscall.h>
#include <iop/shared/exception_mailbox.h>

.set noreorder
.set nomacro
.set noat
.section .text, "ax"

/* EXCEPMAN stores the interrupted AT, EPC and Status before entering here.
 * Save the full scheduler frame on the interrupted stack. C code runs
 * on a separate interrupt stack so a context switch can retain the frame. */
.balign 4
.globl intrman_interrupt
intrman_interrupt:
    .word 0, 0
    beq $zero, $zero, save_context
    sll $zero, $zero, 0

.balign 4
.globl intrman_syscall
intrman_syscall:
    .word 0, 0
    beq $zero, $zero, save_context
    sll $zero, $zero, 0

save_context:
    addiu $sp, $sp, -152
    .irp reg,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,28,30,31
    sw $\reg, (4 * \reg)($sp)
    .endr
    lw $k0, IOP_EXCEPTION_SAVED_AT($zero)
    addiu $k1, $sp, 152
    sw $k0, 4($sp)
    sw $k1, 116($sp)
    mfhi $k0
    mflo $k1
    sw $k0, 128($sp)
    sw $k1, 132($sp)
    lw $k0, IOP_EXCEPTION_SAVED_STATUS($zero)
    lw $k1, IOP_EXCEPTION_SAVED_EPC($zero)
    sw $k0, 136($sp)
    sw $k1, 140($sp)
    addiu $k0, $zero, -2
    sw $k0, 0($sp)

    or $a0, $sp, $zero
    lw $a1, IOP_EXCEPTION_SAVED_CAUSE($zero)
    andi $k0, $a1, IOP_COP0_CAUSE_EXCEPTION_CODE
    bne $k0, $zero, 1f
    sll $zero, $zero, 0
    lui $k0, %hi(intrman_stack)
    addiu $k0, $k0, %lo(intrman_stack)
    subu $k1, $sp, $k0
    sltiu $k1, $k1, 4096
    bne $k1, $zero, 1f
    sll $zero, $zero, 0
    addiu $sp, $k0, 4096
1:
    jal intrman_dispatch
    addiu $sp, $sp, -16

    or $sp, $v0, $zero
    lw $k0, 128($sp)
    lw $k1, 132($sp)
    mthi $k0
    mtlo $k1
    lw $k0, 136($sp)
    lw $k1, 144($sp)
    mtc0 $k0, $12
    lui $k0, 0xbf80
    sw $k1, 0x1078($k0)
    .irp reg,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,28,30,31
    lw $\reg, (4 * \reg)($sp)
    .endr
    lw $k0, 140($sp)
    lw $sp, 116($sp)
    jr $k0
    rfe

/* SCPH-39001 INTRMANP/INTRMANI use these syscall selectors. The
 * wrappers place the selector in v0 and enter the same dispatcher ABI.
 * The return and its delay slot follow the R3000 calling convention. */
.macro syscall_wrapper name, number
.globl \name
\name:
    addiu $v0, $zero, \number
    syscall
    jr $ra
    sll $zero, $zero, 0
.endm

syscall_wrapper intrman_syscall_disable_interrupts, IOP_SYSCALL_DISABLE_INTERRUPTS
syscall_wrapper intrman_syscall_enable_interrupts, IOP_SYSCALL_ENABLE_INTERRUPTS
syscall_wrapper iop_cpu_execute_kernel_mode, IOP_SYSCALL_CALL_KERNEL_MODE
syscall_wrapper intrman_syscall_suspend_interrupts, IOP_SYSCALL_SUSPEND_INTERRUPTS
syscall_wrapper intrman_syscall_resume_interrupts, IOP_SYSCALL_RESUME_INTERRUPTS
