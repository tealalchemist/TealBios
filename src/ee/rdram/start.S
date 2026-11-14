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

// RESET calls RDRAM before KERNEL has been copied into EE memory. PCSX2
// already provides initialized main memory, so the emulator-target bootstrap
// contract is the installed 32 MiB size. Hardware training can be added here
// later without changing RESET's call boundary.
_start:
  lui  $v0, 0x0200
  jr   $ra
  sll $zero, $zero, 0

.end _start
