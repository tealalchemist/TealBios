/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

.set noreorder
.set nomacro
.text

.globl kernel_clear_vu0_registers
kernel_clear_vu0_registers:
    // DobieStation checkpoint captures matched the prior VU0 clear:
    // Dark Cloud, Dark Cloud 2 and BT3 at their Start screens, and
    // Theme Park Roller Coaster at its memory-card prompt.
    // QMTC2 writes all 128 bits from the EE zero register without
    // issuing an FMAC operation for each vector.
    .irp n,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30
    qmtc2 $zero, $vf\n
    .endr
    // Preserve the stock final zero-result flag update. MAC is read-only
    // and CTC2 can write only the sticky bits of STATUS (VU User's Manual,
    // section 5.1.3). One subtraction covers all four lanes.
    vsub.xyzw $vf31, $vf0, $vf0
    .irp n,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15
    ctc2 $zero, $vi\n
    .endr
    ctc2 $zero, $vi16  // Clear writable STATUS sticky bits.
    ctc2 $zero, $vi18  // Empty CLIP history.
    ctc2 $zero, $vi20  // Initialize R, I and Q scalar state.
    ctc2 $zero, $vi21
    ctc2 $zero, $vi22
    ctc2 $zero, $vi27  // Reset the CMSAR0 microprogram start address.
    addiu $t0, $zero, 2
    ctc2 $t0, $vi28    // Request the stock VU0 reset through FBRST.
    sync.p
    jr $ra
    sll $zero, $zero, 0

.globl kernel_clear_vu1_registers
kernel_clear_vu1_registers:
    cfc2 $t0, $vi28
    ori $t0, $t0, 0x200
    ctc2 $t0, $vi28
    sync.p
    cfc2 $t0, $vi1
    qmfc2 $t1, $vf1
    qmtc2 $zero, $vf1
    // VU0 sees VU1's VF registers at quadword indices 0x400 to 0x41f.
    addiu $t2, $zero, 0x401
    ctc2 $t2, $vi1
    addiu $t2, $zero, 31
1:
    vsqi.xyzw $vf1, ($vi1++)
    addiu $t2, $t2, -1
    bne $t2, $zero, 1b
    sll $zero, $zero, 0
    // Clear writable VI registers, including the scalar pipeline registers.
    addiu $t2, $zero, 0x421
    addiu $t3, $zero, 0x430
2:
    ctc2 $t2, $vi1
    viswr.x $vi0, ($vi1)
    addiu $t2, $t2, 1
    bne $t2, $t3, 2b
    sll $zero, $zero, 0
    .irp reg,0x434,0x435,0x436,0x437
    addiu $t2, $zero, \reg
    ctc2 $t2, $vi1
    viswr.x $vi0, ($vi1)
    .endr
    ctc2 $t0, $vi1
    jr $ra
    qmtc2 $t1, $vf1
