# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

cmake_minimum_required(VERSION 4.0.0)
project(TealBios LANGUAGES NONE)

set(PS2DEV_ROOT "/usr/local/ps2dev" CACHE PATH "PS2DEV toolchain installation")
set(TEALBIOS_INTRO_AUDIO_BANK "" CACHE FILEPATH "Optional override sound bank including the startup cue")
option(TEALBIOS_BUILD_TESTS "Build host-side tests and register them with CTest" ON)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
include(ExternalProject)
include(cmake/StageModule.cmake)
include(cmake/Modules.cmake)

# Each processor needs its own compiler configuration and CMake cache.
foreach(cpu IN ITEMS ee iop)
    set(cpu_args "")
    if(cpu STREQUAL "iop")
        list(APPEND cpu_args
            "-DTEALBIOS_EE_RESET_BINARY=${PROJECT_BINARY_DIR}/ee/reset/ee.bin")
        set(reset_byproduct
            "${PROJECT_BINARY_DIR}/iop/reset/reset.bin"
            "${PROJECT_BINARY_DIR}/iop/romver/ROMVER"
            "${PROJECT_BINARY_DIR}/iop/verstr/VERSTR")
        set(modules TEALBIOS_IOP_MODULES)
    else()
        set(reset_byproduct "${PROJECT_BINARY_DIR}/ee/reset/ee.bin")
        set(modules TEALBIOS_EE_MODULES)
    endif()

    set(module_byproducts "")

    foreach(entry IN LISTS ${modules})
        tealbios_module_entry("${entry}" name path)
        list(APPEND module_byproducts "${PROJECT_BINARY_DIR}/${cpu}/${cpu}/${path}")
    endforeach()

    ExternalProject_Add(${cpu}
        SOURCE_DIR "${PROJECT_SOURCE_DIR}/src"
        BINARY_DIR "${PROJECT_BINARY_DIR}/${cpu}"
        CMAKE_ARGS
            "-DCMAKE_TOOLCHAIN_FILE=${PROJECT_SOURCE_DIR}/cmake/toolchains/${cpu}.cmake"
            "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
            "-DPS2DEV_ROOT=${PS2DEV_ROOT}"
            "-DPython3_EXECUTABLE=${Python3_EXECUTABLE}"
            "-DTEALBIOS_CPU=${cpu}"
            ${cpu_args}
        BUILD_ALWAYS TRUE
        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS ${reset_byproduct} ${module_byproducts}
    )
endforeach()
# RESET embeds the separately assembled EE payload in the shared ROM image.
add_dependencies(iop ee)
add_custom_target(reset DEPENDS iop)
add_subdirectory(res)

tealbios_stage_module(RESET.bin "${PROJECT_BINARY_DIR}/iop/reset/reset.bin" iop)

foreach(name IN ITEMS ROMVER VERSTR)
    string(TOLOWER "${name}" directory)
    tealbios_stage_module(${name} "${PROJECT_BINARY_DIR}/iop/${directory}/${name}" iop)
    add_custom_target(${directory} DEPENDS "${PROJECT_BINARY_DIR}/modules/${name}")
endforeach()

# Each built module is staged under its ROM name and gets a target of the same
# name in lower case, such as igreeting or osdsys_headless.
foreach(cpu IN ITEMS iop ee)
    string(TOUPPER "${cpu}" cpu_upper)

    foreach(entry IN LISTS TEALBIOS_${cpu_upper}_MODULES)
        tealbios_module_entry("${entry}" name path)
        tealbios_stage_module(${name} "${PROJECT_BINARY_DIR}/${cpu}/${cpu}/${path}" ${cpu})
        string(REGEX REPLACE "\\.[^.]*$" "" module_target "${name}")
        string(TOLOWER "${module_target}" module_target)
        string(REPLACE "-" "_" module_target "${module_target}")
        add_custom_target(${module_target} DEPENDS "${PROJECT_BINARY_DIR}/modules/${name}")
    endforeach()
endforeach()

tealbios_stage_module(OSDINTRO "${PROJECT_BINARY_DIR}/res/OSDINTRO" osdintro)
tealbios_stage_module(OSDICONS "${PROJECT_BINARY_DIR}/res/OSDICONS" osdicons)
set(rom_manifest "${PROJECT_SOURCE_DIR}/res/manifest.yml")
if(TEALBIOS_INTRO_AUDIO_BANK)
    tealbios_stage_module(OSDSOUND "${TEALBIOS_INTRO_AUDIO_BANK}" "")
else()
    tealbios_stage_module(OSDSOUND "${PROJECT_BINARY_DIR}/res/OSDSOUND" osdsound)
endif()
get_property(staged_modules GLOBAL PROPERTY TEALBIOS_STAGED_MODULES)
add_custom_target(modules ALL DEPENDS ${staged_modules})

# Standalone image assembled exclusively from staged project modules.
configure_file(res/fonts/zen-maru-gothic/OFL.txt
    ZenMaruGothic-OFL.txt COPYONLY)
add_custom_command(
    OUTPUT "${PROJECT_BINARY_DIR}/TealBios.bin"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/rom"
            pack "${rom_manifest}"
            --module-dir "${PROJECT_BINARY_DIR}/modules"
            --output "${PROJECT_BINARY_DIR}/TealBios.bin" --force
    DEPENDS ${staged_modules} modules
            "${rom_manifest}"
            "${PROJECT_SOURCE_DIR}/tools/rom"
    VERBATIM
)
add_custom_target(rom_image ALL DEPENDS "${PROJECT_BINARY_DIR}/TealBios.bin")

# Headless image: the same ROM with the menu replaced by a disc booter that
# reports failures as a screen color. See the variants in res/manifest.yml.
add_custom_command(
    OUTPUT "${PROJECT_BINARY_DIR}/TealBios-headless.bin"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/rom"
            pack "${rom_manifest}" --variant headless
            --module-dir "${PROJECT_BINARY_DIR}/modules"
            --output "${PROJECT_BINARY_DIR}/TealBios-headless.bin" --force
    DEPENDS ${staged_modules} modules
            "${rom_manifest}"
            "${PROJECT_SOURCE_DIR}/tools/rom"
    VERBATIM
)
add_custom_target(rom_image_headless ALL DEPENDS "${PROJECT_BINARY_DIR}/TealBios-headless.bin")

# Host tests use the host C compiler; firmware uses the PS2 toolchains above.
if(TEALBIOS_BUILD_TESTS)
    enable_language(C)
    enable_testing()
    add_subdirectory(tests)
endif()
