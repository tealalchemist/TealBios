# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# Generates a data module from its YAML description with tools/rom. The target
# is the output name in lower case, as for compiled modules.
#
#   tealbios_add_generated_module(<output> <generator> <source.yml> [ALWAYS])
#
# ALWAYS runs the generator on every build, for output that depends on more
# than the source, such as the build date. The generator writes only on change.
function(tealbios_add_generated_module output generator source)
    cmake_parse_arguments(PARSE_ARGV 3 module "ALWAYS" "" "")
    set(path "${CMAKE_CURRENT_BINARY_DIR}/${output}")
    string(TOLOWER "${output}" target)
    set(command "${Python3_EXECUTABLE}" "${TEALBIOS_SOURCE_ROOT}/tools/rom" ${generator}
        "${CMAKE_CURRENT_SOURCE_DIR}/${source}" --output "${path}" --force)
    set(inputs "${CMAKE_CURRENT_SOURCE_DIR}/${source}" "${TEALBIOS_SOURCE_ROOT}/tools/rom")

    if(module_ALWAYS)
        add_custom_target(${target} ALL
            COMMAND ${command}
            BYPRODUCTS "${path}"
            DEPENDS ${inputs}
            COMMENT "Checking ${output}"
            VERBATIM)
    else()
        add_custom_command(
            OUTPUT "${path}"
            COMMAND ${command}
            DEPENDS ${inputs}
            COMMENT "Generating ${output}"
            VERBATIM)
        add_custom_target(${target} ALL DEPENDS "${path}")
    endif()
endfunction()
