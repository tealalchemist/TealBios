// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

/* ROMDRV 2.1 ordinal 4: register a ROM image as the selected volume. */
extern int iop_romdrv_register_volume(int unit, const void *address);
