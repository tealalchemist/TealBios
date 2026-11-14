# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# A small ROM image whose IOPBTCONF lists the IOP modules UDNL loads when
# EELOAD reboots the IOP before starting a disc.
tealbios_add_generated_module(EELOADCNF generate_boot_rom eeloadcnf.yml)
