// SPDX-FileCopyrightText: 2026 Teal Alchemist
// SPDX-License-Identifier: MIT-0

#pragma once

#include <common/types.h>

enum
{
    CDVD_SECTOR_SIZE = 2048, CDVD_READ_MAX_SECTORS = 8
};

// Caller serializes NCMD and supplies an aligned IOP RAM buffer.
int cdvd_read_sectors(u32 sector, u32 count, void *destination);
