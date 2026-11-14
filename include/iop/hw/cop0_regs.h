// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// Status register bits. The R3000 keeps a three-deep stack of interrupt
// enable (IE) and kernel/user (KU) bits: current, previous and old. An
// exception pushes it and rfe pops it, so a saved Status takes effect through
// its previous bits.
#define IOP_COP0_STATUS_IEP 0x0004
#define IOP_COP0_STATUS_KUP 0x0008
#define IOP_COP0_STATUS_IEO 0x0010
#define IOP_COP0_STATUS_IM_SOFTWARE0 0x0100
#define IOP_COP0_STATUS_IM_SOFTWARE1 0x0200
#define IOP_COP0_STATUS_IM_INTC 0x0400
// Isolate the cache from memory.
#define IOP_COP0_STATUS_ISC 0x00010000

// Interrupts enabled once rfe restores this Status.
#define IOP_COP0_STATUS_PREVIOUS_INTERRUPTS (IOP_COP0_STATUS_IEP | IOP_COP0_STATUS_IM_INTC)

// Cause bits 2-5: the exception code, already scaled by 4 for a table of
// words. Zero is an interrupt. The field has a fifth bit, but the R3000's
// codes stop at 12.
#define IOP_COP0_CAUSE_EXCEPTION_CODE 0x3c
