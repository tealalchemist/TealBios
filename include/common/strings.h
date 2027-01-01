// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

// String helpers for code that cannot import SYSCLIB, such as the kernel and
// the IOP modules that load before it. They are inline, so nothing links.

#include <common/types.h>

static inline usize string_length(const char *text)
{
    usize length = 0;

    while (text[length] != 0)
    {
        ++length;
    }

    return length;
}

// The length of text, or maximum if no terminator comes first.
static inline usize string_length_bounded(const char *text, usize maximum)
{
    usize length = 0;

    while (length < maximum && text[length] != 0)
    {
        ++length;
    }

    return length;
}

static inline bool string_equals(const char *left, const char *right)
{
    while (*left != 0 && *left == *right)
    {
        ++left;
        ++right;
    }

    return *left == *right;
}

// Whether text begins with prefix. Reads no further into text than prefix's
// length, so text may be binary data such as a file header.
static inline bool string_starts_with(const char *text, const char *prefix)
{
    while (*prefix != 0)
    {
        if (*text != *prefix)
        {
            return false;
        }

        ++text;
        ++prefix;
    }

    return true;
}

static inline char character_to_upper(char character)
{
    if (character >= 'a' && character <= 'z')
    {
        return (char)(character - ('a' - 'A'));
    }

    return character;
}
