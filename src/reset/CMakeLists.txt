# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

if(TEALBIOS_CPU STREQUAL "ee")
    # Link at the final ROM address so EE-local relocations are resolved before
    # extracting the payload, which the IOP build embeds in RESET. EE reset code
    # must stay in .text.reset.ee and cannot refer to IOP-side linker symbols.
    set(EE_LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/linker.ld")
    add_custom_command(
        OUTPUT "${EE_LINKER_SCRIPT}"
        COMMAND "${CMAKE_ASM_COMPILER}" -E -P -x c
                "-I${TEALBIOS_SOURCE_ROOT}/include"
                "${CMAKE_CURRENT_SOURCE_DIR}/ee.ld.S" -o "${EE_LINKER_SCRIPT}"
        DEPENDS ee.ld.S "${TEALBIOS_SOURCE_ROOT}/include/reset/layout.h"
        VERBATIM
    )
    add_custom_target(ee_reset_linker DEPENDS "${EE_LINKER_SCRIPT}")
    add_executable(ee_reset ee.S)
    set_target_properties(ee_reset PROPERTIES SUFFIX ".elf"
        LINK_DEPENDS "${EE_LINKER_SCRIPT}")
    add_dependencies(ee_reset ee_reset_linker)
    target_include_directories(ee_reset PRIVATE "${TEALBIOS_SOURCE_ROOT}/include")
    target_link_options(ee_reset PRIVATE -nostdlib "-Wl,-T,${EE_LINKER_SCRIPT}")
    add_custom_command(
        OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ee.bin"
        COMMAND "${CMAKE_OBJCOPY}" -O binary --only-section=.reset.ee
                "$<TARGET_FILE:ee_reset>" "${CMAKE_CURRENT_BINARY_DIR}/ee.bin"
        DEPENDS ee_reset
        VERBATIM
    )
    add_custom_target(ee_reset_bin ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/ee.bin")
    return()
endif()

set(RESET_INCLUDE_DIR "${TEALBIOS_SOURCE_ROOT}/include")
set(RESET_LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/linker.ld")

# The linker script shares the reset addresses with the assembly sources.
add_custom_command(
    OUTPUT "${RESET_LINKER_SCRIPT}"
    COMMAND "${CMAKE_ASM_COMPILER}" -E -P -x c
            "-I${RESET_INCLUDE_DIR}"
            "${CMAKE_CURRENT_SOURCE_DIR}/linker.ld.S"
            -o "${RESET_LINKER_SCRIPT}"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/linker.ld.S"
        "${RESET_INCLUDE_DIR}/reset/layout.h"
    COMMENT "Preprocessing the reset linker script"
    VERBATIM
)
add_custom_target(reset_linker_script DEPENDS "${RESET_LINKER_SCRIPT}")

# The EE compiler's ELF ABI differs from the IOP compiler's. Embed the linked
# EE section as bytes instead of asking the IOP linker to merge incompatible ELFs.
set(EE_WRAPPER "${CMAKE_CURRENT_BINARY_DIR}/ee_payload.S")
file(CONFIGURE OUTPUT "${EE_WRAPPER}" CONTENT
".section .text.reset.ee, \"ax\"
.balign 16
.globl _ee_start
_ee_start:
.incbin \"@TEALBIOS_EE_RESET_BINARY@\"
" @ONLY)
set_source_files_properties("${EE_WRAPPER}" PROPERTIES
    OBJECT_DEPENDS "${TEALBIOS_EE_RESET_BINARY}")
add_executable(reset start.S iop.S "${EE_WRAPPER}")
set_target_properties(reset PROPERTIES
    SUFFIX ".elf"
    LINK_DEPENDS "${RESET_LINKER_SCRIPT}"
)
add_dependencies(reset reset_linker_script)
target_include_directories(reset PRIVATE "${RESET_INCLUDE_DIR}")
target_link_options(reset PRIVATE
    -nostdlib
    "-Wl,-T,${RESET_LINKER_SCRIPT}"
    "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/reset.map"
)

add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/reset.bin"
    COMMAND "${CMAKE_OBJCOPY}" -O binary
            "$<TARGET_FILE:reset>" "${CMAKE_CURRENT_BINARY_DIR}/reset.bin"
    DEPENDS reset
    COMMENT "Generating the reset binary"
    VERBATIM
)
add_custom_target(reset_bin ALL
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/reset.bin"
)
