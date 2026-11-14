/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

OUTPUT_FORMAT("elf32-littlemips")
OUTPUT_ARCH(mips:5900)
ENTRY(_start)

PHDRS
{
    image PT_LOAD FLAGS(7);
}

SECTIONS
{
    . = 0x00100000;
    .text : ALIGN(16) { *(.text.start) *(.text .text.*) } :image
    .rodata : ALIGN(16) { *(.rodata .rodata.*) } :image
    .data : ALIGN(16) { *(.data .data.* .sdata .sdata.*) } :image
    .bss (NOLOAD) : ALIGN(16)
    {
        *(.bss .bss.* .sbss .sbss.*) *(COMMON)
    } :image
    /DISCARD/ : { *(.reginfo .MIPS.abiflags .pdr .mdebug.* .gnu.attributes .comment) }
}
