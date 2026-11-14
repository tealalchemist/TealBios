// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// Status register interrupt mask bits for the EE's two interrupt lines.
#define EE_COP0_STATUS_INTC_ENABLE 0x0400
#define EE_COP0_STATUS_DMAC_ENABLE 0x0800
#define EE_COP0_STATUS_INTERRUPT_LINES (EE_COP0_STATUS_INTC_ENABLE | EE_COP0_STATUS_DMAC_ENABLE)
