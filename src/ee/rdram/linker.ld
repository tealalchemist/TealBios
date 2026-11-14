/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

OUTPUT_ARCH(mips)
ENTRY(_start)

SECTIONS
{
    . = 0x9fc41000;
    .text : ALIGN(16)
    {
        KEEP(*(.text.start))
        *(.text .text.*)
    }
    /DISCARD/ :
    {
        *(.data .data.*)
        *(.bss .bss.* COMMON)
        *(.comment)
        *(.note*)
        *(.MIPS.abiflags)
        *(.reginfo)
    }
}
