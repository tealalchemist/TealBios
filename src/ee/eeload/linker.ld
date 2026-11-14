/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

OUTPUT_FORMAT("elf32-littlemips")
OUTPUT_ARCH(mips:5900)
ENTRY(_start)

SECTIONS
{
    . = 0x00082000;
    .text : { *(.text.start) *(.text .text.*) }
    .rodata : ALIGN(16) { *(.rodata .rodata.*) }
    .data : ALIGN(16) { *(.data .data.* .sdata .sdata.*) }
    .bss (NOLOAD) : ALIGN(64)
    {
        __bss_start = .;
        *(.bss .bss.* .sbss .sbss.*) *(COMMON)
        . = ALIGN(16);
        __bss_end = .;
    }
    ASSERT(__bss_end <= 0x00091280, "EELOAD overlaps the initial stack")
    __stack_bottom = 0x00091280;
    __arguments = 0x00093280;
    __heap_start = 0x00095630;
    _gp = 0x00099270;
    /DISCARD/ : { *(.reginfo .MIPS.abiflags .pdr .mdebug.* .gnu.attributes .comment) }
}
