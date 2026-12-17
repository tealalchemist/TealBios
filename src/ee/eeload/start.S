/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

#include <ee/kernel/syscall.h>

.set noreorder
.set nomacro
.section .text.start, "ax"
.globl _start
_start:
    .word 0, 0
    lui $t0, %hi(__bss_start)
    daddiu $t0, $t0, %lo(__bss_start)
    lui $t1, %hi(__bss_end)
    daddiu $t1, $t1, %lo(__bss_end)
1:
    beq $t0, $t1, 2f
    sll $zero, $zero, 0
    sq $zero, 0($t0)
    beq $zero, $zero, 1b
    addiu $t0, $t0, 16
2:
    lui $gp, %hi(_gp)
    daddiu $gp, $gp, %lo(_gp)
    or $a0, $gp, $zero
    lui $a1, %hi(__stack_bottom)
    daddiu $a1, $a1, %lo(__stack_bottom)
    addiu $a2, $zero, 0x2000
    lui $a3, %hi(__arguments)
    daddiu $a3, $a3, %lo(__arguments)
    lui $t0, %hi(3f)
    daddiu $t0, $t0, %lo(3f)
    addiu $v1, $zero, EE_SYSCALL_SETUP_THREAD
    syscall
    or $sp, $v0, $zero
    lui $a0, %hi(__heap_start)
    daddiu $a0, $a0, %lo(__heap_start)
    addiu $a1, $zero, 0x2000
    addiu $v1, $zero, EE_SYSCALL_SETUP_HEAP
    syscall
    ei
    sync.p
    lui $a1, %hi(__arguments)
    daddiu $a1, $a1, %lo(__arguments)
    lw $a0, 0($a1)
    // PCSX2 finds EELOAD's main routine by decoding the JAL at 0x0008209c.
    .org 0x9c, 0
    jal eeload_main
    addiu $a1, $a1, 4
3:
    beq $zero, $zero, 3b
    sll $zero, $zero, 0
