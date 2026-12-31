// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

// SYSCLIB is the IOP C library: memory and string functions, ctype, setjmp and
// longjmp, and the formatting engine STDIO's printf uses. It also registers a
// `stdio` 1.1 table whose entries are stubs.

#include <common/bit.h>
#include <common/compiler.h>
#include <common/log.h>
#include <common/types.h>
#include <iop/loadcore/loadcore.h>
#include <iop/irx/module.h>
#include <iop/sysclib/sysclib.h>

typedef __builtin_va_list va_list;
#define va_start(arguments, last) __builtin_va_start(arguments, last)
#define va_end(arguments) __builtin_va_end(arguments)

enum
{
    CTYPE_LOWER = 1,
    CTYPE_UPPER = 2,
    CTYPE_DIGIT = 4,
    CTYPE_SPACE = 8,
    CTYPE_PUNCT = 16,
    CTYPE_CONTROL = 32,
    CTYPE_HEX = 64,
};

struct iop_module_identity _irx_id =
{
    .name = "System_C_lib",
    .version = IOP_MODULE_MAKE_VERSION(1, 1),
};

extern void *iop_sysclib_exports();
extern void *iop_sysclib_stdio_exports();

static u8 ctype_storage[257];
static char *token_cursor;

static int classify(int character)
{
    unsigned value = (unsigned char)character;
    int flags = 0;

    if (value >= 'a' && value <= 'z')
    {
        flags |= CTYPE_LOWER;
    }

    if (value >= 'A' && value <= 'Z')
    {
        flags |= CTYPE_UPPER;
    }

    if (value >= '0' && value <= '9')
    {
        flags |= CTYPE_DIGIT | CTYPE_HEX;
    }

    if ((value >= 'a' && value <= 'f') || (value >= 'A' && value <= 'F'))
    {
        flags |= CTYPE_HEX;
    }

    if (value == ' ' || (value >= '\t' && value <= '\r'))
    {
        flags |= CTYPE_SPACE;
    }

    if (value < 0x20 || value == 0x7f)
    {
        flags |= CTYPE_CONTROL;
    }

    if (value >= 0x21 && value <= 0x7e && !(flags & (CTYPE_LOWER | CTYPE_UPPER | CTYPE_DIGIT)))
    {
        flags |= CTYPE_PUNCT;
    }

    return flags;
}

int sysclib_toupper(int character)
{
    if (character >= 'a' && character <= 'z')
    {
        return character - ('a' - 'A');
    }

    return character;
}

int sysclib_tolower(int character)
{
    if (character >= 'A' && character <= 'Z')
    {
        return character + ('a' - 'A');
    }

    return character;
}

int sysclib_ctype(int character)
{
    return classify(character);
}

const u8 *sysclib_ctype_table()
{
    return ctype_storage + 1;
}

void *memchr(const void *memory, int character, usize count)
{
    const u8 *cursor = memory;

    while (count-- != 0)
    {
        if (*cursor == (u8)character)
        {
            return (void *)cursor;
        }

        ++cursor;
    }

    return 0;
}

int memcmp(const void *left, const void *right, usize count)
{
    const u8 *a = left;
    const u8 *b = right;

    while (count-- != 0)
    {
        if (*a != *b)
        {
            if (*a < *b)
            {
                return -1;
            }

            return 1;
        }

        ++a;
        ++b;
    }

    return 0;
}

void *memcpy(void *destination, const void *source, usize count)
{
    u8 *out = destination;
    const u8 *in = source;

    while (count-- != 0)
    {
        *out++ = *in++;
    }

    return destination;
}

void *memmove(void *destination, const void *source, usize count)
{
    u8 *out = destination;
    const u8 *in = source;

    if (out > in && out < in + count)
    {
        out += count;
        in += count;

        while (count-- != 0)
        {
            *--out = *--in;
        }
    }
    else
    {
        while (count-- != 0)
        {
            *out++ = *in++;
        }
    }

    return destination;
}

void *memset(void *destination, int value, usize count)
{
    u8 *out = destination;

    while (count-- != 0)
    {
        *out++ = (u8)value;
    }

    return destination;
}

int bcmp(const void *left, const void *right, usize count)
{
    return memcmp(left, right, count);
}

void bcopy(const void *source, void *destination, usize count)
{
    memmove(destination, source, count);
}

void bzero(void *destination, usize count)
{
    memset(destination, 0, count);
}

usize strlen(const char *text)
{
    const char *end = text;

    while (*end != 0)
    {
        ++end;
    }

    return (usize)(end - text);
}

char *strcpy(char *destination, const char *source)
{
    char *result = destination;

    while ((*destination++ = *source++) != 0)
    {
    }

    return result;
}

char *strncpy(char *destination, const char *source, usize count)
{
    char *result = destination;

    while (count != 0 && *source != 0)
    {
        *destination++ = *source++;
        --count;
    }

    while (count-- != 0)
    {
        *destination++ = 0;
    }

    return result;
}

int strcmp(const char *left, const char *right)
{
    while (*left != 0 && *left == *right)
    {
        ++left;
        ++right;
    }

    return (unsigned char)*left - (unsigned char)*right;
}

int strncmp(const char *left, const char *right, usize count)
{
    while (count != 0)
    {
        int difference = (unsigned char)*left - (unsigned char)*right;

        if (difference != 0 || *left == 0)
        {
            return difference;
        }

        ++left;
        ++right;
        --count;
    }

    return 0;
}

char *strcat(char *destination, const char *source)
{
    strcpy(destination + strlen(destination), source);
    return destination;
}

char *strncat(char *destination, const char *source, usize count)
{
    char *out = destination + strlen(destination);

    while (count-- != 0 && *source != 0)
    {
        *out++ = *source++;
    }

    *out = 0;
    return destination;
}

char *strchr(const char *text, int character)
{
    do
    {
        if (*text == (char)character)
        {
            return (char *)text;
        }
    } while (*text++ != 0);

    return 0;
}

char *strrchr(const char *text, int character)
{
    const char *result = 0;

    do
    {
        if (*text == (char)character)
        {
            result = text;
        }
    } while (*text++ != 0);

    return (char *)result;
}

usize strspn(const char *text, const char *accepted)
{
    const char *start = text;

    while (*text != 0 && strchr(accepted, *text) != 0)
    {
        ++text;
    }

    return (usize)(text - start);
}

usize strcspn(const char *text, const char *rejected)
{
    const char *start = text;

    while (*text != 0 && strchr(rejected, *text) == 0)
    {
        ++text;
    }

    return (usize)(text - start);
}

char *strpbrk(const char *text, const char *accepted)
{
    while (*text != 0)
    {
        if (strchr(accepted, *text) != 0)
        {
            return (char *)text;
        }

        ++text;
    }

    return 0;
}

char *strstr(const char *text, const char *needle)
{
    usize length = strlen(needle);

    if (length == 0)
    {
        return (char *)text;
    }

    while (*text != 0)
    {
        if (strncmp(text, needle, length) == 0)
        {
            return (char *)text;
        }

        ++text;
    }

    return 0;
}

char *strtok_r(char *text, const char *delimiters, char **state)
{
    char *start;

    if (text != 0)
    {
        start = text;
    }
    else
    {
        start = *state;
    }

    if (start == 0)
    {
        return 0;
    }

    start += strspn(start, delimiters);

    if (*start == 0)
    {
        *state = 0;
        return 0;
    }

    char *end = start + strcspn(start, delimiters);

    if (*end != 0)
    {
        *end++ = 0;
    }

    *state = end;
    return start;
}

char *strtok(char *text, const char *delimiters)
{
    return strtok_r(text, delimiters, &token_cursor);
}

static int digit_value(int character)
{
    if (character >= '0' && character <= '9')
    {
        return character - '0';
    }

    character = sysclib_tolower(character);

    if (character >= 'a' && character <= 'z')
    {
        return character - 'a' + 10;
    }

    return -1;
}

unsigned long strtoul(const char *text, char **end, int base)
{
    unsigned long result = 0;
    int negative = 0;

    while (classify(*text) & CTYPE_SPACE)
    {
        ++text;
    }

    if (*text == '+' || *text == '-')
    {
        negative = *text++ == '-';
    }

    if ((base == 0 || base == 16) && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
    {
        base = 16;
        text += 2;
    }
    else if (base == 0)
    {
        if (*text == '0')
        {
            base = 8;
        }
        else
        {
            base = 10;
        }
    }

    int digit;

    while ((digit = digit_value(*text)) >= 0 && digit < base)
    {
        result = result * (unsigned)base + (unsigned)digit;
        ++text;
    }

    if (end != 0)
    {
        *end = (char *)text;
    }

    if (negative)
    {
        return (unsigned long)(0u - result);
    }

    return result;
}

long strtol(const char *text, char **end, int base)
{
    while (classify(*text) & CTYPE_SPACE)
    {
        ++text;
    }

    int negative = *text == '-';

    if (*text == '+' || *text == '-')
    {
        ++text;
    }

    unsigned long value = strtoul(text, end, base);

    if (negative)
    {
        return -(long)value;
    }

    return (long)value;
}

int atob(unsigned int *value, const char *text, int base)
{
    char *end;
    unsigned long result = strtoul(text, &end, base);

    if (end == text || *end != 0)
    {
        return 0;
    }

    *value = (unsigned int)result;
    return 1;
}

struct output
{
    void (*callback)(void *, int);
    void *context;
    int count;
};

static void emit(struct output *output, int character)
{
    output->callback(output->context, character);
    ++output->count;
}

static void emit_padding(struct output *output, int character, int count)
{
    while (count-- > 0)
    {
        emit(output, character);
    }
}

static int unsigned_text(char *end, unsigned long value, unsigned base, int upper)
{
    const char *digits;

    if (upper)
    {
        digits = "0123456789ABCDEF";
    }
    else
    {
        digits = "0123456789abcdef";
    }

    int count = 0;

    do
    {
        *--end = digits[value % base];
        value /= base;
        ++count;
    } while (value != 0);

    return count;
}

int iop_format(void (*callback)(void *, int), void *context,
               const char *format, void *argument_data)
{
    u8 *arguments = argument_data;

    struct output output =
    {
        .callback = callback,
        .context = context,
        .count = 0,
    };

    callback(context, IOP_FORMAT_BEGIN);

    while (format != 0 && *format != 0)
    {
        if (*format != '%')
        {
            emit(&output, (unsigned char)*format++);
            continue;
        }

        ++format;
        int left = 0, plus = 0, space = 0, alternate = 0, zero = 0;

        for (;; ++format)
        {
            switch (*format)
            {
            case '-':
                left = 1;
                continue;
            case '+':
                plus = 1;
                continue;
            case ' ':
                space = 1;
                continue;
            case '#':
                alternate = 1;
                continue;
            case '0':
                zero = 1;
                continue;
            default:
                break;
            }

            break;
        }

        int width = 0;

        if (*format == '*')
        {
            arguments = (u8 *)ALIGN_UP((uptr)arguments, 4);
            width = *(int *)arguments;
            arguments += 4;
            ++format;

            if (width < 0)
            {
                left = 1;
                width = -width;
            }
        }
        else
        {
            while (*format >= '0' && *format <= '9')
            {
                width = width * 10 + *format++ - '0';
            }
        }

        int precision = -1;

        if (*format == '.')
        {
            ++format;
            precision = 0;

            if (*format == '*')
            {
                arguments = (u8 *)ALIGN_UP((uptr)arguments, 4);
                precision = *(int *)arguments;
                arguments += 4;
                ++format;
            }
            else
            {
                while (*format >= '0' && *format <= '9')
                {
                    precision = precision * 10 + *format++ - '0';
                }
            }
        }

        int length = 0;

        if (*format == 'h')
        {
            length = -1;
            ++format;
        }
        else if (*format == 'l')
        {
            length = 1;
            ++format;
        }

        char conversion;

        if (*format != 0)
        {
            conversion = *format++;
        }
        else
        {
            conversion = 0;
        }

        if (conversion == '%')
        {
            emit(&output, '%');
            continue;
        }

        arguments = (u8 *)ALIGN_UP((uptr)arguments, 4);

        unsigned base = 10;

        switch (conversion)
        {
        case 'c':
        {
            int character = *(int *)arguments;
            arguments += 4;

            if (!left)
            {
                emit_padding(&output, ' ', width - 1);
            }

            emit(&output, character);

            if (left)
            {
                emit_padding(&output, ' ', width - 1);
            }

            continue;
        }
        case 's':
        {
            const char *text = *(const char **)arguments;
            arguments += 4;

            if (text == 0)
            {
                text = "(null)";
            }

            int count = (int)strlen(text);

            if (precision >= 0 && count > precision)
            {
                count = precision;
            }

            if (!left)
            {
                emit_padding(&output, ' ', width - count);
            }

            for (int index = 0; index < count; ++index)
            {
                emit(&output, text[index]);
            }

            if (left)
            {
                emit_padding(&output, ' ', width - count);
            }

            continue;
        }
        case 'n':
        {
            void *pointer = *(void **)arguments;
            arguments += 4;

            if (length < 0)
            {
                *(short *)pointer = (short)output.count;
            }
            else
            {
                *(int *)pointer = output.count;
            }

            continue;
        }
        case 'o':
            base = 8;
            break;
        case 'x':
        case 'X':
        case 'p':
            base = 16;
            break;
        case 'd':
        case 'i':
        case 'u':
            break;
        default:
            emit(&output, conversion);
            continue;
        }

        int signed_value = conversion == 'd' || conversion == 'i';
        int upper = conversion == 'X';

        unsigned long value = *(unsigned long *)arguments;
        arguments += 4;
        char sign = 0;

        if (signed_value && (long)value < 0)
        {
            sign = '-';
            value = (unsigned long)(-(long)value);
        }
        else if (signed_value && plus)
        {
            sign = '+';
        }
        else if (signed_value && space)
        {
            sign = ' ';
        }

        char buffer[34];
        char *end = buffer + sizeof(buffer);
        int digits;

        if (precision == 0 && value == 0)
        {
            digits = 0;
        }
        else
        {
            digits = unsigned_text(end, value, base, upper);
        }

        char *start = end - digits;
        int prefix;

        if (sign != 0)
        {
            prefix = 1;
        }
        else
        {
            prefix = 0;
        }

        if ((alternate || conversion == 'p') && base == 16 && value != 0)
        {
            prefix += 2;
        }
        else if (alternate && base == 8 && (digits == 0 || *start != '0'))
        {
            prefix += 1;
        }

        int leading;

        if (precision > digits)
        {
            leading = precision - digits;
        }
        else
        {
            leading = 0;
        }

        int total = prefix + leading + digits;

        if (!left && (!zero || precision >= 0))
        {
            emit_padding(&output, ' ', width - total);
        }

        if (sign != 0)
        {
            emit(&output, sign);
        }

        if ((alternate || conversion == 'p') && base == 16 && value != 0)
        {
            emit(&output, '0');
            char prefix_character;

            if (upper)
            {
                prefix_character = 'X';
            }
            else
            {
                prefix_character = 'x';
            }

            emit(&output, prefix_character);
        }
        else if (alternate && base == 8 && (digits == 0 || *start != '0'))
        {
            emit(&output, '0');
        }

        if (!left && zero && precision < 0)
        {
            emit_padding(&output, '0', width - total);
        }

        emit_padding(&output, '0', leading);

        while (start != end)
        {
            emit(&output, *start++);
        }

        if (left)
        {
            emit_padding(&output, ' ', width - total);
        }
    }

    callback(context, IOP_FORMAT_END);
    return output.count;
}

struct string_output
{
    char *cursor;
};

static void string_character(void *context, int character)
{
    struct string_output *output = context;

    if (character < IOP_FORMAT_BEGIN)
    {
        *output->cursor++ = (char)character;
    }
    else if (character == IOP_FORMAT_END)
    {
        *output->cursor = 0;
    }
}

int vsprintf(char *destination, const char *format, void *arguments)
{
    struct string_output output =
    {
        .cursor = destination,
    };

    return iop_format(string_character, &output, format, arguments);
}

int sprintf(char *destination, const char *format, ...)
{
    int result;
    va_list arguments;
    va_start(arguments, format);
    result = vsprintf(destination, format, (void *)arguments);
    va_end(arguments);
    return result;
}

void *_wmemcopy(void *destination, const void *source, usize count)
{
    return memcpy(destination, source, count);
}

void *_wmemset(void *destination, int value, usize count)
{
    u32 word = (u32)value;
    u8 *out = destination;

    while (count >= 4)
    {
        *(u32 *)out = word;
        out += 4;
        count -= 4;
    }

    while (count-- != 0)
    {
        *out++ = (u8)word;
    }

    return destination;
}

int sysclib_unsupported()
{
    return -1;
}

int _start(MAYBE_UNUSED int argc, MAYBE_UNUSED char **argv)
{
    for (int index = 0; index < 256; ++index)
    {
        ctype_storage[index + 1] = (u8)classify(index);
    }

    int sysclib_result = iop_register_library_entries(iop_sysclib_exports());
    int stdio_result = iop_register_library_entries(iop_sysclib_stdio_exports());

    if (sysclib_result != 0 || stdio_result != 0)
    {
        log_error("registration failed: sysclib=%d stdio=%d",
                  sysclib_result, stdio_result);
        return IOP_MODULE_NON_RESIDENT;
    }

    log_info("C library exports ready");
    return IOP_MODULE_RESIDENT;
}
