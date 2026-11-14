# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

tealbios_add_iop_module(sysclib SYSCLIB EXPORTS
    SOURCES main.c context.S)
target_compile_options(sysclib_elf PRIVATE -fno-builtin)
