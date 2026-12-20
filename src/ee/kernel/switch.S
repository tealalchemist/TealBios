/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

#include <ee/kernel/thread_layout.h>
#include <ee/kernel/syscall.h>

.set noreorder
.set nomacro
.set noat
.pushsection .kernel_interrupt_stack, "aw", @nobits
.balign 16
    .space 8192
kernel_interrupt_stack_top:
.popsection

.section .text, "ax"
.macro thread_fpu_address dst, scratch
    lui \dst, %hi(kernel_running_thread)
    daddiu \dst, \dst, %lo(kernel_running_thread)
    lw \dst, 0(\dst)
    sll \scratch, \dst, 7
    sll \dst, \dst, 4
    addu \dst, \dst, \scratch
    lui \scratch, %hi(kernel_thread_fpu)
    daddiu \scratch, \scratch, %lo(kernel_thread_fpu)
    addu \dst, \dst, \scratch
.endm

.globl kernel_schedule_syscall
kernel_schedule_syscall:
    or $k0, $sp, $zero
    // A scheduling syscall must fit even on a small application stack.
    // Nested calls already run on the kernel stack and must preserve its frame.
    lui $k1, %hi(kernel_fpu_context_active)
    lw $k1, %lo(kernel_fpu_context_active)($k1)
    bne $k1, $zero, .Lsave_context
    sll $zero, $zero, 0
    lui $sp, %hi(kernel_interrupt_stack_top)
    daddiu $sp, $sp, %lo(kernel_interrupt_stack_top)
    beq $zero, $zero, .Lsave_context
    sll $zero, $zero, 0

.globl kernel_schedule_interrupt
kernel_schedule_interrupt:
    // Ratchet & Clank builds VIF DMA tags in scratchpad while using it
    // for SP. DobieStation traced best_ready_thread overwriting those tags
    // before SPR_FROM copied them. Keep the whole IRQ path on the kernel stack.
    or $k0, $sp, $zero
    lui $sp, %hi(kernel_interrupt_stack_top)
    daddiu $sp, $sp, %lo(kernel_interrupt_stack_top)
    beq $zero, $zero, .Lallocate_context
    or $k1, $zero, $zero
.Lsave_context:
    addiu $k1, $zero, 4
.Lallocate_context:
    addiu $sp, $sp, -(THREAD_CONTEXT_SIZE + 32)
    // Interrupt handlers can call syscalls with an 8-byte-aligned stack.
    // SQ/LQ require 16-byte alignment, so align the frame before saving GPRs.
    srl $sp, $sp, 4
    sll $sp, $sp, 4
    sq $k0, 32 + 29 * 16($sp)
    sq $at, 32 + 1 * 16($sp)
    sq $v0, 32 + 2 * 16($sp)
    sq $v1, 32 + 3 * 16($sp)
    sq $a0, 32 + 4 * 16($sp)
    sq $a1, 32 + 5 * 16($sp)
    sq $a2, 32 + 6 * 16($sp)
    sq $a3, 32 + 7 * 16($sp)
    sq $t0, 32 + 8 * 16($sp)
    sq $t1, 32 + 9 * 16($sp)
    sq $t2, 32 + 10 * 16($sp)
    sq $t3, 32 + 11 * 16($sp)
    sq $t4, 32 + 12 * 16($sp)
    sq $t5, 32 + 13 * 16($sp)
    sq $t6, 32 + 14 * 16($sp)
    sq $t7, 32 + 15 * 16($sp)
    sq $s0, 32 + 16 * 16($sp)
    sq $s1, 32 + 17 * 16($sp)
    sq $s2, 32 + 18 * 16($sp)
    sq $s3, 32 + 19 * 16($sp)
    sq $s4, 32 + 20 * 16($sp)
    sq $s5, 32 + 21 * 16($sp)
    sq $s6, 32 + 22 * 16($sp)
    sq $s7, 32 + 23 * 16($sp)
    sq $t8, 32 + 24 * 16($sp)
    sq $t9, 32 + 25 * 16($sp)
    // Move the entry save into the thread frame before any nested syscall.
    lui $t0, %hi(kernel_entry_k1)
    lq $t0, %lo(kernel_entry_k1)($t0)
    sq $t0, 32 + 27 * 16($sp)
    sq $gp, 32 + 28 * 16($sp)
    sq $fp, 32 + 30 * 16($sp)
    sq $ra, 32 + 31 * 16($sp)
    mfhi $t0
    mflo $t1
    mfhi1 $t2
    mflo1 $t3
    sd $t0, 32 + 512($sp)
    sd $t1, 32 + 520($sp)
    sd $t2, 32 + 528($sp)
    sd $t3, 32 + 536($sp)
    mfsa $t0
    sw $t0, 32 + 544($sp)
    mfc0 $t0, $14
    addu $t0, $t0, $k1
    sw $t0, 32 + 548($sp)
    mfc0 $t0, $12
    sw $t0, 32 + 552($sp)
    lui $t1, %hi(kernel_fpu_context_active)
    daddiu $t1, $t1, %lo(kernel_fpu_context_active)
    lw $t2, 0($t1)
    // GPR zero is never restored. Use its slot to mark nested IRQ syscalls.
    sw $t2, 32($sp)
    bne $t2, $zero, .Lcontext_saved
    addiu $t2, $zero, 1
    sw $t2, 0($t1)
    beq $k1, $zero, .Lcontext_saved
    sll $zero, $zero, 0
    jal .Lsave_fpu
    sll $zero, $zero, 0
.Lcontext_saved:
    beq $k1, $zero, .Ldispatch_interrupt
    sll $zero, $zero, 0
    jal kernel_schedule
    addiu $a0, $sp, 32
    beq $zero, $zero, .Lrestore_context
    sll $zero, $zero, 0
.Ldispatch_interrupt:
    // Nested interrupt-safe syscalls need their own EPC. Keep IRQs masked.
    addiu $t1, $zero, -4
    and $t0, $t0, $t1
    mtc0 $t0, $12
    sync.p
    // The dedicated stack also gives DMA callbacks room for local buffers,
    // such as the 2 KiB buffer used by SpongeBob SquarePants: The Movie.
    jal kernel_dispatch_interrupt
    sll $zero, $zero, 0
    // Stock interrupt handlers can change the interrupted thread's FPU state.
    jal .Lsave_fpu
    sll $zero, $zero, 0
    lw $t0, 32 + 552($sp)
    mtc0 $t0, $12
    sync.p
    jal kernel_reschedule_interrupt
    addiu $a0, $sp, 32
.Lrestore_context:
    or $k0, $v0, $zero
    lw $t0, 0($k0)
    bne $t0, $zero, .Lrestore_integer_context
    sll $zero, $zero, 0
    thread_fpu_address $t1, $t2
    lui $t0, 0x8000
    mtc1 $t0, $f1
    lwc1 $f0, THREAD_ACC_OFFSET($t1)
    adda.s $f0, $f1
    .irp reg,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    lwc1 $f\reg, \reg * 4($t1)
    .endr
    lw $t0, THREAD_FCSR_OFFSET($t1)
    ctc1 $t0, $31
    lui $t0, %hi(kernel_fpu_context_active)
    daddiu $t0, $t0, %lo(kernel_fpu_context_active)
    sw $zero, 0($t0)
.Lrestore_integer_context:
    lw $t0, 548($k0)
    lw $t1, 552($k0)
    mtc0 $t0, $14
    mtc0 $t1, $12
    ld $t0, 512($k0)
    ld $t1, 520($k0)
    ld $t2, 528($k0)
    ld $t3, 536($k0)
    mthi $t0
    mtlo $t1
    mthi1 $t2
    mtlo1 $t3
    lw $t0, 544($k0)
    mtsa $t0
    // Interrupt return restores each full EE GPR, including lanes that
    // ordinary scalar calls need not preserve. The scheduler frame
    // indexes sixteen-byte slots by architectural register number.
    lq $at, 1 * 16($k0)
    lq $v0, 2 * 16($k0)
    lq $v1, 3 * 16($k0)
    lq $a0, 4 * 16($k0)
    lq $a1, 5 * 16($k0)
    lq $a2, 6 * 16($k0)
    lq $a3, 7 * 16($k0)
    lq $t0, 8 * 16($k0)
    lq $t1, 9 * 16($k0)
    lq $t2, 10 * 16($k0)
    lq $t3, 11 * 16($k0)
    lq $t4, 12 * 16($k0)
    lq $t5, 13 * 16($k0)
    lq $t6, 14 * 16($k0)
    lq $t7, 15 * 16($k0)
    lq $s0, 16 * 16($k0)
    lq $s1, 17 * 16($k0)
    lq $s2, 18 * 16($k0)
    lq $s3, 19 * 16($k0)
    lq $s4, 20 * 16($k0)
    lq $s5, 21 * 16($k0)
    lq $s6, 22 * 16($k0)
    lq $s7, 23 * 16($k0)
    lq $t8, 24 * 16($k0)
    lq $t9, 25 * 16($k0)
    lq $k1, 27 * 16($k0)
    lq $gp, 28 * 16($k0)
    lq $fp, 30 * 16($k0)
    lq $ra, 31 * 16($k0)
    lq $sp, 29 * 16($k0)
    sync.p
    eret
    sll $zero, $zero, 0

.Lsave_fpu:
    thread_fpu_address $t1, $t2
    .irp reg,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    swc1 $f\reg, \reg * 4($t1)
    .endr
    cfc1 $t2, $31
    sw $t2, THREAD_FCSR_OFFSET($t1)
    lui $t3, 0x8000
    mtc1 $t3, $f1
    mtc1 $zero, $f0
    madd.s $f0, $f0, $f1
    swc1 $f0, THREAD_ACC_OFFSET($t1)
    lwc1 $f0, 0($t1)
    lwc1 $f1, 4($t1)
    ctc1 $t2, $31
    jr $ra
    sll $zero, $zero, 0

.globl kernel_thread_exit
kernel_thread_exit:
    addiu $v1, $zero, EE_SYSCALL_EXIT_THREAD
    syscall
1:
    beq $zero, $zero, 1b
    sll $zero, $zero, 0

.globl kernel_call_interrupt
kernel_call_interrupt:
    // Jak X's INTC handler returns with $fp pointing at its own code.
    // SCPH-39001's dispatcher does not depend on $fp across that call.
    // Preserve the kernel's nonvolatile registers across foreign callbacks;
    // the interrupted thread's registers are restored by the IRQ epilogue.
    // Callbacks may use SQ/LQ on their stack frame.
    or $t1, $t0, $zero
    or $t0, $sp, $zero
    addiu $sp, $sp, -208
    srl $sp, $sp, 4
    sll $sp, $sp, 4
    sd $t0, 16($sp)
    sq $ra, 32($sp)
    sq $gp, 48($sp)
    .irp reg,0,1,2,3,4,5,6,7
    sq $s\reg, 64 + \reg * 16($sp)
    .endr
    sq $fp, 192($sp)
    or $t9, $a0, $zero
    or $a0, $a1, $zero
    or $gp, $a2, $zero
    or $a1, $a3, $zero
    lui $t2, %hi(kernel_callback_trampoline)
    daddiu $t2, $t2, %lo(kernel_callback_trampoline)
    lw $t2, 0($t2)
    bne $t2, $zero, .Lcall_callback_trampoline
    or $a2, $t1, $zero
    jalr $t9
    sll $zero, $zero, 0
.Lcallback_restore:
    .irp reg,0,1,2,3,4,5,6,7
    lq $s\reg, 64 + \reg * 16($sp)
    .endr
    lq $fp, 192($sp)
    lq $gp, 48($sp)
    lq $ra, 32($sp)
    ld $sp, 16($sp)
    jr $ra
    sll $zero, $zero, 0
.Lcall_callback_trampoline:
    lui $t3, %hi(kernel_callback_frame)
    daddiu $t3, $t3, %lo(kernel_callback_frame)
    lw $t4, 0($t3)
    sw $t4, 0($sp)
    sw $sp, 0($t3)
    mfc0 $t3, $12
    sw $t3, 4($sp)
    or $v1, $t9, $zero
    jalr $t2
    sll $zero, $zero, 0
.globl kernel_resume_callback
kernel_resume_callback:
    lui $t3, %hi(kernel_callback_frame)
    daddiu $t3, $t3, %lo(kernel_callback_frame)
    lw $t4, 0($sp)
    sw $t4, 0($t3)
    lw $t3, 4($sp)
    mtc0 $t3, $12
    sync.p
    beq $zero, $zero, .Lcallback_restore
    sll $zero, $zero, 0

.pushsection .kernel_thread_state, "aw", @nobits
.balign 16
.globl kernel_thread_fpu
kernel_thread_fpu:
    .space THREAD_COUNT * THREAD_FPU_CONTEXT_SIZE
.popsection
kernel_fpu_context_active:
    .word 0
