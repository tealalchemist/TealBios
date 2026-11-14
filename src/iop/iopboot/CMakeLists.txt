# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

set(IOPBOOT_LINKER_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/linker.ld")

add_executable(iopboot
    start.S
    main.c
    "${IOP_SHARED_SOURCE_DIR}/rom_image.c"
    "${IOP_SHARED_SOURCE_DIR}/boot_plan.c"
    "${IOP_SHARED_SOURCE_DIR}/irx_loader.c"
    "${IOP_SHARED_SOURCE_DIR}/bootstrap.c"
    "${IOP_SHARED_SOURCE_DIR}/reset_processor.S")
set_target_properties(iopboot PROPERTIES
    SUFFIX ".elf"
    LINK_DEPENDS "${IOPBOOT_LINKER_SCRIPT}")
target_link_libraries(iopboot PRIVATE tealbios_iop_base)
target_compile_options(iopboot PRIVATE -Os)
target_link_options(iopboot PRIVATE
    -nostdlib
    "-Wl,-T,${IOPBOOT_LINKER_SCRIPT}"
    "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/IOPBOOT.map")

add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/IOPBOOT.bin"
    COMMAND "${CMAKE_OBJCOPY}" -O binary "$<TARGET_FILE:iopboot>"
            "${CMAKE_CURRENT_BINARY_DIR}/IOPBOOT.bin"
    DEPENDS iopboot
    VERBATIM)
add_custom_target(iopboot_bin ALL
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/IOPBOOT.bin")
