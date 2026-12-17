# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

cmake_minimum_required(VERSION 4.0.0)
project(TealBiosProcessor LANGUAGES C CXX ASM)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# No C++ modules. Scanning makes CMake 4.5+ build the freestanding toolchain's std module.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

get_filename_component(TEALBIOS_SOURCE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
if(NOT TEALBIOS_CPU MATCHES "^(ee|iop)$")
    message(FATAL_ERROR "TEALBIOS_CPU must be ee or iop")
endif()

# Header-only base targets: the include path plus the processor define. Each
# processor toolchain builds independently; no EE object is ever linked into
# an IOP image or vice versa.
add_library(tealbios_common_headers INTERFACE)
target_include_directories(tealbios_common_headers INTERFACE
    "${TEALBIOS_SOURCE_ROOT}/include")
add_library(tealbios_${TEALBIOS_CPU}_base INTERFACE)
target_link_libraries(tealbios_${TEALBIOS_CPU}_base INTERFACE
    tealbios_common_headers)
if(TEALBIOS_CPU STREQUAL "ee")
    target_compile_definitions(tealbios_ee_base INTERFACE EE=1)
else()
    target_compile_definitions(tealbios_iop_base INTERFACE IOP=1)
endif()

# Record source paths relative to the repository, so __FILE__ strings and debug
# information do not embed the build machine's directory layout in the ROM.
add_compile_options("-ffile-prefix-map=${TEALBIOS_SOURCE_ROOT}/=")

if(TEALBIOS_CPU STREQUAL "ee")
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX,ASM>:-mabi=eabi>)
    add_link_options(-mabi=eabi -Wl,-m,elf32lr5900)
endif()

include("${TEALBIOS_SOURCE_ROOT}/cmake/GeneratedModule.cmake")

add_subdirectory(${TEALBIOS_CPU})
add_subdirectory(reset)

# ROM identity entries belong to neither processor. The IOP build, which also
# produces RESET, generates them.
if(TEALBIOS_CPU STREQUAL "iop")
    add_subdirectory(romver)
    add_subdirectory(verstr)
endif()
