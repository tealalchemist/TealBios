# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# C runtime functions that GCC may call implicitly, such as memcpy. Code here
# makes no syscalls and keeps no state, so the kernel, including its exception
# handlers, can link it as well as every other EE program.
add_library(ee_runtime STATIC arithmetic.c memory.c)
target_link_libraries(ee_runtime PUBLIC tealbios_ee_base)
target_compile_options(ee_runtime PRIVATE -Wall -Wextra -Werror -nostdinc)

# GCC can turn the byte loops in memcpy and memset into calls to memcpy and
# memset, which would recurse. -Os keeps them small, as the IOP's are.
set_source_files_properties(memory.c PROPERTIES
    COMPILE_OPTIONS "-Os;-fno-tree-loop-distribute-patterns")
