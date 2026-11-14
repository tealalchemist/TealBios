# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

tealbios_add_iop_module(cdvdman CDVDMAN EXPORTS SOURCES main.c drive.c "${IOP_SHARED_SOURCE_DIR}/cdvd_scmd.c")
