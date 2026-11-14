# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

set(linker_script "${TEALBIOS_SOURCE_ROOT}/cmake/linkers/ee-executable.ld")

add_executable(ps2logo_elf start.S)
set_target_properties(ps2logo_elf PROPERTIES OUTPUT_NAME PS2LOGO SUFFIX ".elf"
    LINK_DEPENDS "${linker_script}")
target_link_libraries(ps2logo_elf PRIVATE tealbios_ee_base)
target_link_options(ps2logo_elf PRIVATE -nostdlib "-Wl,-T,${linker_script}")
