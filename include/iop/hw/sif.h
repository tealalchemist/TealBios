// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

#define IOP_SBUS_MAIN_ADDRESS ((uptr)0xbd000000u)
#define IOP_SBUS_SUB_ADDRESS  ((uptr)0xbd000010u)
#define IOP_SBUS_MS_FLAG      ((uptr)0xbd000020u)
#define IOP_SBUS_SM_FLAG      ((uptr)0xbd000030u)
#define IOP_SBUS_CONTROL      ((uptr)0xbd000040u)

#define IOP_SBUS_CONTROL_SIF0 0x20u
#define IOP_SBUS_CONTROL_SIF1 0x40u
#define IOP_SBUS_CONTROL_SIF2 0x80u

#define IOP_INTERRUPT_DMA_SIF0 42
#define IOP_INTERRUPT_DMA_SIF1 43
