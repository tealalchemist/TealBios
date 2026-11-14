/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

#include <reset/layout.h>

.set noreorder
.set nomacro
.set noat

.section .text.reset.ee, "ax"
.align 4

.globl _ee_start
.ent _ee_start

_ee_start:
  // Establish the architectural state expected by the EE kernel.  RESET is
  // entered through the uncached boot-ROM mapping with no usable stack.
  lui   $k0, 0x0007
  ori   $k0, $k0, 0x3003
  mtc0  $k0, $16
  sync.p

  lui   $k0, 0x7040
  mtc0  $k0, $12
  sync.p
  mtc0  $zero, $9
  addiu $k0, $zero, 1
  mtc0  $k0, $11
  sync.p

  // The baseline RESET enables the EE memory-controller state before
  // installing the scratchpad TLB entry. Without this write, accesses below
  // 0x70003ff0 fault and KERNEL never completes its SIF initialization.
  lui   $k0, 0xb000
  ori   $k0, $k0, 0xf500
  addiu $k1, $zero, 1
  sw    $k1, 0($k0)

  // Map the scratchpad and use its upper end as the reset stack.
  mtc0  $zero, $0
  mtc0  $zero, $5
  lui   $k0, 0x7000
  mtc0  $k0, $10
  lui   $k0, 0x8000
  ori   $k0, $k0, 7
  mtc0  $k0, $2
  addiu $k0, $zero, 7
  mtc0  $k0, $3
  sync.p
  tlbwi
  sync.p

  lui   $sp, 0x7000
  ori   $sp, $sp, 0x3ff0

  // RDRAM runs directly from ROM because main memory is not available yet.
  // Resolve it through ROMDIR so the replacement does not inherit the
  // original executable's fixed-address constraint.
  lui   $k0, 0x4152                            // "RDRA"
  ori   $k0, $k0, 0x4452
  ori   $k1, $zero, 0x004d                     // "M\0\0\0"
  jal   .Lfind_rom_file
  sll $zero, $zero, 0
  beq $v0, $zero, .Lhalt
  sll $zero, $zero, 0
  jalr  $v0
  sll $zero, $zero, 0
  bltz  $v0, .Lhalt
  sll $zero, $zero, 0
  sw    $v0, 0($sp)

  // Load the EE kernel from ROMDIR into uncached RAM.  Keep the lookup name
  // in kernel-reserved registers so RESET's argument registers survive.
  lui   $k0, 0x4e52                            // "KERN"
  ori   $k0, $k0, 0x454b
  ori   $k1, $zero, 0x4c45                     // "EL\0\0"
  jal   .Lfind_rom_file
  sll $zero, $zero, 0
  beq $v0, $zero, .Lhalt
  sll $zero, $zero, 0
  or $t1, $v0, $zero
  or $t2, $v1, $zero
  jal   .Lcopy_kernel
  sll $zero, $zero, 0

  // The SCPH-39001 RESET sweeps 64-byte indices in both cache ways
  // before entering KSEG0. Address bit zero selects the second way.
  // Invalidate the I-cache and write back/invalidate the D-cache.
  or $k0, $zero, $zero
.Licache:
  sync.p
  cache 0x07, 0($k0)
  cache 0x07, 1($k0)
  sync.p
  addiu $k0, $k0, 64
  slti  $k1, $k0, 8192
  bne $k1, $zero, .Licache
  sll $zero, $zero, 0

  or $k0, $zero, $zero
.Ldcache:
  sync
  cache 0x16, 0($k0)
  cache 0x16, 1($k0)
  sync
  addiu $k0, $k0, 64
  slti  $k1, $k0, 4096
  bne $k1, $zero, .Ldcache
  sll $zero, $zero, 0

  lui   $k0, 0x8000
  ori   $k0, $k0, 0x1000
  jr    $k0
  sll $zero, $zero, 0

.Lhalt:
  beq $zero, $zero, .Lhalt
  sll $zero, $zero, 0

// Copy the located KERNEL image into uncached RAM. This is deliberately a
// leaf routine: scratchpad is not yet available as a general-purpose stack.
.Lcopy_kernel:
  // The baseline loader clears the first 512 KiB before copying KERNEL.
  // Preserve that bound exactly; clearing farther can destroy boot state
  // established outside the kernel image.
  lui   $t4, 0xa000
  lui   $t5, 0x0008
.Lclear_ram:
  sq    $zero, 0($t4)
  addiu $t4, $t4, 16
  addiu $t5, $t5, -16
  bgtz  $t5, .Lclear_ram
  sll $zero, $zero, 0

  lui   $t4, 0xa000
.Lcopy_kernel_words:
  sltiu $t3, $t2, 4
  bne $t3, $zero, .Lcopy_kernel_bytes
  sll $zero, $zero, 0
  lw    $t3, 0($t1)
  sw    $t3, 0($t4)
  addiu $t1, $t1, 4
  addiu $t4, $t4, 4
  beq $zero, $zero, .Lcopy_kernel_words
  addiu $t2, $t2, -4

.Lcopy_kernel_bytes:
  beq $t2, $zero, .Lkernel_loaded
  sll $zero, $zero, 0
  lbu   $t3, 0($t1)
  sb    $t3, 0($t4)
  addiu $t1, $t1, 1
  addiu $t4, $t4, 1
  beq $zero, $zero, .Lcopy_kernel_bytes
  addiu $t2, $t2, -1

.Lkernel_loaded:
  jr    $ra
  or $v0, $zero, $zero

// k0/k1: first eight bytes of a zero-padded ROM name
// v0: payload address, v1: declared size, or v0=0 when absent. KSEG ROM
// addresses are sign-extended on the EE, so signed-negative is not a valid
// failure test for a returned pointer.
.Lfind_rom_file:
  lui   $t0, %hi(RESET_BASE)
  ori   $t0, $t0, RESET_SIZE                   // ROMDIR entry cursor
  lui   $t1, %hi(RESET_BASE)                   // payload cursor
  ori   $t1, $t1, %lo(RESET_BASE)
.Lfind_rom_entry:
  lw    $t2, 0($t0)
  beq $t2, $zero, .Lrom_file_missing
  sll $zero, $zero, 0
  bne   $t2, $k0, .Lnext_rom_file
  sll $zero, $zero, 0
  lw    $t3, 4($t0)
  beq   $t3, $k1, .Lrom_file_found
  sll $zero, $zero, 0
.Lnext_rom_file:
  lw    $t2, 12($t0)
  addiu $t2, $t2, 15
  addiu $t3, $zero, -16
  and   $t2, $t2, $t3
  addu  $t1, $t1, $t2
  beq $zero, $zero, .Lfind_rom_entry
  addiu $t0, $t0, 16
.Lrom_file_found:
  or $v0, $t1, $zero
  jr    $ra
  lw    $v1, 12($t0)
.Lrom_file_missing:
  or $v0, $zero, $zero
  jr    $ra
  or $v1, $zero, $zero

.end _ee_start
