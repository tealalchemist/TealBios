// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// STDIO provides the `stdio` library: printf, puts, getchar and the other
// character and line calls, over IOMAN. Formatting is done by SYSCLIB.

#include <common/compiler.h>
#include <iop/ioman/ioman.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/stdio/stdio.h>
#include <iop/sysclib/sysclib.h>

typedef __builtin_va_list va_list;
#define va_start(arguments, last) __builtin_va_start(arguments, last)
#define va_end(arguments) __builtin_va_end(arguments)

/* iopfixup reads this pointer before applying cross-section relocations. Keep
   the name in the zero-based text segment so the IRX header receives it. */
static const char stdio_module_name[]
    __attribute__((section(".text.iop_id"))) = "Stdio";
struct iop_module_identity _irx_id =
{
    .name = stdio_module_name,
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};
extern void *iop_stdio_exports();

static int columns[16];

int fdputc(int character, int descriptor)
{
    unsigned char byte = (unsigned char)character;
    int index;

    if ((unsigned int)descriptor < 16)
    {
        index = descriptor;
    }
    else
    {
        index = 0;
    }

    switch (byte)
    {
    case '\n':
    {
        static const char newline[] = "\r\n";
        iop_write(descriptor, newline, 2);
        columns[index] = 0;
        break;
    }
    case '\t':
    {
        static const char spaces[] = "        ";
        int count = 8 - (columns[index] & 7);
        iop_write(descriptor, spaces, count);
        columns[index] += count;
        break;
    }
    default:
        iop_write(descriptor, &byte, 1);

        if (byte >= 0x20 && byte != 0x7f)
        {
            ++columns[index];
        }

        break;
    }

    return character;
}

int putchar(int character)
{
    return fdputc(character, 1);
}

int fdputs(const char *text, int descriptor)
{
    if (text == 0)
    {
        text = "<NULL>";
    }

    while (*text != 0)
    {
        fdputc((unsigned char)*text++, descriptor);
    }

    return 0;
}

int puts(const char *text)
{
    return fdputs(text, 1);
}

int fdgetc(int descriptor)
{
    unsigned char byte;

    if (iop_read(descriptor, &byte, 1) != 1)
    {
        return -1;
    }

    return byte;
}

int getchar()
{
    return fdgetc(0);
}

char *fdgets(char *buffer, int descriptor)
{
    char *cursor = buffer;
    char *end = buffer + 125;

    for (;;)
    {
        int character = fdgetc(descriptor);

        if (character < 0)
        {
            *cursor = 0;

            if (cursor == buffer)
            {
                return 0;
            }

            return buffer;
        }

        if (character == '\r' || character == '\n')
        {
            int output;

            if (descriptor == 0)
            {
                output = 1;
            }
            else
            {
                output = descriptor;
            }

            fdputc('\n', output);
            *cursor = 0;
            return buffer;
        }

        if (character == '\b' || character == 0x7f)
        {
            if (cursor != buffer)
            {
                --cursor;
                int output;

                if (descriptor == 0)
                {
                    output = 1;
                }
                else
                {
                    output = descriptor;
                }

                fdputs("\b \b", output);
            }

            continue;
        }

        if (character >= 0x20 && character != 0x7f && cursor != end)
        {
            *cursor++ = (char)character;
            int output;

            if (descriptor == 0)
            {
                output = 1;
            }
            else
            {
                output = descriptor;
            }

            fdputc(character, output);
        }
    }
}

char *gets(char *buffer)
{
    return fdgets(buffer, 0);
}

struct format_buffer
{
    short descriptor;
    short count;
    char bytes[64];
};

static void flush_format_buffer(struct format_buffer *buffer)
{
    if (buffer->count > 0)
    {
        iop_write(buffer->descriptor, buffer->bytes, buffer->count);
        buffer->count = 0;
    }
}

static void format_character(void *context, int character)
{
    struct format_buffer *buffer = context;

    switch (character)
    {
    case IOP_FORMAT_BEGIN:
        buffer->count = 0;
        return;
    case IOP_FORMAT_END:
        flush_format_buffer(buffer);
        return;
    case '\n':
        format_character(context, '\r');
        break;
    default:
        break;
    }

    buffer->bytes[buffer->count++] = (char)character;

    if (buffer->count == (int)sizeof(buffer->bytes))
    {
        flush_format_buffer(buffer);
    }
}

static int format_output(int descriptor, const char *format, va_list arguments)
{
    struct format_buffer buffer;
    buffer.descriptor = (short)descriptor;
    buffer.count = 0;
    return iop_format(format_character, &buffer, format, (void *)arguments);
}

int fdprintf(int descriptor, const char *format, ...)
{
    int result;
    va_list arguments;
    va_start(arguments, format);
    result = format_output(descriptor, format, arguments);
    va_end(arguments);
    return result;
}

int printf(const char *format, ...)
{
    int result;
    va_list arguments;
    va_start(arguments, format);
    result = format_output(1, format, arguments);
    va_end(arguments);
    return result;
}

int stdio_start()
{
    return iop_register_library_entries(iop_stdio_exports());
}

__attribute__((section(".text.iop_entry")))
int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    return stdio_start();
}
