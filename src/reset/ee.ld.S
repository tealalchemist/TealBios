/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

#include <reset/layout.h>
#undef mips
OUTPUT_ARCH(mips)
ENTRY(_ee_start)
SECTIONS
{
    . = RESET_BASE + RESET_EE_START_OFFSET;
    .reset.ee : { KEEP(*(.text.reset.ee)) }
    /DISCARD/ : { *(.comment) *(.note*) *(.reginfo) *(.MIPS.abiflags) }
}
