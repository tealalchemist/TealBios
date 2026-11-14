# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# Reusable IOP implementations shared by IRX modules belong here, with their
# headers in include/iop/shared/. Only log.c is built into this library. The
# other sources are compiled by each module or executable that uses them, so
# they get that target's flags: IRX modules need -mno-explicit-relocs, and
# IOPBOOT is linked at a fixed ROM address.
add_library(iop_shared STATIC log.c)
target_link_libraries(iop_shared PUBLIC tealbios_iop_base)
target_compile_options(iop_shared PRIVATE -Wall -Wextra -Werror -nostdinc)
target_compile_definitions(iop_shared PUBLIC
    $<$<CONFIG:Debug>:LOG_MIN_LEVEL=LOG_LEVEL_TRACE>)
