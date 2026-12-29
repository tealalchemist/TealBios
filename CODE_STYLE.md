# Code style

These rules apply to all C and C++ in TealBios. Code that predates a rule is
converted when it is touched.

## Files

- C components use `.c` and `.h`. OSDSYS is C++ throughout and uses `.cpp` and
  `.hpp`.
- Every source file starts with SPDX headers:

  ```c
  // SPDX-FileCopyrightText: 2026 Teal Alchemist
  // SPDX-License-Identifier: MIT-0
  ```

- Headers use `#pragma once`.
- Include headers relative to `include/`, with angle brackets:
  `#include <iop/shared/boot_plan.h>`, never `#include "boot_plan.h"`.
  Generated headers follow the same rule.

## EE libraries

- `ee_runtime` holds the C runtime functions GCC may call on its own, such
  as `memcpy` and `memset`. Its code makes no syscalls and keeps no state, so
  the kernel can call it, including from exception handlers.
- `ee_shared` holds code for EE programs that run under the kernel. It may
  make syscalls, so the kernel must not link it.

## Layout

- Each component under `src/<cpu>/` keeps its headers in the matching
  `include/<cpu>/` directory.
- A component compiles only its own sources and its processor's `shared/`
  sources, never another component's. Code needed by more than one component
  moves to `shared/`.
- An IOP module owns the headers for the libraries it exports, one per
  library and named after it: SYSMEM exports `<iop/sysmem/sysmem.h>`. Its
  other headers are internal to it. The few exceptions, such as INTRMAN's
  syscall selectors, are listed in `tests/verify_abi.py`, which enforces
  this rule.
- Firmware never includes, links or copies PS2SDK headers, libraries or
  sources. PS2SDK tools may be used by the build.

## Formatting

- Indent with 4 spaces. No tabs.
- Keep lines within 120 columns.
- Put opening braces on their own line (Allman style), for functions,
  control statements, types and initializers alike.
- Always brace the body of `if`, `else`, `for` and `while`, even for a
  single statement. Never put a body on the same line as its statement.

## Paragraphs

Read a function as paragraphs: each group of lines between blank lines does
one step of the work.

- Put a blank line before every control statement (`if`, `for`, `while`,
  `switch`) and after its closing brace. This holds even when the line above
  computes its condition. There is no blank line at the start or end of a
  block, and none before an `else`. A `break;` that ends a `case` counts as
  a statement, so it is separated from a block above it like any other.
- Put a blank line before and after a statement with a braced block that
  spans several lines, such as a multi-line initializer or a lambda. A call
  or expression that only wraps onto a second line stays with its
  paragraph.
- Keep the lines of one step together, and start a new paragraph when the
  step changes: declaring outputs, computing a decision, building a value,
  acting on it.

```c
u32 first = 0;
u32 second = 0;

const bool sampled = sample_status(&first, &second);
const bool changed = first != packet.first || second != packet.second;
const bool publish = sampled && (publish_first || changed);

if (publish)
{
    u32 next = sequence + 1;

    if (next == 0)
    {
        next = 2;
    }

    struct iop_sif_dma_transfer transfer =
    {
        .source = &packet,
        .destination = (void *)(uptr)(destination + (next & 1) * sizeof(packet)),
        .size = sizeof(packet),
        .attributes = 0,
    };

    dma_id = iop_sif_set_dma(&transfer, 1);

    if (dma_id != 0)
    {
        sequence = next;
    }
}
```

## Conditions

- Don't use the ternary operator. Use `if` and `else`. To pick a value,
  give the variable its default and override it, even if it can no longer be
  `const`:

  ```c
  u32 amount = remaining;

  if (remaining > chunk_size)
  {
      amount = chunk_size;
  }
  ```
- Keep each `if`, `while` or `for` test on one line. When a test doesn't fit,
  split it into named `bool` locals; those may span lines.

```c
const bool count_valid = request->count != 0 && request->count <= limit;
const bool range_valid = request->sector <= 0xffffffffu - (request->count - 1);
if (!count_valid || !range_valid)
{
    return 0;
}
```

- A named `bool` evaluates every operand. When a later test is only safe or
  meaningful after an earlier one, such as an index check before an array
  access, or a call with side effects (MMIO, RPC, loading a module), keep
  that order with separate `if` statements instead.

```c
if (!EnsureSio2ManLoaded(m_sif, loadfile, loadfile_buffer))
{
    return false;
}

if (!LoadIopModule(m_sif, loadfile, loadfile_buffer, "rom0:MCMAN"))
{
    return false;
}
```

- Use a `switch` to compare one value against three or more constants, or
  against two with an `else` for the rest. This also applies to a run of
  early-return `if`s. Two tests in a row with nothing else are fine as `if`s.
  Switch on a computed value once instead of repeating it in each test.

```c
switch (result & 3)
{
case IOP_MODULE_NON_RESIDENT:
    ...
    break;
case IOP_MODULE_REMOVABLE:
    ...
    break;
default:
    ...
    break;
}
```

## Initializers

- Initialize structs with designated fields, one per line, in declaration
  order. This applies to tables too. Keep zero fields that are spelled out
  when every entry in a table lists them, so the rows read alike.

```c
static struct iop_device tty_device =
{
    .name = "tty",
    .type = 1,
    .version = 1,
    .description = "CONSOLE",
    .operations = &tty_operations,
};
```

- In C++, a braced value passed straight to a function can't be written this
  way. Declare it as a named local first and pass that.
- Plain arrays (bytes, lookup tables, string lists) and C++ classes with
  constructors stay positional.

## Functions

- Write an empty parameter list as `()`, not `(void)`, in C as in C++. All C
  here is C23, where `int f()` declares a function that takes no arguments.
  This includes function pointer types: `void (*callback)()`.
- Copy and clear memory with `memcpy` and `memset`, not hand-written byte
  loops. IOP modules import them from SYSCLIB through
  `<iop/sysclib/sysclib.h>`; EE code declares them with
  `<ee/shared/memory.h>`. Modules that run before SYSCLIB is loaded
  (IOPBOOT, UDNL, LOADCORE) keep their own loops.

## Attributes

- Mark unused parameters and variables `MAYBE_UNUSED` (from
  `<common/compiler.h>`) on the declaration, instead of casting them to
  `void`.

```c
static void receive_bind(void *packet_data, MAYBE_UNUSED void *argument)
```

## Assembly

- Write only real machine instructions, in `.S` files and in inline `asm`.
  Don't use assembler pseudo-instructions, including single-instruction
  aliases:

  | Instead of        | Write                           |
  |-------------------|---------------------------------|
  | `nop`             | `sll $zero, $zero, 0`           |
  | `move $a0, $v0`   | `or $a0, $v0, $zero`            |
  | `b label`         | `beq $zero, $zero, label`       |
  | `bal label`       | `bgezal $zero, label`           |
  | `beqz $t0, label` | `beq $t0, $zero, label`         |
  | `bnez $t0, label` | `bne $t0, $zero, label`         |
  | `li $t0, 5`       | `addiu $t0, $zero, 5`           |
  | `li $t0, 0xffff`  | `ori $t0, $zero, 0xffff`        |
  | `li $t0, 0x18001` | `lui $t0, 0x1` then `ori $t0, $t0, 0x8001` |
  | `la $t0, symbol`  | `lui $t0, %hi(symbol)` then `addiu $t0, $t0, %lo(symbol)` (EE: `daddiu`) |

  A macro like `li` or `la` can expand to two instructions. In a branch
  delay slot only the first executes on the taken path, and the source
  doesn't show it.
- Start every file with `.set noreorder` and `.set nomacro`, so the
  assembler neither fills delay slots nor expands macros. Delay slots are
  written out explicitly.
- In inline `asm`, put one instruction per string literal, each ending in
  `\n\t` except the last, with the operands on the following line. A
  template with more than one instruction starts with `.set push`,
  `.set noreorder` and `.set nomacro` and ends with `.set pop`, so the
  assembler emits it exactly as written, as in a `.S` file:

  ```c
  __asm__ volatile(".set push\n\t"
                   ".set noreorder\n\t"
                   ".set nomacro\n\t"
                   "mtc0 %0, $12\n\t"
                   "sync.p\n\t"
                   ".set pop"
                   :: "r"(value) : "memory");
  ```

- Use the helpers in `include/<cpu>/hw/cop0.h` for coprocessor 0 registers
  rather than writing `mfc0` and `mtc0` inline. Add a helper there for a
  register that has none.
- Use `ee_mmio_write128` and `ee_fifo_write` in `include/ee/hw/mmio.h` for
  128-bit stores to hardware, rather than writing `lq` and `sq` inline.
- Name constants in inline `asm` through operands rather than writing the
  number: `"addiu $v0, $zero, %[number]" :: [number] "i"(IOP_SYSCALL_SCHEDULE)`.
- Headers included from assembly hold only `#define`s, so the assembler's
  preprocessor can read them. Put the definitions assembly needs in their
  own header (`cop0_regs.h`, `thread_layout.h`) and include it from the C
  header, rather than using `__ASSEMBLER__` guards.
- `tests/check_assembly.py` enforces these rules in `.S` files and inline
  `asm`.

## Naming

- C: `snake_case` for functions, variables and types; `UPPER_CASE` for
  macros and enum constants.
- C++ (OSDSYS): `PascalCase` for types, functions and `enum class` values;
  `m_` prefix on data members; `snake_case` for locals and `constexpr`
  constants.
- Name codes, bit flags and hardware values instead of writing bare numbers.
  Use the address helpers in `<ee/hw/addresses.h>` and `<iop/hw/addresses.h>`
  (`ee_uncached`, `ee_kseg1`, `ee_physical`, `iop_physical`) and
  `ALIGN_UP` / `ALIGN_DOWN` from `<common/bit.h>` rather than masks.

## Comments

- Comments say why code does what it does: a hardware quirk, a
  compatibility case, a spec reference. Don't restate the code.
- Don't commit guesses as comments. Investigate behavior that can't be
  explained yet, and comment it once it's understood.

## OSD design

- Never show a state with colour alone. Pair it with a shape, an icon, text
  or brightness, so it still reads for colour-blind players and under High
  Contrast.
- Motion that isn't a direct response to input should check
  `OsdReducedMotion()`, and eased movement should go through `OsdApproach`.
