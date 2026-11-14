/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

.set noreorder
.set nomacro
.set noat

.section .text.start, "ax"
.globl _start
.ent _start
_start:
    mtc0 $zero, $12
    sll $zero, $zero, 0

    addiu $v0, $zero, 2
    slt $at, $v0, $a0
    bne $at, $zero, 1f
    sll $zero, $zero, 0
    or $a0, $v0, $zero
1:
    sll $sp, $a0, 20
    addiu $sp, $sp, -64
    jal iopboot_main
    sll $zero, $zero, 0

2:
    lui $v0, 0x8000
    addiu $v1, $zero, 2
    sb $v1, 0($v0)
    beq $zero, $zero, 2b
    sll $zero, $zero, 0
.end _start
