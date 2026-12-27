# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/OSDINTRO"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/bake_intro.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/intro.json" "${CMAKE_CURRENT_BINARY_DIR}/OSDINTRO"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/intro.json"
            "${PROJECT_SOURCE_DIR}/tools/bake_intro.py"
    COMMENT "Baking OSDSYS intro scene"
    VERBATIM
)
add_custom_target(osdintro DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/OSDINTRO")

add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/OSDICONS"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/bake_icons.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/icons.json" "${CMAKE_CURRENT_BINARY_DIR}/OSDICONS"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/icons.json"
            "${PROJECT_SOURCE_DIR}/tools/bake_icons.py"
    COMMENT "Baking OSDSYS icons"
    VERBATIM
)
add_custom_target(osdicons DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/OSDICONS")

set(osd_audio_sources
    audio/intro-cello.wav
    audio/intro-violin.wav
    audio/menu-pen-release.wav
    audio/menu-glass-wash.wav
    audio/menu-distant-chime.wav
    audio/menu-pen-click.wav)
add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/OSDSOUND"
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/bake_menu_audio.py"
            "${CMAKE_CURRENT_BINARY_DIR}/OSDSOUND"
    DEPENDS "${PROJECT_SOURCE_DIR}/tools/bake_menu_audio.py" ${osd_audio_sources}
    COMMENT "Baking OSDSYS audio"
    VERBATIM
)
add_custom_target(osdsound DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/OSDSOUND")
