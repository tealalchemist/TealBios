// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// Expansion bus windows, by psx-spx's device numbers. The PS2-only registers
// at 0x14xx take their numbers from SSBUSC's port index.
#define IOP_SSBUS_DEV0_BASE   ((uptr)0xbf801000u)
#define IOP_SSBUS_DEV8_BASE   ((uptr)0xbf801004u)
#define IOP_SSBUS_DEV0_DELAY  ((uptr)0xbf801008u)
#define IOP_SSBUS_DEV1_DELAY  ((uptr)0xbf80100cu)
#define IOP_SSBUS_DEV2_DELAY  ((uptr)0xbf801010u)
#define IOP_SSBUS_DEV4_DELAY  ((uptr)0xbf801014u)
#define IOP_SSBUS_DEV5_DELAY  ((uptr)0xbf801018u)
#define IOP_SSBUS_DEV8_DELAY  ((uptr)0xbf80101cu)
#define IOP_SSBUS_COM_DELAY   ((uptr)0xbf801020u)
#define IOP_SSBUS_DEV1_BASE   ((uptr)0xbf801400u)
#define IOP_SSBUS_DEV4_BASE   ((uptr)0xbf801404u)
#define IOP_SSBUS_DEV5_BASE   ((uptr)0xbf801408u)
#define IOP_SSBUS_DEV9_BASE   ((uptr)0xbf80140cu)
#define IOP_SSBUS_DEV11_BASE  ((uptr)0xbf801410u)
#define IOP_SSBUS_DEV9_DELAY  ((uptr)0xbf801414u)
#define IOP_SSBUS_DEV10_DELAY ((uptr)0xbf801418u)
#define IOP_SSBUS_DEV11_DELAY ((uptr)0xbf80141cu)
#define IOP_SSBUS_DEV12_DELAY ((uptr)0xbf801420u)

// COM_DELAY holds four 4-bit cycle counts, COM0 to COM3.
#define IOP_SSBUS_COM_DELAY_FIELD_BITS 4
#define IOP_SSBUS_COM_DELAY_FIELD_MASK 0xfu
