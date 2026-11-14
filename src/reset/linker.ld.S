/* SPDX-FileCopyrightText: 2026 Teal Alchemist */
/* SPDX-License-Identifier: MIT-0 */

#include <reset/layout.h>

// GCC predefines `mips`; do not let it rewrite OUTPUT_ARCH(mips) to
// OUTPUT_ARCH(1) while preprocessing this linker script.
#undef mips

OUTPUT_ARCH(mips)
ENTRY(_start)

SECTIONS
{
  . = RESET_BASE;

  .reset.dispatch :
  {
    KEEP(*(.text.reset))
  }

  . = RESET_BASE + RESET_EE_START_OFFSET;

  .reset.ee :
  {
    KEEP(*(.text.reset.ee))
  }

  . = RESET_BASE + RESET_IOP_START_OFFSET;

  .reset.iop :
  {
    KEEP(*(.text.reset.iop))
  }

  // RESET's ROMDIR size is also the byte offset of ROMDIR itself.  Emit the
  // complete structural slot even when the executable code is smaller.
  . = RESET_BASE + RESET_SIZE - 4;
  .reset.end :
  {
    LONG(0)
  }

  /DISCARD/ :
  {
    *(.comment)
    *(.note*)
    *(.reginfo)
    *(.MIPS.abiflags)
  }
}

ASSERT(. <= RESET_BASE + RESET_SIZE, "RESET exceeds its ROM slot")
