// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// Bits other than the EE interrupt are named by position.
#define IOP_CONFIGURATION 0xbf801450

#define IOP_CONFIGURATION_BIT0         0x01
#define IOP_CONFIGURATION_INTERRUPT_EE 0x02
#define IOP_CONFIGURATION_BIT3         0x08
#define IOP_CONFIGURATION_BIT4         0x10
