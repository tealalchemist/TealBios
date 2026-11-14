# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

set(linker_script "${CMAKE_CURRENT_SOURCE_DIR}/linker.ld")

add_executable(eenull_elf start.S)
target_link_libraries(eenull_elf PRIVATE tealbios_ee_base)
set_target_properties(eenull_elf PROPERTIES OUTPUT_NAME EENULL SUFFIX ".elf"
    LINK_DEPENDS "${linker_script}")
target_link_options(eenull_elf PRIVATE -nostdlib "-Wl,-T,${linker_script}")

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/EENULL"
    COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:eenull_elf>"
            "${CMAKE_CURRENT_BINARY_DIR}/EENULL"
    DEPENDS eenull_elf
    VERBATIM)
add_custom_target(eenull_bin ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/EENULL")
