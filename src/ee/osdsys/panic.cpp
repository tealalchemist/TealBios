// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#include <ee/osdsys/panic.hpp>

#include <ee/shared/kernel.h>

static void PrintDecimal(u32 value)
{
    char digits[11];
    usize position = sizeof(digits);

    do
    {
        digits[--position] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0);

    while (position != sizeof(digits))
    {
        char character[2] = {digits[position++], '\0'};
        ee_kernel_print(character);
    }
}

[[noreturn]] void PanicImpl(const char* file, u32 line,
                            const char* function, const char* message)
{
    ee_kernel_print("Panic! ");
    ee_kernel_print(message);
    ee_kernel_print("\n  at ");
    ee_kernel_print(function);
    ee_kernel_print(" (");
    ee_kernel_print(file);
    ee_kernel_print(":");
    PrintDecimal(line);
    ee_kernel_print(")\n");

    for (;;)
    {
        __asm__ volatile("sll $zero, $zero, 0");
    }
}
