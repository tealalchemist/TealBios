# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

tealbios_add_iop_module(osdcdvd OSDCDVD SOURCES main.c settings.c "${IOP_SHARED_SOURCE_DIR}/status_service.c"
    "${IOP_SHARED_SOURCE_DIR}/cdvd_scmd.c")
