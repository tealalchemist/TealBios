// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <common/log.h>
#include <common/types.h>
#include <ee/shared/kernel.h>

typedef __builtin_va_list log_va_list;

struct log_buffer
{
    char data[512];
    usize size;
};

static void append_character(struct log_buffer *buffer, char character)
{
    if (buffer->size + 1 < sizeof(buffer->data))
    {
        buffer->data[buffer->size++] = character;
    }
}

static void append_string(struct log_buffer *buffer, const char *string)
{
    if (string == 0)
    {
        string = "(null)";
    }

    while (*string != 0)
    {
        append_character(buffer, *string++);
    }
}

static void append_unsigned(struct log_buffer *buffer, u32 value, u32 base,
                            u32 width, char padding)
{
    static const char digits[] = "0123456789abcdef";
    char reversed[32];
    u32 count = 0;

    do
    {
        reversed[count++] = digits[value % base];
        value /= base;
    } while (value != 0);

    while (count < width)
    {
        append_character(buffer, padding);
        --width;
    }

    while (count != 0)
    {
        append_character(buffer, reversed[--count]);
    }
}

static void append_format(struct log_buffer *buffer, const char *format,
                          log_va_list arguments)
{
    while (*format != 0)
    {
        u32 width = 0;
        char padding = ' ';
        char specifier;

        if (*format++ != '%')
        {
            append_character(buffer, format[-1]);
            continue;
        }

        if (*format == '%')
        {
            append_character(buffer, *format++);
            continue;
        }

        if (*format == '0')
        {
            padding = '0';
            ++format;
        }

        while (*format >= '0' && *format <= '9')
        {
            width = width * 10 + (u32)(*format++ - '0');
        }

        specifier = *format++;

        switch (specifier)
        {
        case 's':
            append_string(buffer, __builtin_va_arg(arguments, const char *));
            break;
        case 'c':
            append_character(buffer, (char)__builtin_va_arg(arguments, int));
            break;
        case 'd':
        case 'i':
        {
            s32 value = __builtin_va_arg(arguments, s32);
            u32 magnitude;

            if (value < 0)
            {
                append_character(buffer, '-');
                magnitude = 0u - (u32)value;
            }
            else
            {
                magnitude = (u32)value;
            }

            append_unsigned(buffer, magnitude, 10, width, padding);
            break;
        }
        case 'u':
            append_unsigned(buffer, __builtin_va_arg(arguments, u32),
                            10, width, padding);
            break;
        case 'x':
            append_unsigned(buffer, __builtin_va_arg(arguments, u32), 16, width, padding);
            break;
        case 'p':
            append_string(buffer, "0x");

            if (width == 0)
            {
                width = sizeof(uptr) * 2;
            }

            append_unsigned(buffer, (u32)(uptr)__builtin_va_arg(arguments, void *), 16, width, '0');
            break;
        default:
            append_character(buffer, '%');
            append_character(buffer, specifier);
            break;
        }
    }
}

void log_write(int level, const char *component, const char *format, ...)
{
    static const char *const names[] =
    {
        "TRACE", "DEBUG", "INFO", "WARN", "ERROR"
    };

    struct log_buffer buffer;
    log_va_list arguments;

    buffer.size = 0;
    buffer.data[0] = 0;
    append_string(&buffer, "[EE][");
    append_string(&buffer, component);
    append_string(&buffer, "][");
    const char *name;

    if (level >= LOG_LEVEL_TRACE && level <= LOG_LEVEL_ERROR)
    {
        name = names[level];
    }
    else
    {
        name = "UNKNOWN";
    }

    append_string(&buffer, name);
    append_string(&buffer, "] ");
    __builtin_va_start(arguments, format);
    append_format(&buffer, format, arguments);
    __builtin_va_end(arguments);
    append_character(&buffer, '\n');
    buffer.data[buffer.size] = 0;
    ee_kernel_print(buffer.data);
}
