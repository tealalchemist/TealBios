/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

OUTPUT_ARCH(mips)
ENTRY(_start)

SECTIONS
{
    . = 0xbfc4a000;
    .text : ALIGN(16)
    {
        KEEP(*(.text.start))
        *(.text .text.*)
    }
    .rodata : ALIGN(16) { *(.rodata .rodata.*) }
    .data : ALIGN(16) { *(.data .data.*) }
    /DISCARD/ : { *(.bss .bss.* COMMON) *(.comment) *(.MIPS.abiflags) *(.reginfo) }
}

ASSERT(SIZEOF(.data) == 0, "IOPBOOT must not require initialized writable data")
