/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

// PS2LOGO starts the disc program. The original shows the PlayStation 2 logo
// first; this one takes the program path from argv[1] and runs it with the
// remaining arguments through LoadExecPS2. Without a path, or if that returns,
// it calls Exit.

#include <ee/kernel/syscall.h>

.set noreorder
.set nomacro

.section .text.start, "ax", @progbits
.word 0, 0
.globl _start
.type _start, @function
_start:
    or $a0, $zero, $zero
    addiu $a1, $zero, -1
    addiu $a2, $zero, 0x2000
    lui $a3, %hi(arguments)
    daddiu $a3, $a3, %lo(arguments)
    lui $t0, %hi(return_to_browser)
    daddiu $t0, $t0, %lo(return_to_browser)
    addiu $v1, $zero, EE_SYSCALL_SETUP_THREAD
    syscall
    or $sp, $v0, $zero

    // SetupThread fills argc and argv. argv[1] is the game path.
    lui $t0, %hi(arguments)
    daddiu $t0, $t0, %lo(arguments)
    lw $a1, 0($t0)
    slti $t1, $a1, 2
    bne $t1, $zero, return_to_browser
    sll $zero, $zero, 0
    lw $a0, 8($t0)
    beq $a0, $zero, return_to_browser
    sll $zero, $zero, 0
    lbu $t1, 0($a0)
    beq $t1, $zero, return_to_browser
    sll $zero, $zero, 0

    addiu $a1, $a1, -2
    addiu $a2, $t0, 12
    addiu $v1, $zero, EE_SYSCALL_LOAD_EXEC
    syscall
    sll $zero, $zero, 0

return_to_browser:
    addiu $v1, $zero, EE_SYSCALL_EXIT
    syscall
1:
    beq $zero, $zero, 1b
    sll $zero, $zero, 0
.size _start, . - _start

.section .bss, "aw", @nobits
.balign 16
arguments:
    // SetupThread stores argc, 16 argv pointers, and up to 1024 bytes of text.
    .space (1 + 16) * 4 + 1024
