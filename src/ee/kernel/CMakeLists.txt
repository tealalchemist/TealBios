# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

set(linker_script "${CMAKE_CURRENT_SOURCE_DIR}/linker.ld")
add_executable(kernel_elf start.S switch.S scheduler.c interrupt.c alarm.c crt.c)
target_sources(kernel_elf PRIVATE ee.c vu.c vu_init.S ipu.c sif_dma.c)
target_link_libraries(kernel_elf PRIVATE tealbios_ee_base ee_runtime)
set_target_properties(kernel_elf PROPERTIES OUTPUT_NAME KERNEL SUFFIX ".elf"
    LINK_DEPENDS "${linker_script}")
target_link_options(kernel_elf PRIVATE -nostdlib "-Wl,-T,${linker_script}")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/KERNEL"
    COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:kernel_elf>"
            "${CMAKE_CURRENT_BINARY_DIR}/KERNEL"
    DEPENDS kernel_elf VERBATIM)
add_custom_target(kernel_bin ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/KERNEL")
