# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# Host-side unit tests and IOP module verifiers. They use only the project's
# own sources and build outputs. Run them after a build:
#   ctest --preset debug

set(module_dir "${PROJECT_BINARY_DIR}/modules")
set(iop_sources "${PROJECT_SOURCE_DIR}/src/iop")
set(iop_shared "${PROJECT_SOURCE_DIR}/src/iop/shared")

# Every IOP module named in abi.json, as staged IRX paths.
set(abi_manifest "${iop_sources}/abi.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${abi_manifest}")
file(READ "${abi_manifest}" abi)
string(JSON abi_module_count LENGTH "${abi}" modules)
math(EXPR abi_last_module "${abi_module_count} - 1")
set(iop_modules "")
foreach(index RANGE ${abi_last_module})
    string(JSON module MEMBER "${abi}" modules ${index})
    string(TOUPPER "${module}" module)
    list(APPEND iop_modules "${module_dir}/${module}.irx")
endforeach()

# Host C tests compile module sources directly with the host compiler.
function(tealbios_add_host_test name)
    cmake_parse_arguments(test "" "" "SOURCES;ARGS" ${ARGN})
    add_executable(${name} ${name}.c ${test_SOURCES})
    set_target_properties(${name} PROPERTIES
        C_STANDARD 23 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_include_directories(${name} PRIVATE "${PROJECT_SOURCE_DIR}/include")
    # Tests rely on assert(), so NDEBUG is undefined in every build type.
    target_compile_options(${name} PRIVATE -O0 -g -UNDEBUG -Wall -Wextra -Werror)
    add_test(NAME ${name} COMMAND ${name} ${test_ARGS})
endfunction()

tealbios_add_host_test(test_loadcore_core
    SOURCES "${iop_sources}/loadcore/core.c")
tealbios_add_host_test(test_loadcore_executable
    SOURCES "${iop_sources}/loadcore/executable.c" "${iop_shared}/irx_loader.c"
    ARGS ${iop_modules})
tealbios_add_host_test(test_mcman_ecc
    SOURCES "${iop_sources}/mcman/ecc.c")
tealbios_add_host_test(test_sysmem_allocator
    SOURCES "${iop_sources}/sysmem/allocator.c")
tealbios_add_host_test(test_shared_irx_loader
    SOURCES "${iop_shared}/irx_loader.c"
    ARGS ${iop_modules})
tealbios_add_host_test(test_shared_boot_plan
    SOURCES "${iop_shared}/boot_plan.c" "${iop_shared}/rom_image.c"
    ARGS "${PROJECT_BINARY_DIR}/TealBios.bin")
tealbios_add_host_test(test_shared_reset_data
    SOURCES "${iop_shared}/reset_data.c")
tealbios_add_host_test(test_vblank)
tealbios_add_host_test(test_ee_runtime_arithmetic
    SOURCES "${PROJECT_SOURCE_DIR}/src/ee/runtime/arithmetic.c")

# Python tests. Bytecode caches are disabled to keep the source tree clean.
function(tealbios_add_python_test name script)
    add_test(NAME ${name}
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/${script}" ${ARGN}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    set_tests_properties(${name} PROPERTIES ENVIRONMENT PYTHONDONTWRITEBYTECODE=1)
endfunction()

tealbios_add_python_test(check_assembly check_assembly.py)
tealbios_add_python_test(test_bake_icons test_bake_icons.py)
tealbios_add_python_test(test_rom_pack test_rom_pack.py)
tealbios_add_python_test(test_release_notes test_release_notes.py)
tealbios_add_python_test(test_site test_site.py)
tealbios_add_python_test(test_vram_layout test_vram_layout.py)
tealbios_add_python_test(verify_abi verify_abi.py "${module_dir}")

foreach(module IN ITEMS
        adddrv cdvdfsv eesync fileio heaplib igreeting ioman loadfile mcman
        mcserv modload padman reboot romdrv sifcmd sifinit ssbusc stdio
        sysclib threadman)
    string(TOUPPER "${module}" upper)
    tealbios_add_python_test(verify_${module} verify_${module}.py
        "${module_dir}/${upper}.irx")
endforeach()
tealbios_add_python_test(verify_timeman verify_timeman.py
    "${module_dir}/TIMEMANP.irx" "${module_dir}/TIMEMANI.irx")
