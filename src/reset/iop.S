/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

.set noreorder
.set nomacro
.set noat

.section .text.reset.iop, "ax"
.align 4

.globl _iop_start
.ent _iop_start

_iop_start:
  // Enter with interrupts disabled and a deterministic cache state.  The
  // IOPBOOT/UDNL path performs the full kernel handoff after this bootstrap.
  mtc0  $zero, $12
  sll $zero, $zero, 0

  lui   $t0, 0xfffe
  addiu $t1, $zero, 0x0c04
  sw    $t1, 0x0130($t0)

  // Quiesce the DMA interrupt path before parsing and loading the ROM image.
  lui   $t0, 0xbf80
  sw    $zero, 0x10f0($t0)
  sw    $zero, 0x1570($t0)
  sw    $zero, 0x1574($t0)

  // IOPBOOT receives the installed IOP RAM size in MiB and the cold-boot
  // mode.  The retail configuration used by this project has 2 MiB.
  addiu $a0, $zero, 2
  addiu $a1, $zero, 1
  or $a2, $zero, $zero
  or $a3, $zero, $zero
  lui   $sp, 0x0020
  addiu $sp, $sp, -64

  lui   $t0, 0xbfc5
  addiu $t0, $t0, -0x6000
  jalr  $t0
  sll $zero, $zero, 0

.Lhalt:
  beq $zero, $zero, .Lhalt
  sll $zero, $zero, 0

.end _iop_start
