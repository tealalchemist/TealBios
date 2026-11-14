/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

.set noreorder
.set nomacro
.set noat

.section .text, "ax"

.globl iop_flush_instruction_cache
.type iop_flush_instruction_cache, @function
iop_flush_instruction_cache:
    mfc0 $t0, $12
    lui $t1, %hi(.Lflush_uncached)
    addiu $t1, $t1, %lo(.Lflush_uncached)
    lui $t2, 0xa000
    or $t1, $t1, $t2
    jr $t1
    sll $zero, $zero, 0
.Lflush_uncached:
    mtc0 $zero, $12
    sll $zero, $zero, 0
    sll $zero, $zero, 0
    lui $t1, 0xfffe
    lw $t2, 0x0130($t1)
    sll $zero, $zero, 0
    addiu $t3, $zero, 0x0c04
    sw $t3, 0x0130($t1)
    lui $t3, 1
    mtc0 $t3, $12
    sll $zero, $zero, 0
    sll $zero, $zero, 0
    or $t4, $zero, $zero
    addiu $t5, $zero, 0x1000
.Lflush_instruction_loop:
    sw $zero, 0x00($t4)
    sw $zero, 0x10($t4)
    sw $zero, 0x20($t4)
    sw $zero, 0x30($t4)
    sw $zero, 0x40($t4)
    sw $zero, 0x50($t4)
    sw $zero, 0x60($t4)
    sw $zero, 0x70($t4)
    addiu $t4, $t4, 0x80
    bne $t4, $t5, .Lflush_instruction_loop
    sll $zero, $zero, 0
    mtc0 $zero, $12
    sll $zero, $zero, 0
    sw $t2, 0x0130($t1)
    sll $zero, $zero, 0
    mtc0 $t0, $12
    sll $zero, $zero, 0
    jr $ra
    sll $zero, $zero, 0
.size iop_flush_instruction_cache, . - iop_flush_instruction_cache

.globl iop_flush_data_cache
.type iop_flush_data_cache, @function
iop_flush_data_cache:
    j iop_flush_instruction_cache
    sll $zero, $zero, 0
.size iop_flush_data_cache, . - iop_flush_data_cache

.globl loadcore_suspend_interrupts
.type loadcore_suspend_interrupts, @function
loadcore_suspend_interrupts:
    mfc0 $v0, $12
    addiu $v1, $zero, -2
    and $v1, $v0, $v1
    mtc0 $v1, $12
    sll $zero, $zero, 0
    sll $zero, $zero, 0
    jr $ra
    sll $zero, $zero, 0
.size loadcore_suspend_interrupts, . - loadcore_suspend_interrupts

.globl loadcore_restore_interrupts
.type loadcore_restore_interrupts, @function
loadcore_restore_interrupts:
    mtc0 $a0, $12
    sll $zero, $zero, 0
    sll $zero, $zero, 0
    jr $ra
    sll $zero, $zero, 0
.size loadcore_restore_interrupts, . - loadcore_restore_interrupts

.globl loadcore_get_global_pointer
.type loadcore_get_global_pointer, @function
loadcore_get_global_pointer:
    jr $ra
    or $v0, $gp, $zero
.size loadcore_get_global_pointer, . - loadcore_get_global_pointer

.globl loadcore_get_stack_pointer
.type loadcore_get_stack_pointer, @function
loadcore_get_stack_pointer:
    jr $ra
    or $v0, $sp, $zero
.size loadcore_get_stack_pointer, . - loadcore_get_stack_pointer

.globl loadcore_get_callback_start
.type loadcore_get_callback_start, @function
loadcore_get_callback_start:
    jr $ra
    lw $v0, 0x3f0($zero)
.size loadcore_get_callback_start, . - loadcore_get_callback_start

.globl loadcore_get_callback_cursor
.type loadcore_get_callback_cursor, @function
loadcore_get_callback_cursor:
    jr $ra
    lw $v0, 0x3f4($zero)
.size loadcore_get_callback_cursor, . - loadcore_get_callback_cursor

.globl loadcore_set_callback_start
.type loadcore_set_callback_start, @function
loadcore_set_callback_start:
    jr $ra
    sw $a0, 0x3f0($zero)
.size loadcore_set_callback_start, . - loadcore_set_callback_start

.globl loadcore_set_callback_cursor
.type loadcore_set_callback_cursor, @function
loadcore_set_callback_cursor:
    jr $ra
    sw $a0, 0x3f4($zero)
.size loadcore_set_callback_cursor, . - loadcore_set_callback_cursor

.globl loadcore_call_module_entry
.type loadcore_call_module_entry, @function
loadcore_call_module_entry:
    addiu $sp, $sp, -16
    sw $ra, 12($sp)
    sw $gp, 8($sp)
    or $t0, $a0, $zero
    or $gp, $a1, $zero
    or $a0, $zero, $zero
    or $a1, $zero, $zero
    jalr $t0
    or $a3, $zero, $zero
    lw $gp, 8($sp)
    lw $ra, 12($sp)
    jr $ra
    addiu $sp, $sp, 16
.size loadcore_call_module_entry, . - loadcore_call_module_entry

.globl loadcore_call_callback
.type loadcore_call_callback, @function
loadcore_call_callback:
    or $t0, $a0, $zero
    or $gp, $a1, $zero
    or $a0, $a2, $zero
    jr $t0
    or $a1, $a3, $zero
.size loadcore_call_callback, . - loadcore_call_callback
