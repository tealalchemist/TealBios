# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

tealbios_add_iop_module(loadcore LOADCORE EXPORTS SOURCES
    main.c core.c executable.c "${IOP_SHARED_SOURCE_DIR}/irx_loader.c"
    entry.S cache.S)
