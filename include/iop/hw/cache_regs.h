// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// The BIU/cache configuration register, as psx-spx names its bits.
#define IOP_CACHE_CONTROL     0xfffe0130
#define IOP_CACHE_CONTROL_TAG 0x0004
#define IOP_CACHE_CONTROL_IS0 0x0400
#define IOP_CACHE_CONTROL_IS1 0x0800

#define IOP_INSTRUCTION_CACHE_SIZE 0x1000
