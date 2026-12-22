# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

set(OSDSYS_LINKER_SCRIPT "${TEALBIOS_SOURCE_ROOT}/cmake/linkers/ee-executable.ld")

include("${TEALBIOS_SOURCE_ROOT}/cmake/FontAtlas.cmake")
set(OSDSYS_FONT_CONFIG "${TEALBIOS_SOURCE_ROOT}/res/fonts/osd.yml")
set(OSDSYS_FONT_FILE
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/zen-maru-gothic/ZenMaruGothic-Regular.ttf")
tealbios_add_font_atlas(osd_font "${OSDSYS_FONT_CONFIG}" "${OSDSYS_FONT_FILE}"
    EXTERNAL_PIXELS INCLUDE_PREFIX ee/osdsys SPRITES
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/square.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/circle.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/cross.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/pad.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/card.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/l1.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/r1.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/l2.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/r2.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/rstick.png"
    "${TEALBIOS_SOURCE_ROOT}/res/fonts/controller/triangle.png")

# Both OSDSYS executables share the startup code, flags and linker script.
function(tealbios_add_osdsys target output_name)
    add_executable(${target} ${ARGN})
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME ${output_name}
        SUFFIX ".elf"
        LINK_DEPENDS "${OSDSYS_LINKER_SCRIPT}")
    target_link_libraries(${target} PRIVATE ee_shared)
    target_compile_definitions(${target} PRIVATE LOG_COMPONENT="OSDSYS")
    target_compile_options(${target} PRIVATE
        -Os -Wall -Wextra -Werror -nostdinc
        $<$<COMPILE_LANGUAGE:CXX>:-nostdinc++ -fno-exceptions -fno-rtti
          -fno-threadsafe-statics -fno-use-cxa-atexit>)
    target_link_options(${target} PRIVATE
        -nostdlib
        "-Wl,-T,${OSDSYS_LINKER_SCRIPT}"
        "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/${output_name}.map")
endfunction()

tealbios_add_osdsys(osdsys_elf OSDSYS
    start.S
    accent.cpp
    cdvd.cpp
    disc_boot.cpp
    draw.cpp
    font.cpp
    game_config.cpp
    gamepad.cpp
    intro.cpp
    intro_audio.cpp
    iop_module.cpp
    main.cpp
    memory_card_browser.cpp
    memory_card_draw.cpp
    memory_resource.cpp
    osd_scene.cpp
    osd_ui.cpp
    panic.cpp
    renderer.cpp
    strings.cpp
    status_feed.cpp
    system_info.cpp
    texture.cpp
    thread.cpp
    vram_layout.cpp
    "${osd_font_FONT_SOURCE}")
add_dependencies(osdsys_elf osd_font_font)
target_include_directories(osdsys_elf PRIVATE "${osd_font_FONT_INCLUDE_DIR}")

# System Info shows the git revision, so check it on every build.
set(OSDSYS_REVISION_DIR "${CMAKE_CURRENT_BINARY_DIR}/revision")
set(OSDSYS_REVISION_HEADER "${OSDSYS_REVISION_DIR}/ee/osdsys/build_revision.h")
add_custom_target(osd_build_revision ALL
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${TEALBIOS_SOURCE_ROOT}"
        "-DOUTPUT=${OSDSYS_REVISION_HEADER}"
        -P "${TEALBIOS_SOURCE_ROOT}/cmake/BuildRevision.cmake"
    BYPRODUCTS "${OSDSYS_REVISION_HEADER}"
    COMMENT "Checking OSDSYS build revision"
    VERBATIM)
add_dependencies(osdsys_elf osd_build_revision)
target_include_directories(osdsys_elf PRIVATE "${OSDSYS_REVISION_DIR}")

# Headless OSDSYS boots the disc with no user interface, for emulator
# development and automated tests. See README.md.
tealbios_add_osdsys(osdsys_headless_elf OSDSYS-HEADLESS
    start.S
    disc_boot.cpp
    draw.cpp
    headless.cpp)
