# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

set(RDRAM_LINKER_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/linker.ld")

add_executable(rdram_elf start.S)
set_target_properties(rdram_elf PROPERTIES
    OUTPUT_NAME RDRAM
    SUFFIX ".elf"
    LINK_DEPENDS "${RDRAM_LINKER_SCRIPT}")
target_link_options(rdram_elf PRIVATE
    -nostdlib
    "-Wl,-T,${RDRAM_LINKER_SCRIPT}"
    "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/RDRAM.map")

add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/RDRAM"
    COMMAND "${CMAKE_OBJCOPY}" -O binary
            "$<TARGET_FILE:rdram_elf>" "${CMAKE_CURRENT_BINARY_DIR}/RDRAM"
    DEPENDS rdram_elf
    VERBATIM)
add_custom_target(rdram_bin ALL
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/RDRAM")
