# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

function(tealbios_add_font_atlas target config font_file)
    cmake_parse_arguments(FONT "EXTERNAL_PIXELS" "INCLUDE_PREFIX" "SPRITES" ${ARGN})
    if(NOT FONT_INCLUDE_PREFIX)
        message(FATAL_ERROR "${target}: INCLUDE_PREFIX is required")
    endif()
    # The header goes under a generated include root that mirrors include/, so
    # it is included as <${FONT_INCLUDE_PREFIX}/${target}.h>.
    set(output_dir "${CMAKE_CURRENT_BINARY_DIR}/fonts")
    set(include_root "${CMAKE_BINARY_DIR}/generated/include")
    set(include_name "${FONT_INCLUDE_PREFIX}/${target}.h")
    set(output_bin "${output_dir}/${target}.bin")
    set(output_header "${include_root}/${include_name}")
    set(output_source "${output_dir}/${target}.c")
    set(generator_options "")
    if(FONT_EXTERNAL_PIXELS)
        list(APPEND generator_options --external-pixels)
    endif()
    add_custom_command(
        OUTPUT "${output_bin}" "${output_header}" "${output_source}"
        COMMAND "${Python3_EXECUTABLE}" "${TEALBIOS_SOURCE_ROOT}/tools/font"
                "${config}" --output-bin "${output_bin}"
                --output-header "${output_header}"
                --output-source "${output_source}"
                --symbol "${target}_pixels"
                --include-name "${include_name}"
                ${generator_options}
        DEPENDS "${TEALBIOS_SOURCE_ROOT}/tools/font" "${config}" "${font_file}" ${FONT_SPRITES}
        COMMENT "Rasterizing ${target} font atlas"
        VERBATIM
    )
    add_custom_target(${target}_font
        DEPENDS "${output_bin}" "${output_header}" "${output_source}")
    set(${target}_FONT_BINARY "${output_bin}" PARENT_SCOPE)
    set(${target}_FONT_HEADER "${output_header}" PARENT_SCOPE)
    set(${target}_FONT_SOURCE "${output_source}" PARENT_SCOPE)
    set(${target}_FONT_INCLUDE_DIR "${include_root}" PARENT_SCOPE)
endfunction()
