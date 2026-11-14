/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

OUTPUT_FORMAT("elf32-littlemips")
OUTPUT_ARCH(mips:5900)
ENTRY(_start)
SECTIONS
{
    . = 0x80000000;
    .vectors : { *(.text.vectors) }
    . = 0x80001000;
    .text : { *(.text.start) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }
    .kernel_thread_state (NOLOAD) : ALIGN(16)
    {
        kernel_thread_state_start = .;
        *(.kernel_thread_state)
        kernel_thread_state_end = .;
    }
    .kernel_dma_buffer (NOLOAD) : ALIGN(16) { *(.kernel_dma_buffer) }
    .kernel_interrupt_stack (NOLOAD) : ALIGN(16) { *(.kernel_interrupt_stack) }
    ASSERT(ADDR(.kernel_interrupt_stack) + SIZEOF(.kernel_interrupt_stack) <= 0x80080000,
           "Kernel runtime state overlaps the EE user area")
    /DISCARD/ : { *(.reginfo .MIPS.abiflags .pdr .mdebug.* .gnu.attributes .comment) }
}
