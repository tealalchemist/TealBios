/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

#include <iop/hw/cop0_regs.h>
#include <iop/shared/exception_mailbox.h>

.set noreorder
.set nomacro
.set noat

/* Install each vector at its hardware entry address. The vectors save the
 * interrupted state to the mailbox in exception_mailbox.h. */
.section .rodata, "a"
.balign 4
.globl excepman_debug_vector, excepman_debug_vector_end
excepman_debug_vector:
    sw $k0, IOP_DEBUG_SAVED_K0($zero)
    mfc0 $k1, $14
    mfc0 $k0, $13
    sw $k1, IOP_DEBUG_SAVED_EPC($zero)
    sw $k0, IOP_DEBUG_SAVED_CAUSE($zero)
    mfc0 $k1, $12
    mfc0 $k0, $7
    sw $k1, IOP_DEBUG_SAVED_STATUS($zero)
    sw $k0, IOP_DEBUG_SAVED_DCIC($zero)
    lw $k1, IOP_DEBUG_HANDLER($zero)
    mtc0 $zero, $7
    jr $k1
    sll $zero, $zero, 0
excepman_debug_vector_end:

.globl excepman_general_vector, excepman_general_vector_end
excepman_general_vector:
    sw $at, IOP_EXCEPTION_SAVED_AT($zero)
    sw $k0, IOP_EXCEPTION_SAVED_K0($zero)
    mfc0 $k0, $14
    mfc0 $at, $12
    sw $k0, IOP_EXCEPTION_SAVED_EPC($zero)
    sw $at, IOP_EXCEPTION_SAVED_STATUS($zero)
    mfc0 $k0, $13
    sll $zero, $zero, 0
    sw $k0, IOP_EXCEPTION_SAVED_CAUSE($zero)
    andi $k0, $k0, IOP_COP0_CAUSE_EXCEPTION_CODE
    lw $k0, IOP_EXCEPTION_DISPATCH($k0)
    sll $zero, $zero, 0
    jr $k0
    sll $zero, $zero, 0
excepman_general_vector_end:

.section .text, "ax"
.balign 4
.globl excepman_default_handler
.type excepman_default_handler, @object
excepman_default_handler:
    .word 0, 0
1:
    beq $zero, $zero, 1b
    sll $zero, $zero, 0
.size excepman_default_handler, . - excepman_default_handler
