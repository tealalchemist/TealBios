# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# Low-level EE implementations such as GIF, GS, DMAC, and vsync belong here.
add_library(ee_shared STATIC
    cdvd.c fileio.c gif.c gs.c kernel.c loadfile.c log.c memory.c memory_card.c
    sif.c sif_command.c sif_rpc.c unaligned_read.c)
target_link_libraries(ee_shared PUBLIC tealbios_ee_base)
target_compile_options(ee_shared PRIVATE -Wall -Wextra -Werror -nostdinc)
target_compile_definitions(ee_shared PUBLIC
    $<$<CONFIG:Debug>:LOG_MIN_LEVEL=LOG_LEVEL_TRACE>)

# GCC can turn the byte loops in memcpy and memset into calls to memcpy and
# memset, which would recurse. -Os keeps them small, as the IOP's are.
set_source_files_properties(memory.c PROPERTIES
    COMPILE_OPTIONS "-Os;-fno-tree-loop-distribute-patterns")
