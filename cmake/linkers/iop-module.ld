/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

OUTPUT_ARCH(mips)
ENTRY(_start)

/* Relocatable input for iopfixup. No runtime or SDK objects are linked. */
SECTIONS
{
    . = 0;
    .text : ALIGN(16)
    {
        /* Keep module entry code ahead of import/export tables. Some BIOS
           LOADCORE revisions expect registered tables at a nonzero offset. */
        *(.text.iop_id)
        *(.text.iop_entry)
        *(.text .text.*)
    }
    .rodata : ALIGN(16) { *(.rodata .rodata.*) }
    .data : ALIGN(16) { *(.data .data.* .sdata .sdata.*) }
    _gp = ALIGN(16) + 0x7ff0;
    .bss : ALIGN(16)
    {
        *(.bss .bss.* .sbss .sbss.*) *(COMMON)
        __iop_module_end = .;
    }
    /DISCARD/ : { *(.reginfo .MIPS.abiflags .pdr .mdebug.* .gnu.attributes .comment) }
}
