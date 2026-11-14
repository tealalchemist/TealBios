// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

#define IOP_PHYSICAL_MASK ((uptr)0x1fffffffu)

#define IOP_SIF_BASE   ((uptr)0x1d000000u)
#define IOP_SSBUS_BASE ((uptr)0x1f801000u)

// The 4 MiB boot ROM, and the window ADDDRV maps the second ROM to.
#define IOP_ROM0_BASE ((uptr)0xbfc00000u)
#define IOP_ROM0_SIZE 0x00400000u
#define IOP_ROM1_BASE ((uptr)0xbe000000u)

static inline u32 iop_physical(uptr address)
{
    return (u32)(address & IOP_PHYSICAL_MASK);
}
