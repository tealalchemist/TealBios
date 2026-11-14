# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

# A small ROM image whose IOPBTCONF lists the IOP modules for the OSD, in
# the same format as EELOADCNF.
tealbios_add_generated_module(OSDCNF generate_boot_rom osdcnf.yml)
