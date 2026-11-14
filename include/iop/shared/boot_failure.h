// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// A failed boot stage spins storing this value to the first byte of IOP RAM.
#define IOP_BOOT_FAILURE_MARKER ((uptr)0x80000000u)
#define IOP_BOOT_FAILURE_VALUE 2
