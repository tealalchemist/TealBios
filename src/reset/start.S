/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

// RESET runs at the reset vector on both processors and reads PRId to tell them
// apart. The IOP side sets up the CPU and jumps to IOPBOOT. The EE side sets up
// the CPU, calls RDRAM, copies KERNEL into memory and jumps to it.

#include <reset/layout.h>

.set noreorder
.set nomacro
.set noat

.section .text.reset, "ax"
.align 4

.globl _start
.ent _start

// IOP + EE dispatch
// Both processors take this path
// Then jump to their respective handlers
// The code here must be R3000 compatible
_start:
  // Read cop0 register 15 (PRId)
  mfc0  $k0, $15
  sll $zero, $zero, 0

  // check for EE processor id
  // PRId values from DobieStation:
  //  IOP: 0x1F
  //  EE:  0x2E20
  sltiu $k1, $k0, 0x59
  bne   $k1, $zero, .Liop_start // < 0x59 == IOP
  lui   $k0, %hi(RESET_BASE)    // Save an instruction by sharing this load across both EE and IOP

.Lee_start:
  ori   $k0, $k0, RESET_EE_START_OFFSET
  jr    $k0
  sll $zero, $zero, 0

.Liop_start:
  ori   $k0, $k0, RESET_IOP_START_OFFSET
  jr    $k0
  sll $zero, $zero, 0

.end _start
