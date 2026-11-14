/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

.set noreorder
.set nomacro
.set noat

.section .text.iop_entry, "ax"

.globl _start
.type _start, @function
_start:
    mtc0 $zero, $12
    lw $v0, 0($a0)
    sll $zero, $zero, 0
    sll $sp, $v0, 20
    addiu $sp, $sp, -64
    or $fp, $sp, $zero
    lui $gp, %hi(_gp)
    j loadcore_main
    addiu $gp, $gp, %lo(_gp)
.size _start, . - _start
