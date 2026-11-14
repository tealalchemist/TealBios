# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

include("${TEALBIOS_SOURCE_ROOT}/cmake/IopModule.cmake")
# Shared sources that modules compile with their own flags.
set(IOP_SHARED_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared")
add_subdirectory(shared)

# Module directories, in the order of cmake/Modules.cmake.
include("${TEALBIOS_SOURCE_ROOT}/cmake/Modules.cmake")
tealbios_module_directories(TEALBIOS_IOP_MODULES module_directories)

foreach(directory IN LISTS module_directories)
    add_subdirectory(${directory})
endforeach()
