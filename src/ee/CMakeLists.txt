# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

add_subdirectory(runtime)
add_subdirectory(shared)

# EE executables, in the order of cmake/Modules.cmake.
include("${TEALBIOS_SOURCE_ROOT}/cmake/Modules.cmake")
tealbios_module_directories(TEALBIOS_EE_MODULES module_directories)

foreach(directory IN LISTS module_directories)
    add_subdirectory(${directory})
endforeach()
