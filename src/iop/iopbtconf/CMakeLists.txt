# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# IOP boot module lists. IOPBOOT reads IOPBTCONF after RESET.
tealbios_add_generated_module(IOPBTCONF generate_iopbtconf iopbtconf.yml)
tealbios_add_generated_module(IOPBTCON2 generate_iopbtconf iopbtcon2.yml)
