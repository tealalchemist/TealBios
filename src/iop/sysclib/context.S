/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

.set noreorder
.set nomacro
.set noat

.section .text
.globl sysclib_setjmp
.type sysclib_setjmp, @function
sysclib_setjmp:
    sw $ra, 0($a0)
    sw $gp, 4($a0)
    sw $sp, 8($a0)
    sw $fp, 12($a0)
    sw $s0, 16($a0)
    sw $s1, 20($a0)
    sw $s2, 24($a0)
    sw $s3, 28($a0)
    sw $s4, 32($a0)
    sw $s5, 36($a0)
    sw $s6, 40($a0)
    sw $s7, 44($a0)
    jr $ra
    or $v0, $zero, $zero
.size sysclib_setjmp, . - sysclib_setjmp

.globl sysclib_longjmp
.type sysclib_longjmp, @function
sysclib_longjmp:
    lw $ra, 0($a0)
    lw $gp, 4($a0)
    lw $sp, 8($a0)
    lw $fp, 12($a0)
    lw $s0, 16($a0)
    lw $s1, 20($a0)
    lw $s2, 24($a0)
    lw $s3, 28($a0)
    lw $s4, 32($a0)
    lw $s5, 36($a0)
    lw $s6, 40($a0)
    lw $s7, 44($a0)
    jr $ra
    or $v0, $a1, $zero
.size sysclib_longjmp, . - sysclib_longjmp
