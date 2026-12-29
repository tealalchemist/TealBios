// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/compiler.h>
#include <common/types.h>

// The standard memory functions, declared here because the build uses no C
// library headers. EE programs and the kernel link these from ee_runtime; IOP
// modules import them from SYSCLIB through <iop/sysclib/sysclib.h>.

EXTERN_C_BEGIN

void *memcpy(void *destination, const void *source, usize size);
void *memset(void *destination, int value, usize size);

EXTERN_C_END
