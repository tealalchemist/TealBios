// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

[[noreturn]] void PanicImpl(const char* file, u32 line,
                            const char* function, const char* message);

#define panic(message) \
    PanicImpl(__FILE__, __LINE__, __func__, (message))
