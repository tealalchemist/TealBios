// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

// Converts a Windows-compatible Shift JIS title to UTF-8. line_break_offset is
// the byte where the title's second line starts; the lines are joined with a
// space. Returns where the second line starts in text, or 0 for one line.
u32 DecodeShiftJis(const volatile u8 *bytes, u32 byte_count,
                   u16 line_break_offset, char *text, u32 capacity);

u32 DecodeUtf8(const char *text, usize remaining, usize *consumed);
