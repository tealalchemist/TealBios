// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/strings.hpp>

#include <ee/osdsys/osd_font.h>

static bool AppendUtf8(u32 codepoint, char *text, u32 capacity, u32& length)
{
    u32 bytes;

    if (codepoint < 0x80)
    {
        bytes = 1;
    }
    else if (codepoint < 0x800)
    {
        bytes = 2;
    }
    else if (codepoint < 0x10000)
    {
        bytes = 3;
    }
    else
    {
        bytes = 4;
    }

    if (length + bytes >= capacity)
    {
        return false;
    }

    switch (bytes)
    {
    case 1:
        text[length++] = static_cast<char>(codepoint);
        break;
    case 2:
        text[length++] = static_cast<char>(0xc0 | (codepoint >> 6));
        text[length++] = static_cast<char>(0x80 | (codepoint & 0x3f));
        break;
    case 3:
        text[length++] = static_cast<char>(0xe0 | (codepoint >> 12));
        text[length++] = static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f));
        text[length++] = static_cast<char>(0x80 | (codepoint & 0x3f));
        break;
    default:
        text[length++] = static_cast<char>(0xf0 | (codepoint >> 18));
        text[length++] = static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f));
        text[length++] = static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f));
        text[length++] = static_cast<char>(0x80 | (codepoint & 0x3f));
        break;
    }

    return true;
}

u32 DecodeShiftJis(const volatile u8 *bytes, u32 byte_count,
                   u16 line_break_offset, char *text, u32 capacity)
{
    if (capacity == 0)
    {
        return 0;
    }

    u32 output = 0;
    u32 second_line = 0;

    for (u32 input = 0; input < byte_count;)
    {
        if (line_break_offset > 0 && input == line_break_offset)
        {
            AppendUtf8(' ', text, capacity, output);
            second_line = output;
        }

        const u8 first = bytes[input++];

        if (first == 0)
        {
            break;
        }

        if (first == '\r' || first == '\n')
        {
            AppendUtf8(' ', text, capacity, output);
            continue;
        }

        const bool double_byte = (first >= 0x81 && first <= 0x9f) || (first >= 0xe0 && first <= 0xfc);
        u32 codepoint = 0xfffd;

        if (first < 0x80)
        {
            codepoint = first;
        }
        else if (first >= 0xa1 && first <= 0xdf)
        {
            codepoint = 0xff61 + first - 0xa1;
        }
        else if (double_byte && input < byte_count)
        {
            const u8 trail = bytes[input];

            if ((trail >= 0x40 && trail <= 0x7e) || (trail >= 0x80 && trail <= 0xfc))
            {
                ++input;
                u32 row = first - 0xe0 + 31;

                if (first < 0xa0)
                {
                    row = first - 0x81;
                }

                u32 column = trail - 0x41;

                if (trail < 0x7f)
                {
                    column = trail - 0x40;
                }

                const u16 mapped = osd_font_pixels_shift_jis[row * 188 + column];

                if (mapped != 0)
                {
                    codepoint = mapped;
                }
            }
        }

        if (!AppendUtf8(codepoint, text, capacity, output))
        {
            break;
        }
    }

    text[output] = '\0';

    // A break at or past the end leaves nothing on the second line.
    if (second_line >= output)
    {
        return 0;
    }

    return second_line;
}

u32 DecodeUtf8(const char *text, usize remaining, usize *consumed)
{
    const u8 first = (u8)text[0];
    *consumed = 1;

    if (first < 0x80)
    {
        return first;
    }

    if ((first & 0xe0) == 0xc0 && remaining >= 2 && ((u8)text[1] & 0xc0) == 0x80)
    {
        *consumed = 2;
        return ((u32)(first & 0x1f) << 6) | ((u8)text[1] & 0x3f);
    }

    if ((first & 0xf0) == 0xe0 && remaining >= 3 && ((u8)text[1] & 0xc0) == 0x80 && ((u8)text[2] & 0xc0) == 0x80)
    {
        *consumed = 3;
        return ((u32)(first & 0x0f) << 12)
             | ((u32)((u8)text[1] & 0x3f) << 6)
             | ((u8)text[2] & 0x3f);
    }

    if ((first & 0xf8) == 0xf0 && remaining >= 4 && ((u8)text[1] & 0xc0) == 0x80)
    {
        if (((u8)text[2] & 0xc0) == 0x80 && ((u8)text[3] & 0xc0) == 0x80)
        {
            *consumed = 4;
            return ((u32)(first & 0x07) << 18)
                 | ((u32)((u8)text[1] & 0x3f) << 12)
                 | ((u32)((u8)text[2] & 0x3f) << 6)
                 | ((u8)text[3] & 0x3f);
        }
    }

    return '?';
}
