# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# File-producing copies recover deleted staged files without relinking modules.
function(tealbios_stage_module name source producer)
    set(output "${PROJECT_BINARY_DIR}/modules/${name}")
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${PROJECT_BINARY_DIR}/modules"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${source}" "${output}"
        DEPENDS "${source}" ${producer}
        COMMENT "Staging ${name}"
        VERBATIM
    )
    set_property(GLOBAL APPEND PROPERTY TEALBIOS_STAGED_MODULES "${output}")
endfunction()
