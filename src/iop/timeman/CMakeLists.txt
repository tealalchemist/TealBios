# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

tealbios_add_iop_module(timemanp TIMEMANP EXPORTS SOURCES main.c)
target_compile_definitions(timemanp_elf PRIVATE TIMEMAN_PRIMARY)
target_compile_options(timemanp_elf PRIVATE
    -ULOG_MIN_LEVEL -DLOG_MIN_LEVEL=LOG_LEVEL_INFO)

tealbios_add_iop_module(timemani TIMEMANI EXPORTS SOURCES main.c)
target_compile_options(timemani_elf PRIVATE
    -ULOG_MIN_LEVEL -DLOG_MIN_LEVEL=LOG_LEVEL_INFO)
