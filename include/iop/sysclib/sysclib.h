// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

enum
{
    IOP_FORMAT_BEGIN = 0x200,
    IOP_FORMAT_END = 0x201,
};

// The printf formatting engine. It calls callback with context and each
// output character, plus IOP_FORMAT_BEGIN before the first and
// IOP_FORMAT_END after the last. Returns the number of characters written.
int iop_format(void (*callback)(void *, int), void *context,
               const char *format, void *arguments);

int memcmp(const void *left, const void *right, usize count);
void *memcpy(void *destination, const void *source, usize count);
void *memset(void *destination, int value, usize count);
