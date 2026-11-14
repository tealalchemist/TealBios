/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

#include <iop/hw/cache_regs.h>
#include <iop/hw/config.h>
#include <iop/hw/cop0_regs.h>
#include <iop/hw/dmac_regs.h>

.set noreorder
.set nomacro
.set noat

.section .text, "ax"
.balign 4
.globl udnl_reset_processor_state
.type udnl_reset_processor_state, @function
udnl_reset_processor_state:
    mfc0 $t0, $12
    lui $t1, %hi(1f)
    addiu $t1, $t1, %lo(1f)
    lui $t2, 0xa000
    or $t1, $t1, $t2
    jr $t1
    mtc0 $zero, $12
1:
    // IOP_CONFIGURATION and IOP_DMAC_ENABLE share their upper half.
    lui $t1, %hi(IOP_CONFIGURATION)
    lw $t2, %lo(IOP_CONFIGURATION)($t1)
    lw $t3, %lo(IOP_DMAC_ENABLE)($t1)
    addiu $t4, $zero, ~IOP_CONFIGURATION_BIT0
    and $t5, $t2, $t4
    sw $t5, %lo(IOP_CONFIGURATION)($t1)
    sw $zero, %lo(IOP_DMAC_ENABLE)($t1)

    lui $t6, %hi(IOP_CACHE_CONTROL)
    lw $t7, %lo(IOP_CACHE_CONTROL)($t6)
    addiu $t5, $zero, IOP_CACHE_CONTROL_TAG | IOP_CACHE_CONTROL_IS0 | IOP_CACHE_CONTROL_IS1
    sw $t5, %lo(IOP_CACHE_CONTROL)($t6)
    lui $t5, IOP_COP0_STATUS_ISC >> 16
    mtc0 $t5, $12
    sll $zero, $zero, 0

    or $t4, $zero, $zero
    addiu $t5, $zero, IOP_INSTRUCTION_CACHE_SIZE
2:
    sw $zero, 0x00($t4)
    sw $zero, 0x04($t4)
    sw $zero, 0x08($t4)
    sw $zero, 0x0c($t4)
    addiu $t4, $t4, 0x10
    bne $t4, $t5, 2b
    sll $zero, $zero, 0

    mtc0 $zero, $12
    sll $zero, $zero, 0
    sw $t7, %lo(IOP_CACHE_CONTROL)($t6)
    sw $t3, %lo(IOP_DMAC_ENABLE)($t1)
    sw $t2, %lo(IOP_CONFIGURATION)($t1)
    mtc0 $t0, $12
    sll $zero, $zero, 0
    jr $ra
    sll $zero, $zero, 0
.size udnl_reset_processor_state, . - udnl_reset_processor_state
