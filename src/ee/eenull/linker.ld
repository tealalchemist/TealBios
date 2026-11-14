/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

OUTPUT_ARCH(mips)
ENTRY(_start)
SECTIONS
{
    .text 0 : { *(.text.start) }
    /DISCARD/ : { *(*) }
}
