# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# Only the host-side converter is external; headers and layout are ours.
find_program(IOP_FIXUP NAMES iopfixup
    HINTS "${PS2DEV_ROOT}/ps2sdk/bin" REQUIRED)
set(IOP_MODULE_LINKER_SCRIPT "${TEALBIOS_SOURCE_ROOT}/cmake/linkers/iop-module.ld")
set(IOP_ABI_MANIFEST "${TEALBIOS_SOURCE_ROOT}/src/iop/abi.json")
set(IOP_ABI_GENERATOR "${TEALBIOS_SOURCE_ROOT}/tools/generate_iop_abi.py")

function(tealbios_add_iop_module target output_name)
    cmake_parse_arguments(module "EXPORTS" "" "SOURCES" ${ARGN})
    if(NOT module_SOURCES)
        message(FATAL_ERROR "${target}: SOURCES are required")
    endif()
    set(abi_source "${CMAKE_CURRENT_BINARY_DIR}/${target}_abi.S")
    add_custom_command(
        OUTPUT "${abi_source}"
        COMMAND "${Python3_EXECUTABLE}" "${IOP_ABI_GENERATOR}"
                --manifest "${IOP_ABI_MANIFEST}"
                --module "${target}"
                --output "${abi_source}"
        DEPENDS "${IOP_ABI_GENERATOR}" "${IOP_ABI_MANIFEST}"
        COMMENT "Generating ${output_name} import and export tables"
        VERBATIM
    )
    add_executable(${target}_elf "${abi_source}" ${module_SOURCES})
    set_target_properties(${target}_elf PROPERTIES
        OUTPUT_NAME "${output_name}" SUFFIX ".elf"
        LINK_DEPENDS "${IOP_MODULE_LINKER_SCRIPT}")
    target_link_libraries(${target}_elf PRIVATE iop_shared)
    target_compile_definitions(${target}_elf PRIVATE
        "LOG_COMPONENT=\"${output_name}\"")
    # -Os in every configuration. Explicit-reloc codegen can
    # produce HI/LO relocation sequences unsupported by the BIOS module loader.
    # No external include directories are permitted.
    target_compile_options(${target}_elf PRIVATE
        -Os -Wall -Wextra -Werror -nostdinc -msoft-float
        $<$<COMPILE_LANGUAGE:C>:-mno-explicit-relocs>)
    target_link_options(${target}_elf PRIVATE
        -nostdlib -Wl,-dc,-r "-Wl,-T,${IOP_MODULE_LINKER_SCRIPT}")

    set(stripped "${CMAKE_CURRENT_BINARY_DIR}/${output_name}.stripped.elf")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/${output_name}.irx")
    set(fixup_options --rb --irx1)
    if(NOT module_EXPORTS)
        list(APPEND fixup_options --allow-zero-text)
    endif()
    add_custom_command(
        OUTPUT "${output}"
        BYPRODUCTS "${stripped}"
        COMMAND "${CMAKE_OBJCOPY}" --strip-unneeded
                --remove-section=.pdr --remove-section=.comment
                --remove-section=.mdebug.abi32 --remove-section=.gnu.attributes
                "$<TARGET_FILE:${target}_elf>" "${stripped}"
        COMMAND "${IOP_FIXUP}" ${fixup_options}
                -o "${output}" "${stripped}"
        DEPENDS ${target}_elf "${IOP_FIXUP}"
        COMMENT "Converting ${output_name} to IRX1"
        VERBATIM
    )
    add_custom_target(${target} ALL DEPENDS "${output}")
endfunction()
