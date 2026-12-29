# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# Low-level EE implementations such as GIF, GS, DMAC, and vsync belong here.
# Code here may make syscalls, so the kernel must not link it.
add_library(ee_shared STATIC
    cdvd.c fileio.c gif.c gs.c kernel.c loadfile.c log.c
    sif.c sif_command.c sif_rpc.c unaligned_read.c)
target_link_libraries(ee_shared PUBLIC tealbios_ee_base ee_runtime)
target_compile_options(ee_shared PRIVATE -Wall -Wextra -Werror -nostdinc)
target_compile_definitions(ee_shared PUBLIC
    $<$<CONFIG:Debug>:LOG_MIN_LEVEL=LOG_LEVEL_TRACE>)
