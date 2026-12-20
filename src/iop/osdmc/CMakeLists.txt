# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

tealbios_add_iop_module(osdmc OSDMC SOURCES main.c "${IOP_SHARED_SOURCE_DIR}/status_service.c"
    "${IOP_SHARED_SOURCE_DIR}/sif_transfer.c")
