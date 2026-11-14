/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

.section .text.start, "ax", @progbits
#include <ee/kernel/syscall.h>

.set noreorder
.set nomacro
.globl _start
.type _start, @function
.ent _start
.word 0
.word 0
_start:
    or $a0, $zero, $zero
    addiu $a1, $zero, -1
    lui $a2, 0x10
    lui $a3, %hi(osdsys_thread_args)
    addiu $a3, $a3, %lo(osdsys_thread_args)
    lui $t0, %hi(1f)
    addiu $t0, $t0, %lo(1f)
    addiu $v1, $zero, EE_SYSCALL_SETUP_THREAD
    syscall
    or $sp, $v0, $zero
    jal osdsys_main
     sll $zero, $zero, 0
1:
    beq $zero, $zero, 1b
     sll $zero, $zero, 0
.end _start
.size _start, . - _start

.section .bss, "aw", @nobits
.balign 16
.globl osdsys_thread_args
osdsys_thread_args:
    .space 128
