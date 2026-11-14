# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

tealbios_add_iop_module(udnl UDNL SOURCES
    main.c
    "${IOP_SHARED_SOURCE_DIR}/rom_image.c"
    "${IOP_SHARED_SOURCE_DIR}/boot_plan.c"
    "${IOP_SHARED_SOURCE_DIR}/reset_data.c"
    "${IOP_SHARED_SOURCE_DIR}/irx_loader.c"
    "${IOP_SHARED_SOURCE_DIR}/bootstrap.c"
    "${IOP_SHARED_SOURCE_DIR}/reset_processor.S")
