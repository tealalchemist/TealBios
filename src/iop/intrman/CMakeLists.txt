# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

foreach(variant IN ITEMS P I)
    string(TOLOWER "intrman${variant}" target)
    tealbios_add_iop_module(${target} INTRMAN${variant} EXPORTS SOURCES main.c vectors.S)
    target_compile_definitions(${target}_elf PRIVATE "INTRMAN_VARIANT_${variant}")
endforeach()
