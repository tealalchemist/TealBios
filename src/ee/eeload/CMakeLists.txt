# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

set(linker_script "${CMAKE_CURRENT_SOURCE_DIR}/linker.ld")
add_executable(eeload_elf start.S main.c)
set_target_properties(eeload_elf PROPERTIES OUTPUT_NAME EELOAD SUFFIX ".elf"
    LINK_DEPENDS "${linker_script}")
target_link_libraries(eeload_elf PRIVATE ee_shared)
target_compile_options(eeload_elf PRIVATE -Os -Wall -Wextra -Werror -nostdinc)
target_link_options(eeload_elf PRIVATE -nostdlib "-Wl,-T,${linker_script}")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/EELOAD"
    COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:eeload_elf>"
            "${CMAKE_CURRENT_BINARY_DIR}/EELOAD"
    DEPENDS eeload_elf VERBATIM)
add_custom_target(eeload_bin ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/EELOAD")
