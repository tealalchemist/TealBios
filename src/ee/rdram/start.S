/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

// RDRAM reports the EE main memory size to RESET.

.set noreorder
.set nomacro
.set noat

.section .text.start, "ax"
.align 4

.globl _start
.ent _start

// RESET calls RDRAM before KERNEL has been copied into EE memory. The
// SCPH-39001 RDRAM routine establishes temporary 32 MiB TLB regions, which
// KERNEL removes when it installs the permanent memory layout. Goemon's
// PCSX2 preload fix exposed their absence: PCSX2's initial identity mappings
// survived KERNEL startup and prevented three game-managed regions from
// being preloaded, despite identical final hardware TLB entries.
_start:
  // RESET has already installed the scratchpad in entry zero.
  mtc0  $zero, $6
  addiu $t0, $zero, 1
  or    $t1, $zero, $zero
  lui   $t2, 0x0200
  lui   $t3, 0x01ff
  ori   $t3, $t3, 0xe000
  lui   $t6, 0x00c0
  lui   $t7, 0x1000

.Ltemporary_tlb:
  srl   $t4, $t1, 6
  sltu  $t5, $t1, $t7
  bne   $t5, $zero, .Lphysical_ready
  sll   $zero, $zero, 0
  // Above the low 256 MiB, the temporary physical window starts at 1 GiB.
  addu  $t4, $t4, $t6
.Lphysical_ready:
  ori   $t4, $t4, 0x17
  lui   $t5, 0x0004
  addu  $t5, $t5, $t4
  mtc0  $t0, $0
  mtc0  $t3, $5
  mtc0  $t1, $10
  mtc0  $t4, $2
  mtc0  $t5, $3
  sync.p
  tlbwi
  sync.p
  addiu $t0, $t0, 1
  sltiu $t5, $t0, 41
  bne   $t5, $zero, .Ltemporary_tlb
  addu  $t1, $t1, $t2

  // The emulator supplies initialized RDRAM; report its installed size.
  lui  $v0, 0x0200
  jr   $ra
  sll $zero, $zero, 0

.end _start
