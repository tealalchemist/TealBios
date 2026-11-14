// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// The interrupt controller. Writing 1 to an INTC_STAT bit acknowledges it;
// writing 1 to an INTC_MASK bit toggles that line's enable.
#define EE_INTC_STAT ((uptr)0x1000f000u)
#define EE_INTC_MASK ((uptr)0x1000f010u)

// Interrupt lines, as bits of INTC_STAT and INTC_MASK.
enum
{
    EE_INTC_GS = 1u << 0,
    EE_INTC_SBUS = 1u << 1,
    EE_INTC_VBLANK_START = 1u << 2,
    EE_INTC_VBLANK_END = 1u << 3,
    EE_INTC_VIF0 = 1u << 4,
    EE_INTC_VIF1 = 1u << 5,
    EE_INTC_VU0 = 1u << 6,
    EE_INTC_VU1 = 1u << 7,
    EE_INTC_IPU = 1u << 8,
    EE_INTC_TIMER0 = 1u << 9,
    EE_INTC_TIMER1 = 1u << 10,
    EE_INTC_TIMER2 = 1u << 11,
    EE_INTC_TIMER3 = 1u << 12,
    EE_INTC_SFIFO = 1u << 13,
    EE_INTC_VU0_WATCHDOG = 1u << 14,
    EE_INTC_LINES = 0xffff,
};
