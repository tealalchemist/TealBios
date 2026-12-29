/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

// EENULL is the EE idle thread: the kernel runs its first instruction, an
// endless loop, when no other thread is ready. The second entry, at
// EE_NULL_CALLBACK_OFFSET, runs a kernel callback (its address in $v1) on its
// own stack and returns to the kernel through syscall -5.

#include <ee/eenull/eenull.h>
#include <ee/kernel/syscall.h>

.set noreorder
.set nomacro

.section .text.start, "ax"
.globl _start
_start:
    // Street Fighter Alpha Anthology adds the word at 0x80000 to
    // its overlay entry point. Stock EENULL starts with a zero word.
    sll $zero, $zero, 0
.Lidle:
    beq $zero, $zero, .Lidle
    sll $zero, $zero, 0

.org EE_NULL_CALLBACK_OFFSET
    lui $sp, (EE_NULL_CALLBACK_STACK) >> 16
    ori $sp, $sp, (EE_NULL_CALLBACK_STACK) & 0xffff
    jalr $v1
    sll $zero, $zero, 0
    addiu $v1, $zero, -EE_SYSCALL_CALLBACK_RETURN
    syscall
    sll $zero, $zero, 0

.org EE_NULL_SIZE
