// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// Converts a Windows-compatible Shift JIS title to UTF-8. A zero line break offset
// leaves the text on one line.
void DecodeShiftJis(const volatile u8 *bytes, u32 byte_count,
                    u16 line_break_offset, char *text, u32 capacity);

u32 DecodeUtf8(const char *text, usize remaining, usize *consumed);
