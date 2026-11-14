// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// Round to a multiple of a power of two.
#define ALIGN_DOWN(value, alignment) ((value) & ~((alignment) - 1u))
#define ALIGN_UP(value, alignment) ALIGN_DOWN((value) + ((alignment) - 1u), alignment)

// Sign-extend the width-bit field starting at bit first of a 32-bit value.
#define SIGNED_FIELD(value, first, width) \
    ((s32)((u32)(value) << (32 - (first) - (width))) >> (32 - (width)))
